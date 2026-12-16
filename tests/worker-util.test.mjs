// SPDX-License-Identifier: Apache-2.0
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import test from 'node:test';
import * as reference from 'node:util';
import { runInNewContext } from 'node:vm';

const script = await readFile(new URL('../native/plugins/compat/node_util.inc', import.meta.url), 'utf8');
const make = () => runInNewContext(/R"UTIL\(([\s\S]*?)\)UTIL"/.exec(script)[1] +
  '\nutilityModule()', Object.create(null), { timeout: 1000 });

test('inspect and format preserve ordinary Node output without accessing getters', () => {
  const worker = make();
  const shared = { foo: 1, sub: [true, null] };
  const cycle = { value: 1 };
  cycle.self = cycle;
  let reads = 0;
  const watched = { get field() { reads++; return 'invisible'; } };
  Object.defineProperty(watched, 'hidden', { value: 3 });
  const named = Object.create(null);
  named.key = 'abc';
  for (const sample of [null, undefined, true, 33n, -0, NaN, Symbol('changed'), "can't", /[a-z]/gi,
    new Date(0), new Date(NaN), [1, , 2], { 'two words': 8 }, new Map([['item', 4]]), new Set(['one']),
    shared, [shared, shared], cycle, watched, named]) {
    for (const options of [{ compact: true }, { compact: true, colors: true }, { depth: 0, compact: true }]) {
      // Newer Node versions color individual regular expression tokens.
      // The native log viewer treats the entire literal as one token.
      const actual = worker.inspect(sample, options), expected = reference.inspect(sample, options);
      if (sample instanceof RegExp && options.colors) {
        assert.match(actual, /\x1b\[/);
        assert.equal(reference.stripVTControlCharacters(actual), reference.stripVTControlCharacters(expected));
      } else assert.equal(actual, expected);
    }
  }
  for (const [value, options] of [[watched, { showHidden: true }], ['example', { maxStringLength: 3 }],
    [[1, 2, 3, 4], { maxArrayLength: 2 }], [{ z: 'z', a: 'a' }, { sorted: true }]]) {
    assert.equal(worker.inspect(value, options), reference.inspect(value, options));
  }
  assert.equal(reads, 0);
  for (const args of [['%d %i %f', '1', '12px', '3.5em'], ['one %s %% %j', 'two', shared],
    ['%o', [1, 2]], ['%O', shared], ['%j', cycle], ['%c%s', 'color:red', 'tag'], ['100%%'],
    ['%s', 'str', watched], ['%s', 1n], [2, 'two', { two: 2 }], []]) {
    assert.equal(worker.format(...args), reference.format(...args));
  }
  assert.equal(reads, 0);
});

test('inspection is bounded and scoped to a single worker', () => {
  const first = make(), second = make();
  assert.notEqual(first.inspect, second.inspect);
  assert.equal(first.inspect.custom, reference.inspect.custom);
  const obj = { [first.inspect.custom]() { return 'brief'; } };
  assert.equal(first.inspect(obj), 'brief');
  assert.notEqual(first.inspect(obj, { customInspect: false }), 'brief');
  const values = Array.from({ length: 1000 }, () => ({ value: 'x'.repeat(1000) }));
  assert.ok(first.inspect(values, { depth: null, maxArrayLength: null }).length <= 16384);
  assert.ok(first.inspect(Array(1e8)).includes('more items'));
  assert.equal(first.inspect({ get constructor() { throw Error('access'); } }), '{ constructor: [Getter] }');
  assert.equal(first.inspect({ get [Symbol.toStringTag]() { throw Error('access'); } }).includes('[Getter]'), true);
});

test('promisify and callbackify preserve the receiver and propagate failures exactly once', async () => {
  const { promisify, callbackify, inherits } = make();
  function Parent() {}
  function Child() {}
  inherits(Child, Parent);
  assert.equal(Child.super_, Parent);
  assert.ok(new Child() instanceof Parent);
  assert.throws(() => promisify(1));
  assert.equal(promisify.custom, reference.promisify.custom);
  function plus(x, done) { done(null, this.value + x); done(Error('late')); }
  const bound = { value: 5, plus: promisify(plus) };
  assert.equal(await bound.plus(3), 8);
  assert.equal(promisify(bound.plus), bound.plus);
  await assert.rejects(promisify(done => done(Error('no')))(), /no/);
  await assert.rejects(promisify(() => { throw Error('thrown'); })(), /thrown/);
  const fn = () => {};
  fn[promisify.custom] = async () => 'custom';
  assert.equal(promisify(fn), fn[promisify.custom]);
  assert.equal(await promisify(fn)(), 'custom');
  const state = { value: 5, run: callbackify(async function (n) { return this.value + n; }) };
  await new Promise((resolve, reject) => {
    let synchronous = true;
    state.run(11, function (error, result) {
      try {
        assert.equal(error, null);
        assert.equal(this, state);
        assert.equal(result, 16);
        assert.equal(synchronous, false);
        resolve();
      } catch (e) { reject(e); }
    });
    synchronous = false;
  });
  const fail = await new Promise(resolve => callbackify(async () => { throw 0; })(resolve));
  assert.equal(fail.code, 'ERR_FALSY_VALUE_REJECTION');
  assert.equal(fail.reason, 0);
});
