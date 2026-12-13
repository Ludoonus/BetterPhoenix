// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';

const file = name => readFile(new URL('../' + name, import.meta.url), 'utf8');
const compiler = await file('scripts/vencord-tools/compiler.min.js');
const database = (await file('native/plugins/compat/indexeddb.inc')).match(/R"JS\(([\s\S]+)\)JS"/)[1];

test('worker URL constructors parse and mutate offline links like the native reference', async () => {
    const realm = {};
    const { URL: WorkerURL, URLSearchParams: Params } = runInNewContext(
        await file('scripts/vencord-tools/url.min.js'), realm, { timeout: 1000 });
    assert.equal(realm.fetch, undefined);
    assert.equal(realm.document, undefined);
    const base = 'https://example.org/channels/current/';
    for (const link of [
        '../image.png?size=64&size=128#art', 'https://EXAMPLE.org:443/a/../b',
        'https://bücher.example/雪', 'https://[::1]:8000/', 'mailto:test@example.com',
        'a name?value=a+b&blank=', 'https://example.org/%E2%98%83'
    ]) {
        const expected = new URL(link, base);
        const actual = new WorkerURL(link, base);
        assert.equal(actual.href, expected.href);
        assert.equal(actual.origin, expected.origin);
        const params = actual.searchParams;
        assert.ok(params instanceof Params);
        for (const item of [expected, actual]) {
            item.searchParams.append('unicode', '🐾 +');
            item.searchParams.set('size', '512');
            item.searchParams.sort();
        }
        assert.equal(String(params), String(expected.searchParams));
        assert.equal(actual.toJSON(), expected.toJSON());
    }
    assert.equal(WorkerURL.parse('invalid'), null);
    assert.equal(WorkerURL.canParse('/relative'), false);
    assert.throws(() => new WorkerURL('://'), {name:'TypeError'});
});

test('self aliases reuse local modules and never load sibling source', () => {
    const requests = [];
    const realm = {
        readSource(id) {
            requests.push(id);
            return source.get(id);
        }
    };
    const source = new Map([
        ['index.ts', 'import "./nested"; export default definePlugin({ name: "Fixture" });'],
        ['nested.ts', 'import "./helper"; import "@plugins/example/helper";'],
        ['helper.ts', 'throw Error("never run at import time");']
    ]);
    runInNewContext(compiler, realm);
    const { body } = realm.compilePlugin('index.ts', 'example');
    assert.equal(requests.filter(name => name === 'helper.ts').length, 1);
    assert.match(body, /"@plugins\/example\/helper":"helper.ts"/);
    for (const path of ['@plugins/other/helper', '@plugins/example/../other/helper']) {
        requests.length = 0;
        source.set('nested.ts', 'import "' + path + '";');
        assert.throws(() => realm.compilePlugin('index.ts', 'example'), /unsupported import|leaves the selected/);
        assert.ok(requests.every(name => !name.includes('other')));
    }
});

test('Vencord build revision comes only from the selected repository archive', () => {
    const source = new Map([
        ['index.ts', 'import hash from "~git-hash"; import { copy } from "./other"; export default definePlugin({name:"Revision", hash, copy});'],
        ['other.ts', 'export { default as copy } from "~git-hash";']
    ]);
    const realm = { readSource(key) { return source.get(key); } };
    runInNewContext(compiler, realm);
    const compile = (hash, archive = true) => realm.compilePlugin('index.ts', 'example', archive, hash);
    for (const hash of ['abcd1234'.repeat(5), '01234567'.repeat(8)]) {
        const worker = {};
        runInNewContext(compile(hash).body, worker);
        const [, graph] = worker.__bpSource;
        assert.equal(graph.size, 3);
        const cache = new Map();
        function load(key) {
            if (cache.has(key)) return cache.get(key).exports;
            const [deps, init] = graph.get(key);
            const module = { exports: {} };
            cache.set(key, module);
            init(module, module.exports, name => load(deps[name]));
            return module.exports;
        }
        worker.definePlugin = plugin => plugin;
        const plugin = load('index.ts').default;
        assert.equal(plugin.hash, hash.slice(0, 7));
        assert.equal(plugin.copy, plugin.hash);
        assert.throws(() => compile(hash, false), /Missing Git revision/);
    }
    for (const hash of [undefined, '', 'abcdef0', 'x'.repeat(40), 'a'.repeat(39) + '"'])
        assert.throws(() => compile(hash), /Missing Git revision/);
});

