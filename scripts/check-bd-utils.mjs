// SPDX-License-Identifier: Apache-2.0
// Optional maintainer check, Node 22.13+. Only pinned standalone utility
// modules run here. No plugin, Electron runtime or Discord profile is loaded.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFile } from 'node:fs/promises';
import { stripTypeScriptTypes } from 'node:module';

if (process.argv.length !== 3 || process.argv[2] !== '--download')
  throw Error('Run node scripts/check-bd-utils.mjs --download to compare with BetterDiscord.');

const upstream = 'https://raw.githubusercontent.com/BetterDiscord/BetterDiscord/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/';
const pins = {
  'common/utils/cache': 'e6d064c4d1d19f66831026c60979c8d4deda50c55fbad44722218ea703647097',
  'betterdiscord/stores/base': '361e5e37145edfbdc77bbb9c4ef6b6627529eddc509677d913d5f9f83b3b96e4',
  'common/utils/findintree': 'e824e60db3051d2ff73073bf2b651c7145c0100cb45bbadde49a403d3a8a895e',
  'common/utils/nested': 'd932e1ac4c691d30fbc3b37d2edd542adf478467a9cda435b4bef69409e032f4',
  'common/utils/debounce': '3a81bc7207d27459d8abd4e97d73fa1e6c90746688bd7581865e56d961a93dd2',
  'common/utils/extend': '8f98b7bec0f3cb63f46ba5ec0f0d16bc650254b3029d6e85ec1c865f79a7d0af',
  'betterdiscord/utils/object': '741fc3257d0849742a76577527282d06ef1d79aec5c9da7d681ad9610eb45cc2',
  'common/semver': 'fa31889ca38a9ca1bb929f1f8bbdebb72fe6aca7710186700c4eb4e388fc1ff1'
};

function load(source) {
  return import('data:text/javascript;base64,' + Buffer.from(source).toString('base64'));
}
async function reference(path) {
  const response = await fetch(upstream + path + '.ts', { redirect: 'error', signal: AbortSignal.timeout(15000) });
  assert.ok(response.ok, path + ' returned ' + response.status);
  const bytes = Buffer.from(await response.arrayBuffer());
  assert.equal(createHash('sha256').update(bytes).digest('hex'), pins[path], path);
  return load(stripTypeScriptTypes(bytes.toString('utf8')));
}

const file = new URL('../native/plugins/compat/bd_utils.inc', import.meta.url);
const code = (await readFile(file, 'utf8')).match(/R"JS\(([\s\S]*?)\)JS"/);
assert.ok(code, 'Expected the worker utility source');
const { utils } = await load(code[1] + '\nexport { utils };');
const { comparator } = await reference('common/semver');
const { default: find } = await reference('common/utils/findintree');
const { default: nested } = await reference('common/utils/nested');
const { default: extend } = await reference('common/utils/extend');
const { default: debounce } = await reference('common/utils/debounce');
const { mapObject } = await reference('betterdiscord/utils/object');

const versions = [
  '1.2.3', '1.2.3+test', '1.2.3-alpha', '1.2.3-beta.2', '1.2.3-beta.10', '1.2.3-0', '0.0.0',
  '01.2.3', '1.2.4', 'v2.0.0', '3.0.0+test.002', '1.2.3-10', '1.2.3-rc.3+test', '2.0.0',
  '4.0.0-01', '0.0.1-a.01', 'bad', '1.0.0-alpha..beta', '2.0.0-1.rc', '1.2.3-rc+1'
];
for (const a of versions) for (const b of versions)
  assert.equal(utils.semverCompare(a, b), comparator(a, b), a + ' vs ' + b);

const obj = { n: { id: 2 }, props: { children: [null, 0, 'yes', { id: false }] } };
const filters = ['id', 'children', 'n', x => x === null, x => x?.id === false,
  x => x?.id === 2, x => x === 'yes', x => x === 0];
for (const filter of filters) {
  for (const options of [{}, { ignore: ['n'] }, { walkable: ['props', 'children', 'id'] }])
    assert.equal(utils.findInTree(obj, filter, options), find(obj, filter, options));
}
for (const path of ['', 'n.id', 'props.children.3.id', 'props.children.0.x', 'missing.deep'])
  assert.equal(utils.getNestedValue(obj, path), nested(obj, path));
