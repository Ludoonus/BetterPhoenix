// SPDX-License-Identifier: Apache-2.0
import assert from 'node:assert/strict';
import test from 'node:test';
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