test('repository remote is declared by the selected archive and exposed only as owner/name', () => {
    let manifest;
    let reads = 0;
    const realm = { readSource(key) {
        if (key === 'index.ts') return 'import remote from "~git-remote"; export default definePlugin({name:"Example", remote});';
        assert.equal(key, '~git-remote');
        ++reads;
        return manifest;
    } };
    runInNewContext(compiler, realm);
    const compile = () => realm.compilePlugin('index.ts', 'example', true);
    assert.throws(() => realm.compilePlugin('index.ts', 'example'), /Missing GitHub repository/);
    assert.equal(reads, 0);
    for (const repository of [{ url: 'git+https://github.com/example/Mod.name.git' }, 'git@github.com:example/Mod.name']) {
        manifest = JSON.stringify({ repository, extra: 'do not emit' });
        const { body } = compile();
        assert.ok(body.includes('exports.default="example/Mod.name"'));
        assert.doesNotMatch(body, /do not emit|github\.com/);
    }
    manifest = '{';
    assert.throws(compile, /Invalid package.json/);
    for (const repository of [undefined, 'https://github.com/example/repo?x', 'file:///foo', 'https://invalid.example/owner/repo']) {
        manifest = JSON.stringify({ repository });
        assert.throws(compile, /Missing GitHub repository/);
    }
});

test('standalone identity reads require a known sibling and only its exported name', () => {
    const src = new Map();
    const realm = { readSource(key) { return src.get(key); } };
    runInNewContext(compiler, realm);
    function compile(code, repository = false) {
        src.set('index.ts', code + '\nexport default definePlugin({ name: "Reader" });');
        return realm.compilePlugin('index.ts', 'reader', repository);
    }
    const query = 'import Peer from "@plugins/openInApp";';
    const reference = query + ' console.log(Peer.name);';
    assert.match(compile(reference).body, /"@plugins\/openInApp":"@plugins\/openInApp"/);
    const nested = 'import AnyName from "@plugins/vencordToolbox"; console.log(AnyName?.name);';
    assert.equal(realm.onlyNameImports(nested, 'index.ts', '@plugins/vencordToolbox'), true);
    assert.match(compile(nested).body, /"@plugins\/vencordToolbox":"@plugins\/vencordToolbox"/);
    for (const importCode of [
        query + ' use(Peer);', query + ' use(Peer.name, Peer.settings);',
        query + ' use(Peer["handleLink"]);', query + ' Peer.handleLink();',
        query + ' const { name } = Peer;', query + ' export default Peer;',
        'import { settings } from "@plugins/openInApp"; use(settings);',
        'import "@plugins/openInApp";', 'export * from "@plugins/openInApp";'
    ]) {
        assert.throws(() => compile(importCode), /original @plugins\/openInApp module/);
        assert.equal(realm.onlyNameImports(importCode, 'index.ts', '@plugins/openInApp'), false);
    }
    for (const folder of ['unknown', 'constructor', 'openInApp/index', '__proto__'])
        assert.throws(() => compile(reference.replace('openInApp', folder)), /unsupported import/);
    assert.throws(() => compile(reference, true), /Missing @plugins\/openInApp/);
    src.set('@plugins/openInApp/index.ts', 'export default { name: "Renamed", handleLink() {} };');
    assert.match(compile(reference, true).body, /Renamed/);
    assert.match(compile(query + ' Peer.handleLink();', true).body, /handleLink/);
});

test('repository imports stay within each plugin root and preserve cycles and managed CSS identity', () => {
    const seen = [];
    const source = new Map([
        ['index.ts', 'import "@plugins/library"; import "@plugins/library/index"; import "@plugins/library/unit"; export default definePlugin({name:"Main"});'],
        ['@plugins/library/index.ts', 'import "./unit"; import "@plugins/main"; throw Error("never run during compile");'],
        ['@plugins/library/unit.ts', 'import "./style.css?managed"; import "./sub/reexport";'],
        ['@plugins/library/sub/reexport.ts', 'export * from "../unit";'],
        ['@plugins/library/style.css', '.item { color:red; }']
    ]);
    const realm = {readSource(key) { seen.push(key); return source.get(key); }};
    runInNewContext(compiler, realm);
    const compile = () => realm.compilePlugin('index.ts', 'main', true);
    const output = compile();
    assert.equal(output.name, 'Main');
    assert.equal(output.dependencies, '');
    assert.ok(output.body.includes('"@plugins/main":"index.ts"'));
    assert.ok(output.body.includes('"./style.css?managed":"@plugins/library/style.css?managed"'));
    for (const file of source.keys()) assert.equal(seen.filter(n=>n===file).length, 1, file);
    for (const specifier of ['../other/unit','@plugins/library/../other/unit','@plugins/../other/unit',
        '@plugins/node_modules/file','@plugins//other/unit','file://../other/unit.ts']) {
        source.set('@plugins/library/unit.ts', 'import "' + specifier + '";');
        seen.length = 0;
        assert.throws(compile, /leaves the selected|Unsupported plugin folder/);
        assert.ok(!seen.some(n=>n.includes('other') || n.includes('node_modules')));
    }
    source.set('@plugins/library/unit.ts', 'import "@plugins/absent";');
    assert.throws(compile, /Missing @plugins\/absent/);
});

