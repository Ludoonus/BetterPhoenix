// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';

const file = name => readFile(new URL('../' + name, import.meta.url), 'utf8');
const compiler = await file('scripts/vencord-tools/compiler.min.js');
const database = (await file('native/plugins/compat/indexeddb.inc')).match(/R"JS\(([\s\S]+)\)JS"/)[1];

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
