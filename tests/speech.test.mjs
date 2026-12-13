// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';

const source = await readFile(new URL('../native/plugins/compat/speech.inc', import.meta.url), 'utf8');
const code = source.match(/R"SPEECH\(([\s\S]*)\)SPEECH"/)[1];
function worker(installed = [['French', 'fr-FR', false], ['English', 'en-US', true]]) {
  const calls = [], errors = [];
  const factory = runInNewContext(code, { console: { error(...values) { errors.push(values); } } }, { timeout: 500 });
  const api = factory((verb, ...args) => {
    calls.push([verb, ...args]);
    return verb === 0 ? installed : true;
  });
  return { ...api, synth: api.speechSynthesis, item: text => new api.SpeechSynthesisUtterance(text), calls, errors };
}

test('speech service is lazy, voice identity is local, queue retains typed values and order', () => {
  const a = worker(), b = worker();
  assert.equal(a.calls.length, 0);
  const choices = a.synth.getVoices();
  assert.equal(choices[1].default, true);
  assert.notEqual(choices[1], b.synth.getVoices()[1]);
  assert.equal(choices.pop(), a.synth.getVoices()[1]);
  assert.equal(a.synth.getVoices().length, 2);
  assert.equal(a.calls.length, 1);
  const one = a.item('hello'), two = a.item('bonjour');
  two.lang = 'fr-CA';
  two.pitch = 1.5;
  const order = [];
  one.onstart = e => order.push([e.type, e.target === one]);
  one.addEventListener('end', e => order.push([e.type, e.charIndex]), { once: true });
  two.onend = e => order.push([e.type, e.charIndex]);
  a.synth.speak(one);
  a.synth.speak(two);
  assert.deepEqual(a.calls.at(-1), [1, 1, 'hello', 1, 1, 1]);
  assert.ok(a.synth.pending && a.synth.speaking && !b.synth.pending && !b.synth.speaking);
  a.update(1);
  a.update(2);
  assert.deepEqual(a.calls.at(-1), [1, 0, 'bonjour', 1, 1.5, 1]);
  assert.ok(!a.synth.pending && a.synth.speaking);
  a.update(2);
  assert.deepEqual(order, [['start', true], ['end', 5], ['end', 7]]);
  assert.ok(!a.synth.speaking && !a.synth.pending);
});

test('pause, cancellation during start and listener failure cannot finish another utterance', () => {
  const a = worker(), line = a.item('one'), later = a.item('two'), again = a.item('three');
  const events = [];
  line.onstart = () => { a.synth.cancel(); a.synth.speak(again); };
  line.onend = () => events.push('unexpected');
  line.onerror = e => events.push(e.error);
  later.onerror = e => events.push(e.error);
  again.addEventListener('end', () => { throw Error('only this listener'); });
  again.onend = () => events.push('end');
  a.synth.pause();
  a.synth.speak(line);
  a.synth.speak(later);
  assert.ok(!a.synth.speaking && a.synth.pending && a.synth.paused);
  a.synth.resume();
  a.update(2);
  assert.equal(a.synth.speaking, true);
  assert.deepEqual(events, ['interrupted', 'canceled']);
  a.update(2);
  assert.deepEqual(events, ['interrupted', 'canceled', 'end']);
  assert.equal(a.errors.length, 1);
  assert.equal(a.synth.speaking, false);
});

test('no voices, input and queue limits and idle cancellation never submit audio', async () => {
  const a = worker([]), b = worker(), result = [];
  for (const [env, text] of [[a, 'test'], [b, 'x'.repeat(4097)]]) {
    const item = env.item(text);
    item.onerror = event => result.push(event.error);
    env.synth.speak(item);
  }
  await Promise.resolve();
  assert.deepEqual(result, ['voice-unavailable', 'text-too-long']);
  b.synth.pause();
  for (let i = 0; i < 16; i++) b.synth.speak(b.item('queued'));
  assert.throws(() => b.synth.speak(b.item('overflow')), /queue is full/);
  b.synth.cancel();
  b.synth.resume();
  assert.ok(!b.synth.pending && !b.synth.speaking);
  assert.ok([...a.calls, ...b.calls].every(([verb]) => verb !== 1));
});