for (const source of [{ test: 3 }, obj, { n: [{ deep: { value: 1 } }] }])
  assert.deepEqual(utils.extend({ n: { enabled: true } }, source), extend({ n: { enabled: true } }, source));

function aliases(map) {
  const mod = { a: 12, b: 'hello', c: 13 };
  const result = map(mod, { num: Number.isInteger, missing: Array.isArray });
  const before = [result.num, result.missing, Object.keys(result)];
  mod.a = 22;
  before.push(result.num);
  result.num = 99;
  return [...before, mod.a];
}
assert.deepEqual(aliases(utils.mapObject), aliases(mapObject));

async function delayed(fn) {
  const values = [];
  const push = fn((...args) => values.push(args), 10);
  push(1);
  push(2, 3);
  await new Promise(resolve => setTimeout(resolve, 30));
  return values;
}
assert.deepEqual(await delayed(utils.debounce), await delayed(debounce));
console.log('PASS BetterDiscord version ordering, tree searches, nested values, merges, aliases and debounce.');

// Compare observable behavior, including a factory that resolves to undefined,
// a transient failure and listener mutations while a store is notifying.
const { default: cached } = await reference('common/utils/cache');
const { default: Store } = await reference('betterdiscord/stores/base');

function evaluateCache(cache) {
  const result = [];
  let calls = 0;
  const entry = cache(() => ++calls === 1 ? undefined : calls);
  result.push(entry.hasValue(), entry.get, entry.hasValue(), entry(), calls);
  entry.reset();
  result.push(entry.hasValue(), entry(), entry.get, calls);
  entry.CALL_LIMIT = 2;
  result.push(entry.CALL_LIMIT, entry.hasValue());
  for (let i = 0; i < 9; i++) result.push(entry());
  for (const invalid of [0, -1, '2', 1.5, NaN])
    assert.throws(() => { entry.CALL_LIMIT = invalid; });
  entry.CALL_LIMIT = Infinity;
  result.push(entry.CALL_LIMIT, entry.get, entry(), calls);
  let fails = true;
  const transient = cache(() => {
    if (fails) throw Error('retry');
    return null;
  });
  assert.throws(() => transient(), /retry/);
  result.push(transient.hasValue());
  fails = false;
  result.push(transient.get, transient.hasValue());
  return result;
}

function evaluateProxy(cache) {
  let opens = 0;
  const model = cache.proxy(() => ({
    session: ++opens, value: 1, increment() { this.value++; return this.value; }
  }), true);
  const control = model[Symbol.for('betterdiscord.cache.proxy')];
  const observed = [opens, control.hasValue(), model.session, model.increment(), model.value];
  model.extra = 42;
  observed.push(model.extra, Object.keys(model), delete model.extra, 'extra' in model);
  control.reset();
  observed.push(model.session, model.value, opens);
  const callable = cache.proxy(() => (x, y) => x + y);
  const record = cache.proxy(() => class Entry { constructor(value) { this.value = value; } });
  observed.push(callable(3, 5), (new record(6)).value, new record(7) instanceof record);
  let generation = 0;
  const limited = cache.proxy(() => ({ id: ++generation }), true, 2);
  for (let i = 0; i < 6; i++) observed.push(limited.id);
  return observed;
}

function evaluateStore(Base) {
  class ViewState extends Base {
    change(value) { this.value = value; this.emitChange(); }
  }
  const a = new ViewState(), b = new ViewState(), result = [];
  const first = () => result.push('A' + a.value), last = () => result.push('B');
  const remove = a.addChangeListener(first);
  a.addChangeListener(first);
  a.addChangeListener(() => { a.removeChangeListener(last); result.push('C'); });
  a.addChangeListener(last);
  b.addChangeListener(last);
  a.initialize();
  a.change(1);
  remove();
  remove();
  a.change(2);
  b.change(3);
  return result;
}
assert.deepEqual(evaluateCache(utils.cache), evaluateCache(cached));
assert.deepEqual(evaluateProxy(utils.cache), evaluateProxy(cached));
assert.deepEqual(evaluateStore(utils.Store), evaluateStore(Store));
console.log('PASS BetterDiscord cache, lazy objects, call limits, reset and independent store listeners.');