test('settings framework is supplied only by the original API in the module graph', () => {
    const sources = new Map();
    const realm = { readSource: file => sources.get(file) };
    runInNewContext(compiler, realm);
    const entry = 'export default definePlugin({name:"SettingsReader",dependencies:["Other","UserSettingsAPI","ServerListAPI"]});';
    const compile = () => realm.compilePlugin('index.ts', 'reader', true);
    sources.set('index.ts', entry);
    assert.equal(compile().dependencies, 'Other,UserSettingsAPI,ServerListAPI');
    sources.set('index.ts', 'import "@api/UserSettings";' + entry);
    assert.throws(compile, /Missing @api\/UserSettings/);
    sources.set('@api/UserSettings.ts', 'import { isPluginEnabled } from "./PluginManager"; export const ready=()=>isPluginEnabled("UserSettingsAPI");');
    const output = compile();
    assert.equal(output.dependencies, 'Other,ServerListAPI');
    assert.ok(output.body.includes('"./PluginManager":"@api/PluginManager"'));
    sources.set('index.ts', 'import "@api/UserSettings";import "@api/ServerList";' + entry);
    sources.set('@api/ServerList.tsx', 'export const list=[];');
    assert.equal(compile().dependencies, 'Other');
});

test('a bare self import reuses the entry, and file resources stay inert', () => {
    const source = new Map([
        ['index.ts', 'import "./view"; export default definePlugin({ name: "Self" });'],
        ['view.ts', 'import plugin from "@plugins/selected"; import t from "file://sample.tsx"; import q from "file://lines.txt"; export {plugin,t,q};'],
        ['sample.tsx', 'import "./not-executable"; throw Error("inert");'],
        ['lines.txt', 'line one\\nline two']
    ]);
    const seen = [];
    const realm = { readSource(id) { seen.push(id); return source.get(id); } };
    runInNewContext(compiler, realm);
    const output = realm.compilePlugin('index.ts', 'selected');
    assert.equal(seen.filter(id => id === 'index.ts').length, 1);
    assert.ok(!seen.some(id => id.includes('not-executable')));
    assert.ok(output.body.includes('"@plugins/selected":"index.ts"'));
    assert.ok(output.body.includes('"sample.tsx?text"'));
    assert.ok(output.body.includes('module.exports="line one\\\\nline two"'));
    for (const path of ['../private.txt', '/absolute.txt', 'C:/outside.txt', 'plugin.json']) {
        source.set('view.ts', 'import text from "file://' + path + '"; export default text;');
        assert.throws(() => realm.compilePlugin('index.ts', 'selected'), /leaves the selected|Unsupported/);
    }
});

async function connect(data = new Map()) {
    const realm = { window: {}, get: k => data.get(k), put(k, v) {
        if (Buffer.byteLength(v) > 65536) throw new RangeError('quota');
        data.set(k, v);
    }};
    runInNewContext('const parse = JSON.parse, stringify = JSON.stringify;\n' + database, realm);
    const request = realm.window.indexedDB.open('preferences');
    request.onupgradeneeded = () => request.result.createObjectStore('values');
    const db = await result(request);
    return (mode = 'readwrite') => db.transaction('values', mode).objectStore('values');
}

function result(request) {
    return new Promise((resolve, reject) => {
        request.oncomplete = request.onsuccess = () => resolve(request.result);
        request.onabort = request.onerror = () => reject(request.error);
    });
}

test('concurrent read-modify-write transactions run in order and survive a new worker', async () => {
    const data = new Map();
    const store = await connect(data);
    const increment = () => {
        const tx = store();
        tx.get('count').onsuccess = function () { tx.put((this.result ?? 0) + 1, 'count'); };
        return result(tx.transaction);
    };
    await Promise.all([increment(), increment(), increment()]);
    const reopened = await connect(data);
    assert.equal(await result(reopened('readonly').get('count')), 3);
    assert.equal(await result((await connect())().get('count')), undefined);
});

test('failed batches and explicit aborts leave the last committed value untouched', async () => {
    const store = await connect();
    const tx = store();
    tx.put('saved', 'key');
    await result(tx.transaction);
    for (const abort of [false, true]) {
        const pending = store();
        pending.clear();
        pending.put('x'.repeat(abort ? 3 : 65536), 'new');
        if (abort) pending.transaction.abort();
        await assert.rejects(result(pending.transaction), abort ? /aborted/ : /quota/);
        assert.equal(await result(store().get('key')), 'saved');
    }
    assert.throws(() => store('readonly').put(1, 'key'), /Read-only/);
});
