// SPDX-License-Identifier: Apache-2.0
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { runInNewContext } from 'node:vm';

// Run the actual embedded tree in a fresh realm. Only the nodes normally
// allocated by the native constructor are supplied here.
function embedded(file) {
  const source = readFileSync(new URL('../native/plugins/compat/' + file, import.meta.url), 'utf8');
  const pieces = source.matchAll(/R"(\w+)\(([\s\S]*?)\)\1"|#include "([\w-]+\.inc)"/g);
  return Array.from(pieces, ([, , body, include]) => include ? embedded(include) : body).join('');
}
const tree = embedded('addon_dom.inc');
function setup() {
  const document = {
    createElement(tag) {
      const tagName = tag.toUpperCase();
      return { ownerDocument: document, nodeType: 1, tagName, nodeName: tagName,
        style: {}, dataset: {}, childNodes: [], parentNode: null };
    },
    addEventListener() {}, removeEventListener() {}
  };
  document.head = document.createElement('head');
  document.body = document.createElement('body');
  const errors = [];
  const scope = { window: {}, document, console: { error: (...args) => errors.push(args) } };
  const api = runInNewContext(tree, scope);
  assert.equal(scope.window.MutationObserver, scope.MutationObserver);
  return { document, api, errors, ...scope.window };
}
test('observer options, deduplication, previous values and filtered changes', async () => {
  const { document, MutationObserver, MutationRecord } = setup();
  const root = document.body;
  const item = document.createElement('div');
  item.textContent = 'first';
  root.append(item);
  const batches = [];
  const observer = new MutationObserver(function (records, owner) {
    batches.push({ records, self: this, owner });
  });
  assert.throws(() => new MutationObserver(null), /callback/);
  assert.throws(() => observer.observe({}, { childList: true }), /node/);
  for (const options of [{}, { subtree: true }, { attributeFilter: 'id' },
    { attributes: false, attributeFilter: ['id'] }, { attributes: false, attributeOldValue: true },
    { characterData: false, characterDataOldValue: true }])
    assert.throws(() => observer.observe(root, options), { name: 'TypeError' });
  observer.observe(root, { subtree: true, attributeFilter: ['class', 'id'], characterDataOldValue: true });
  observer.observe(item, { attributeOldValue: true, attributeFilter: ['class'] });
  item.classList.add('ready');
  item.setAttribute('class', 'next');
  item.setAttribute('skip', 'value');
  item.removeAttribute('class');
  item.removeAttribute('class');
  item.firstChild.nodeValue = 'second';
  assert.equal(batches.length, 0);
  await Promise.resolve();
  assert.equal(batches.length, 1);
  const [{ records, self, owner }] = batches;
  assert.equal(self, observer);
  assert.equal(owner, observer);
  assert.ok(records.every(r => r instanceof MutationRecord && r.attributeNamespace === null));
  assert.deepEqual(Array.from(records, r => [r.type, r.attributeName, r.oldValue]), [
    ['attributes', 'class', null], ['attributes', 'class', 'ready'], ['attributes', 'class', 'next'],
    ['characterData', null, 'first']
  ]);
  assert.equal(records[3].target, item.firstChild);
  observer.observe(root, { childList: true });
  item.firstChild.data = 'ignored';
  assert.equal(observer.takeRecords().length, 0);
});

test('fragment insertion, siblings and replacement produce stable records', async () => {
  const { document, MutationObserver } = setup();
  const root = document.body;
  const fragment = document.createDocumentFragment();
  root.append('left', 'right');
  const [left, right] = root.childNodes;
  const a = document.createElement('b'), b = document.createElement('i');
  fragment.append(a, b);
  let calls = 0;
  const observer = new MutationObserver(() => calls++);
  observer.observe(fragment, { childList: true });
  observer.observe(document, { childList: true, subtree: true });
  assert.equal(root.insertBefore(fragment, right), fragment);
  const records = observer.takeRecords();
  assert.equal(records.length, 2);
  assert.equal(records[0].target, fragment);
  assert.equal(records[0].removedNodes.item(0), a);
  assert.equal(records[0].removedNodes.item(1), b);
  assert.equal(records[0].removedNodes.item(2), null);
  assert.equal(records[1].target, root);
  assert.equal(records[1].previousSibling, left);
  assert.equal(records[1].nextSibling, right);
  assert.equal(records[1].addedNodes.item(1), b);
  const next = document.createElement('em');
  assert.equal(root.replaceChild(next, a), a);
  const [change] = observer.takeRecords();
  assert.equal(change.removedNodes[0], a);
  assert.equal(change.addedNodes[0], next);
  assert.equal(change.previousSibling, left);
  assert.equal(change.nextSibling, b);
  root.textContent = 'done';
  const changes = observer.takeRecords();
  assert.equal(changes.length, 1);
  assert.equal(changes[0].removedNodes.length, 4);
  assert.equal(changes[0].addedNodes[0].data, 'done');
  assert.equal(records[1].addedNodes[0], a);
  await Promise.resolve();
  assert.equal(calls, 0);
});

test('detached descendants stay observable only until the removal is delivered', async () => {
  const { document, MutationObserver } = setup();
  const parent = document.createElement('div');
  const child = document.createElement('strong');
  parent.append(child);
  document.body.append(parent);
  const types = [];
  const observer = new MutationObserver(records => types.push(...records.map(r => r.type)));
  observer.observe(document.body, { childList: true, subtree: true, attributes: true });
  parent.remove();
  child.setAttribute('id', 'until-delivered');
  await Promise.resolve();
  child.removeAttribute('id');
  await Promise.resolve();
  assert.deepEqual(types, ['childList', 'attributes']);
  document.body.append(parent);
  parent.remove();
  observer.observe(document.body, { childList: true, subtree: true, attributes: true });
  child.setAttribute('id', 'ignored');
  assert.equal(observer.takeRecords().length, 2);
  document.body.append(parent);
  observer.disconnect();
  await Promise.resolve();
  assert.equal(types.length, 2);
});

test('lifecycle observers see only their plugin document and retire on stop', async () => {
  const { document, MutationObserver, api, errors } = setup();
  const other = setup();
  const seen = [];
  api.installThemeSheet('about:blank', () => {});
  const plugin = { observer(record) {
    assert.equal(this, plugin);
    seen.push(record.type);
    if (seen.length === 1) throw new Error('deliberate');
  } };
  api.activate(plugin);
  const observer = new MutationObserver(() => seen.push('direct'));
  assert.throws(() => observer.observe(other.document.body, { childList: true }), /node/);
  observer.observe(document.body, { childList: true });
  other.document.body.append('other');
  document.head.append('ours');
  document.body.append('ours');
  document.body.setAttribute('hidden', '');
  await Promise.resolve();
  assert.deepEqual(seen, ['childList', 'childList', 'direct']);
  assert.equal(errors.length, 1);
  document.body.append('queued');
  api.deactivate();
  api.dispose();
  await Promise.resolve();
  assert.equal(seen.length, 3);
  assert.equal(observer.takeRecords().length, 0);
  api.activate(plugin);
  document.head.append('again');
  await Promise.resolve();
  assert.equal(seen.length, 4);
  api.dispose();
});

test('observer callbacks can modify the tree, throw and disconnect during delivery', async () => {
  const { document, MutationObserver, errors } = setup();
  const seen = [];
  const writer = new MutationObserver(records => {
    seen.push(['writer', records.length]);
    if (seen.length === 1) {
      document.body.append('next');
      ignored.disconnect();
      throw new Error('deliberate');
    }
  });
  const reader = new MutationObserver(records => seen.push(['reader', records.length]));
  const ignored = new MutationObserver(() => seen.push('should not run'));
  for (const observer of [writer, reader, ignored]) observer.observe(document.body, { childList: true });
  document.body.append('initial');
  await Promise.resolve();
  await Promise.resolve();
  assert.deepEqual(seen, [['writer', 1], ['reader', 2], ['writer', 1]]);
  assert.equal(errors.length, 1);
  assert.equal(reader.takeRecords().length, 0);
});

test('a rejected tree mutation preserves all nodes and delivers no records', () => {
  const { document, MutationObserver } = setup();
  const root = document.body, first = document.createElement('article');
  const second = document.createElement('section');
  root.append(first, second);
  const observer = new MutationObserver(() => {});
  observer.observe(root, { childList: true, subtree: true });
  assert.throws(() => root.replaceChildren(first, root), { name: 'TypeError' });
  assert.equal(root.firstChild, first);
  assert.equal(root.lastChild, second);
  assert.equal(first.nextSibling, second);
  assert.equal(observer.takeRecords().length, 0);
  assert.throws(() => root.replaceChild(root, second), { name: 'TypeError' });
  assert.equal(root.lastChild, second);
  assert.equal(observer.takeRecords().length, 0);
});
