import test from 'node:test';
import assert from 'node:assert/strict';
import { EventEmitter } from 'node:events';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';

const script = await readFile(new URL('../native/plugins/compat/node_events.inc', import.meta.url), 'utf8');
const webEvents = await readFile(new URL('../native/plugins/compat/worker_events.inc', import.meta.url), 'utf8');
function abortApi(timers=[]) {
  const code = /R"JS\(([\s\S]*?)\)JS"/.exec(webEvents)[1];
  return runInNewContext(code + '\n({AbortController,AbortSignal})',
    {setTimeout(fn) { timers.push(fn); }}, {timeout:1000});
}

test('combined cancellation validates all signals and keeps the first reason in iterable order', () => {
  const {AbortSignal} = abortApi();
  const a = AbortSignal.abort(false), b = AbortSignal.abort('second');
  assert.equal(AbortSignal.any(new Set([a, b])).reason, false);
  assert.equal(AbortSignal.any([b, a]).reason, 'second');
  assert.equal(AbortSignal.any([]).aborted, false);
  assert.throws(() => AbortSignal.any([a, {}]), /Expected an AbortSignal/);
  assert.throws(() => AbortSignal.any([abortApi().AbortSignal.abort()]), /Expected an AbortSignal/);
});

test('a timeout and teardown can race without dispatching duplicate aborts or changing reasons', () => {
  const timers = [];
  const {AbortSignal, AbortController} = abortApi(timers);
  const controller = new AbortController(), timeout = AbortSignal.timeout(5);
  const joined = AbortSignal.any([controller.signal, timeout, controller.signal]);
  const nested = AbortSignal.any([joined, timeout]);
  const events = [];
  controller.signal.onabort = () => {
    events.push('controller', nested.aborted);
    timers.shift()();
  };
  joined.onabort = () => events.push('joined');
  nested.addEventListener('abort', () => events.push('nested'));
  const reason = new Error('stopped');
  controller.abort(reason);
  controller.abort('again');
  assert.deepEqual(events, ['controller', true, 'joined', 'nested']);
  assert.equal(nested.reason, reason);
  assert.throws(() => joined.throwIfAborted(), e => e === reason);
  const next = AbortSignal.any([AbortSignal.timeout(0)]);
  timers.shift()();
  assert.equal(next.reason.name, 'TimeoutError');
});

function worker() {
  const body = /R"EVENTS\(([\s\S]*?)\)EVENTS"/.exec(script)[1];
  return runInNewContext(body + '\neventsModule()', {}, { timeout: 1000 });
}

function sequence(Events) {
  const actions = [];
  class Test extends Events {}
  const bus = new Test();
  const changed = Symbol('changed');
  bus.on('newListener', (key, fn) => actions.push('+' + String(key) + ':' + fn.name));
  bus.on('removeListener', (key, fn) => actions.push('-' + String(key) + ':' + (fn.listener ?? fn).name));
  function one(value) { actions.push(this === bus, value); }
  function begin(value) {
    actions.push(value);
    this.removeListener(changed, one);
    this.emit(changed, 'nested');
  }
  bus.on(changed, one).once(changed, one).prependOnceListener(changed, begin);
  actions.push(bus.listenerCount(changed, one), bus.listeners(changed)[0] === begin);
  const copy = bus.rawListeners(changed);
  copy.length = 0;
  actions.push(bus.emit(changed, 'outer'), bus.emit(changed, 'last'));
  bus.removeAllListeners();
  actions.push(bus.eventNames().length, bus.emit('nothing'));
  return actions;
}

test('CommonJS event order, mutation, duplicate listeners and re-entry follow Node', () => {
  assert.deepEqual(sequence(worker()), sequence(EventEmitter));
});

test('one-shot waits detach both listeners on success, error and cancellation', async () => {
  const E = worker(), bus = new E();
  const pending = E.once(bus, 'ready');
  bus.emit('ready', 1, 2);
  assert.deepEqual(Array.from(await pending), [1, 2]);
  assert.equal(bus.eventNames().length, 0);
  const failed = E.once(bus, 'ready');
  bus.emit('error', new Error('no resource'));
  await assert.rejects(failed, /no resource/);
  assert.equal(bus.eventNames().length, 0);
  const cancel = new AbortController();
  const aborted = E.once(bus, 'ready', { signal: cancel.signal });
  cancel.abort();
  await assert.rejects(aborted, { name: 'AbortError' });
  assert.equal(bus.eventNames().length, 0);
  const again = E.once(bus, 'ready', { signal: cancel.signal });
  await assert.rejects(again, { code: 'ABORT_ERR' });
  assert.equal(bus.eventNames().length, 0);
});

test('workers isolate default limits, symbols and rejection handlers', async () => {
  const E = worker(), Other = worker();
  E.defaultMaxListeners = 22;
  const bus = new E({ captureRejections: true });
  assert.equal(new Other().getMaxListeners(), 10);
  assert.equal(bus.getMaxListeners(), 22);
  assert.equal(bus.setMaxListeners(0).getMaxListeners(), 0);
  const result = E.once(bus, 'rejected');
  bus[E.captureRejectionSymbol] = (error, key, value) => bus.emit('rejected', error.message, key, value);
  bus.on('change', async () => { throw Error('failed'); });
  bus.emit('change', 12);
  assert.deepEqual(Array.from(await result), ['failed', 'change', 12]);
});
