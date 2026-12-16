// SPDX-License-Identifier: Apache-2.0
import assert from 'node:assert/strict';
import test from 'node:test';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';
import { editorInsertion } from '../native/plugins/compat/vencord/editor-insertion.js';

const insertion = overrides => ({
  match: /(?<=,textValue:(\i),.{1,30}editorRef:(\i),height:\i\}\)),\i/,
  replace: ', $self.Draw({ input: $2, content: $1 })',
  ...overrides
});
const declaration = (...items) => ({
  Draw() { throw Error('Detection must not run the component'); },
  patches: [{ find: 'editor', replacement: items }]
});

test('editor components receive only declared properties in original capture order', () => {
  const plugin = declaration(insertion(), { replace: 'return null;' });
  const binding = editorInsertion(plugin);
  assert.equal(binding.component, plugin.Draw);
  const ref = { current: {} };
  const props = binding.props({ textValue: 'Moss', editorRef: ref, privateData: true });
  assert.deepEqual(props, { input: ref, content: 'Moss' });
  assert.equal(props.input, ref);
  const reverse = declaration(insertion({ match: /editorRef:(\i),textValue:(\i)/,
    replace: ',$self.Draw({body:$2,anyRef:$1})' }));
  assert.deepEqual(editorInsertion(reverse).props({ textValue: 'next', editorRef: ref }),
    { body: 'next', anyRef: ref });
});

test('unknown captures, expressions and unsafe property names never become editor components', () => {
  for (const fields of [
    { match: /other:(\i),editorRef:(\i),textValue:(\i)/ },
    { match: /editorRef:(\i),editorRef:(\i)/ },
    { match: /textValue:(\i),field:(\i)/ },
    { match: /editorRef:(\i),(?:more),textValue:(?<item>\i)/ },
    { replace: ',$self.Draw({input:$2,content:$3})' },
    { replace: ',$self.Draw({input:$1,input:$2})' },
    { replace: ',$self.Draw({key:$1,content:$2})' },
    { replace: ',$self.Draw({input:$1,__proto__:$2})' },
    { replace: ',$self.Draw({input:$2,content:$1});alert(1)' },
    { replace: ',$self.Draw({input:$2,content:$1.toString()})' },
    { replace() { throw Error('No replacement evaluation'); } }
  ]) assert.equal(editorInsertion(declaration(insertion(fields))), undefined);
});

test('declarations honor predicates and reject absent or conflicting components', () => {
  const disabled = declaration(insertion());
  disabled.patches[0].predicate = () => false;
  assert.equal(editorInsertion(disabled), undefined);
  assert.equal(editorInsertion(declaration(insertion({ predicate: () => false }))), undefined);
  assert.throws(() => editorInsertion({ patches: declaration(insertion()).patches }), /ambiguous/);
  assert.throws(() => editorInsertion(declaration(insertion(), insertion())), /ambiguous/);
});

const commandHost = async () => {
  const path = new URL('../native/plugins/compat/commands.inc', import.meta.url);
  const text = await readFile(path, 'utf8');
  const program = text.match(/R"JS\(([\s\S]*?)\)JS"/)?.[1];
  assert.ok(program);
  const create = runInNewContext(program, {}, { filename: 'commands.inc', timeout: 500 });
  const host = create(true, () => {});
  return { ...host, send: async request => JSON.parse(await host.view(JSON.stringify(request))) };
};

test('a reviewed selection reaches only the sole registered local draft and is forgotten on reopen', async () => {
  const host = await commandHost();
  const deliveries = [];
  const payload = { openDraft: true, reviewedText: 'one\n雪 📬' };
  const action = (_, context) => { deliveries.push(context.reviewedText); };
  const remove = host.composer.register({ name: 'draft', execute: action }, 'Example');
  assert.ok((await host.send(payload)).error);
  const unregister = host.composer.registerDraft(action);
  assert.ok((await host.send(payload)).error);
  assert.deepEqual(deliveries, []);
  remove();
  assert.equal((await host.send(payload)).error, undefined);
  assert.equal((await host.send({ openDraft: true })).error, undefined);
  assert.deepEqual(deliveries, [payload.reviewedText, undefined]);
  unregister();
  assert.ok((await host.send(payload)).error);
  assert.equal(deliveries.length, 2);
  host.dispose();
});

test('invalid selection requests cannot execute or change an existing command selection', async () => {
  const host = await commandHost();
  let calls = 0;
  host.composer.registerDraft(() => { calls++; });
  const { commands } = JSON.parse(await host.view(''));
  const chosen = await host.send({ id: commands[0].id });
  const run = { revision: chosen.revision, values: [] };
  for (const reviewedText of [null, {}, 42, ' \t', 'nul\0suffix', 'a\u202eb', 'x'.repeat(2001)]) {
    assert.ok((await host.send({ openDraft: true, reviewedText })).error);
  }
  for (const request of [run, { openDraft: true, ...run }, { id: commands[0].id }]) {
    assert.ok((await host.send({ ...request, reviewedText: 'not part of a command' })).error);
  }
  assert.equal(calls, 0);
  assert.equal((await host.send(run)).error, undefined);
  assert.equal((await host.send({ openDraft: true, reviewedText: '📬'.repeat(1000) })).error, undefined);
  assert.equal(calls, 2);
  host.dispose();
});
