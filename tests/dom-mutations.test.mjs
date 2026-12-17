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
function setup(setNativeRange) {
  const document = {
    bpSetFieldRange: setNativeRange,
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
  assert.equal(scope.window.Notification, scope.Notification);
  assert.equal(scope.window.CSSStyleDeclaration, scope.CSSStyleDeclaration);
  return { document, api, errors, ...scope.window };
}
test('shadow roots keep private controls, queries and observations inside their host', () => {
  const { document, ShadowRoot, DocumentFragment, MutationObserver } = setup();
  const host = document.createElement('control-group');
  const outer = host.attachShadow({mode:'open'});
  const inner = document.createElement('div');
  outer.append(inner);
  const root = inner.attachShadow({mode:'closed'});
  assert.ok(root instanceof ShadowRoot && root instanceof DocumentFragment);
  assert.equal(root.host, inner);
  assert.equal(host.shadowRoot, outer);
  assert.equal(inner.shadowRoot, null);
  assert.equal(root.parentNode, null);
  const control = document.createElement('button');
  control.id = 'action';
  document.body.append(host);
  const observer = new MutationObserver(() => {});
  observer.observe(document.body, {childList:true, subtree:true});
  root.append(control);
  assert.equal(observer.takeRecords().length, 0);
  assert.equal(root.getElementById('action'), control);
  assert.equal(document.querySelector('#action'), null);
  assert.equal(outer.querySelector('#action'), null);
  assert.equal(host.contains(control), false);
  assert.equal(control.getRootNode(), root);
  assert.equal(control.getRootNode({composed:true}), document);
  assert.equal(control.isConnected, true);
  assert.throws(() => root.append(host), /Invalid child/);
  assert.throws(() => document.body.append(root), /Invalid child/);
  assert.throws(() => host.attachShadow({mode:'closed'}), /Unsupported shadow host/);
  assert.throws(() => document.createElement('input').attachShadow({mode:'open'}), /Unsupported shadow host/);
  assert.throws(() => root.cloneNode(true), /Cannot clone/);
  assert.equal(host.cloneNode(true).shadowRoot, null);
  observer.disconnect();
  host.remove();
  assert.equal(control.getRootNode({composed:true}), host);
  assert.equal(control.isConnected, false);
});

test('composed clicks cross shadow hosts with retargeting and closed paths stay private', () => {
  const {document, Event} = setup();
  const host = document.createElement('div');
  const root = host.attachShadow({mode:'closed'});
  const button = document.createElement('button');
  root.append(button);
  document.body.append(host);
  const events = [];
  for (const node of [button, root, host, document]) node.addEventListener('click', e => {
    events.push([node === e.currentTarget, e.target === button, e.target === host,
      e.composedPath()[0] === button, e.composedPath().includes(root), e.eventPhase]);
  });
  button.dispatchEvent(new Event('click',{bubbles:true}));
  assert.deepEqual(events.splice(0), [[true,true,false,true,true,2],[true,true,false,true,true,3]]);
  button.click();
  assert.deepEqual(events, [[true,true,false,true,true,2],[true,true,false,true,true,3],
    [true,false,true,false,false,2],[true,false,true,false,false,3]]);
});

test('native panel paint uses closed shadow contents and keeps each widget stylesheet local', () => {
  const {document, api} = setup();
  const host = document.createElement('div');
  host.textContent = 'light content';
  host.style.setProperty('--ink','#123456');
  const root = host.attachShadow({mode:'closed'});
  const sheet = document.createElement('style');
  sheet.textContent = '.action{background:var(--ink);width:99px;height:30px}';
  const button = document.createElement('button');
  button.className = 'action';
  button.textContent = 'Private';
  let clicked = 0;
  button.onclick = () => ++clicked;
  root.append(sheet, button);
  const sibling = document.createElement('div');
  sibling.className = 'action';
  document.body.append(host, sibling);
  const layout = runInNewContext(embedded('panel_layout.inc'),
    {document, window:{innerWidth:1200,innerHeight:720}}, {timeout:1000});
  const panel = layout(() => undefined, undefined, undefined, undefined, undefined, api.shadowFor);
  const paint = () => panel.paint(320,false,'.action{background:#654321!important;height:14px}',0,false);
  const frame = paint();
  const ink = frame[1].filter(op => op[0]===0 && op[5]===0xff123456);
  assert.equal(ink.length,1);
  assert.deepEqual(Array.from(ink[0].slice(3,5)),[99,30]);
  assert.equal(frame[1].filter(op=>op[0]===0 && op[5]===0xff654321).length,1);
  assert.ok(!JSON.stringify(frame[1]).includes('light content'));
  panel.event(ink[0][1]+5,ink[0][2]+5,'click');
  assert.equal(clicked,1);
  sheet.textContent = '.action{background:#c0ffee;height:19px}';
  assert.ok(paint()[1].some(op => op[0]===0 && op[5]===0xffc0ffee && op[4]===19));
  host.remove();
  assert.ok(!paint()[1].some(op => op[0]===0 && op[5]===0xffc0ffee));
});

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

test('reflected properties and classList share ordered attribute changes, including removals', () => {
  const {document, MutationObserver} = setup();
  const node = document.createElement('button');
  const tokens = node.classList;
  const watch = new MutationObserver(() => assert.fail('drained records must stay drained'));
  watch.observe(node, {attributes:true, attributeOldValue:true});
  assert.equal(node.className, '');
  assert.equal(node.id, '');
  assert.equal(node.title, '');
  assert.equal(node.matches('[id],[class],[title]'), false);
  node.className = 'a b b';
  node.id = 'bar';
  node.title = 'Playback';
  assert.equal(node.getAttribute('class'), 'a b b');
  assert.ok(node.matches('button#bar.b[title="Playback"]'));
  assert.equal(node.classList, tokens);
  assert.deepEqual([...tokens], ['a','b']);
  assert.equal(tokens.length, 2);
  assert.equal(tokens.toggle('b', true), true);
  assert.equal(tokens.toggle('absent', false), false);
  assert.equal(tokens.replace('absent', 'c'), false);
  assert.equal(tokens.replace('a','c'), true);
  assert.equal(tokens.item(2), null);
  assert.equal(tokens.item(0), 'c');
  assert.equal(String(tokens), 'c b');
  node.removeAttribute('class');
  assert.equal(node.hasAttribute('class'), false);
  assert.equal(tokens.length, 0);
  assert.equal(node.toggleAttribute('id'), false);
  assert.equal(node.toggleAttribute('id', false), false);
  assert.equal(node.toggleAttribute('id', true), true);
  assert.ok(node.matches('[id]'));
  node.setAttribute('title', 'Queue');
  node.removeAttribute('title');
  assert.equal(node.title, '');
  tokens.remove('absent');
  tokens.value = 'restored';
  assert.deepEqual(Array.from(watch.takeRecords(), r => [r.attributeName, r.oldValue]), [
    ['class',null],['id',null],['title',null],['class','a b b'],['class','c b'],
    ['id','bar'],['id',null],['title','Playback'],['title','Queue'],['class',null]
  ]);
  watch.disconnect();
});

test('class token iteration, replacement order and invalid multi-token operations preserve the element', () => {
  const {document, MutationObserver} = setup();
  const row = document.createElement('div');
  row.className = 'one two three';
  const list = row.classList;
  const context = {};
  const seen = [];
  list.forEach(function (token, index, owner) {
    assert.equal(owner,list);
    assert.equal(this,context);
    seen.push([index,token]);
  },context);
  assert.deepEqual(Array.from(list.entries(), pair => [...pair]), seen);
  assert.deepEqual([...list.keys()], [0,1,2]);
  const watch = new MutationObserver(() => assert.fail('unexpected mutation'));
  watch.observe(row,{attributes:true});
  assert.throws(() => list.add('four',' '), /whitespace/);
  assert.throws(() => list.remove('one',''), /required/);
  assert.throws(() => list.replace('two','a b'), /whitespace/);
  assert.throws(() => list.toggle('\t'), /whitespace/);
  assert.equal(watch.takeRecords().length,0);
  watch.disconnect();
  assert.deepEqual([...list], ['one','two','three']);
  assert.equal(list.replace('one','three'), true);
  assert.equal(row.className, 'three two');
  list.add('non\u00a0breaking');
  assert.equal(list.contains('non\u00a0breaking'), true);
});

test('rejected edits preserve the source and destination even without observers', () => {
  const {document} = setup();
  const pane = document.createElement('div'), child = document.createElement('b');
  pane.append('keep', child);
  document.body.append(pane);
  const other = document.createElement('i');
  document.head.append(other);
  assert.throws(() => pane.replaceChildren(other, document.body), /Invalid child/);
  assert.throws(() => child.replaceWith(pane), /Invalid child/);
  assert.throws(() => pane.replaceChildren(...Array(2049).fill('x')), /Too many children/);
  assert.equal(pane.firstChild.data, 'keep');
  assert.equal(pane.lastChild, child);
  assert.equal(other.parentNode, document.head);
  assert.equal(pane.parentNode, document.body);
});

test('sibling operations move existing nodes and replace a fragment in one observed step', () => {
  const {document,MutationObserver} = setup();
  const list = document.createElement('section'), a = document.createElement('a');
  const b = document.createElement('b'), c = document.createElement('i');
  a.textContent = 'A'; b.textContent = 'B'; c.textContent = 'C';
  document.body.append(list);
  list.append(a,c);
  c.before(b);
  a.after('(',b,')');
  assert.equal(list.textContent, 'A(B)C');
  const fragment = document.createDocumentFragment();
  fragment.append('x','y');
  const watch = new MutationObserver(() => {});
  watch.observe(list,{childList:true});
  b.replaceWith(fragment);
  const entries = watch.takeRecords();
  assert.equal(entries.length, 1);
  assert.equal(entries[0].previousSibling.data, '(');
  assert.equal(entries[0].nextSibling.data, ')');
  assert.equal(entries[0].removedNodes[0], b);
  assert.deepEqual(Array.from(entries[0].addedNodes,n=>n.data),['x','y']);
  assert.equal(fragment.firstChild, null);
  assert.equal(b.getRootNode(), b);
  assert.equal(a.getRootNode(), document);
  assert.equal(list.firstElementChild, a);
  assert.equal(list.lastElementChild, c);
  assert.equal(list.childElementCount, 2);
  b.before('detached');
  c.replaceWith();
  assert.equal(list.textContent, 'A(xy)');
  watch.disconnect();
});

test('adjacent markup uses the same inert parser, ordering and limits as innerHTML', () => {
  const {document} = setup();
  const button = document.createElement('button'), label = document.createElement('span');
  assert.equal(button.insertAdjacentElement('afterend',label),null);
  assert.throws(() => button.insertAdjacentHTML('beforebegin','test'), /parent/);
  document.body.append(button);
  button.insertAdjacentText('AfterEnd','<after>');
  button.insertAdjacentText('beforebegin','before');
  button.insertAdjacentHTML('afterbegin','<kbd id="k">K&amp;</kbd>');
  assert.equal(button.insertAdjacentElement('beforeend',label),label);
  assert.equal(button.outerHTML, '<button><kbd id="k">K&amp;</kbd><span></span></button>');
  assert.equal(document.body.textContent,'beforeK&<after>');
  assert.throws(() => button.insertAdjacentText('other','x'), /position/);
  assert.throws(() => button.insertAdjacentElement('afterend',document.createTextNode('x')), /element/);
  assert.throws(() => { button.outerHTML='<span>'.repeat(18); }, /nested/);
  assert.equal(button.parentElement,document.body);
  button.outerHTML = '<b>New</b><script>blocked()</script>';
  assert.equal(button.isConnected,false);
  assert.equal(document.body.firstElementChild.tagName,'B');
  assert.equal(document.body.querySelector('script'),null);
});

test('element collections reflect reorders and class edits, and ignore text and unrelated roots', () => {
  const {document} = setup();
  const pane = document.createElement('div'), q = document.createElement('div');
  document.body.append('label',pane,q);
  const rows = pane.getElementsByClassName('ready  card'), all=document.getElementsByTagName('DiV');
  const inside = pane.getElementsByTagName('*');
  assert.equal(all.length,2);
  assert.equal(rows.length,0);
  assert.equal(0 in rows,false);
  pane.innerHTML = '<p id="first" class="card ready">a</p> text <p class="card">b</p>';
  const a=pane.firstElementChild, b=pane.lastElementChild;
  assert.equal(inside.length,2);
  assert.equal(rows.namedItem('first'),a);
  assert.equal(0 in rows,true);
  assert.equal(rows[0],a);
  assert.equal(rows.item(1),null);
  b.classList.add('ready');
  assert.deepEqual([...rows],[a,b]);
  b.after(a);
  assert.deepEqual([...rows],[b,a]);
  b.removeAttribute('class');
  assert.deepEqual([...rows],[a]);
  q.append(a);
  assert.equal(rows.length,0);
  assert.deepEqual([...document.getElementsByClassName('ready')],[a]);
  assert.equal(document.getElementsByClassName(' ').length,0);
});

test('deep clones keep visible values without sharing event listeners, React state or mutable fields', () => {
  const {document} = setup();
  const box=document.createElement('section');
  box.innerHTML = '<button title="run" id="copy">Click</button>';
  const source = box.firstElementChild;
  source.style.marginLeft='12px';
  source.dataset.status='original';
  source.state={ private:true };
  source.addEventListener('click',()=>assert.fail('shared listener'));
  assert.equal(box.cloneNode().childNodes.length,0);
  const clone=box.cloneNode(true);
  assert.equal(clone.outerHTML,box.outerHTML);
  const copy=clone.firstElementChild;
  assert.equal(clone.isConnected,false);
  assert.equal(copy.parentElement,clone);
  assert.notEqual(copy,source);
  assert.equal(copy.style.marginLeft,'12px');
  assert.equal(copy.dataset.status,'original');
  assert.equal(copy.state,undefined);
  copy.click();
  copy.dataset.status='clone';
  copy.style.marginLeft='6px';
  copy.firstChild.data='Done';
  assert.equal(source.dataset.status,'original');
  assert.equal(source.style.marginLeft,'12px');
  assert.equal(source.textContent,'Click');
  const tree=document.createDocumentFragment();
  tree.append(clone);
  assert.equal(tree.cloneNode(true).firstChild.textContent,'Done');
});

test('inline style values, priorities, removals and direct assignments share one live declaration', () => {
  const {document,CSSStyleDeclaration,MutationObserver} = setup();
  const node=document.createElement('button'), style=node.style;
  assert.ok(style instanceof CSSStyleDeclaration);
  assert.equal(node.hasAttribute('style'),false);
  const observer = new MutationObserver(()=>{});
  observer.observe(node,{attributeFilter:['style'],attributeOldValue:true});
  style.setProperty('background-color','red','Important');
  assert.equal(style.backgroundColor,'red');
  assert.equal(style['background-color'],'red');
  assert.equal(style.getPropertyPriority('background-color'),'important');
  assert.equal(style.cssText,'background-color: red !important;');
  style.setProperty('background-color','orange','wrong');
  style.setProperty('background-color','blue !important');
  assert.equal(style.backgroundColor,'red');
  style.backgroundColor='blue';
  style.setProperty('--MyColor','#DECAFB');
  assert.equal(style.getPropertyPriority('background-color'),'');
  assert.equal(style.getPropertyValue('--mycolor'),'');
  assert.equal(style[1],'--MyColor');
  assert.equal(style.item(8),'');
  assert.equal(style.length,2);
  assert.deepEqual([...style], ['background-color','--MyColor']);
  assert.equal(node.matches('[style]'),true);
  assert.equal(style.removeProperty('background-color'),'blue');
  assert.equal(style.removeProperty('background-color'),'');
  style.setProperty('--MyColor',null,'unknown');
  assert.equal(style.length,0);
  node.removeAttribute('style');
  assert.equal(node.hasAttribute('style'),false);
  assert.deepEqual(Array.from(observer.takeRecords(),r=>r.oldValue), [
    null,'background-color: red !important;','background-color: blue;',
    'background-color: blue; --MyColor: #DECAFB;','--MyColor: #DECAFB;',''
  ]);
  observer.disconnect();
});

test('CSS text honors quoted semicolons, functions, duplicate rules, cloning and the native limit', () => {
  const {document} = setup();
  const node=document.createElement('div'), style=node.style;
  node.setAttribute('style','background-image:url("data:image/png;base64,AA=="); --Mixed: "a;b:c";' +
    ' /* x:y; */ margin-left: 2px !important; margin-left: 5px; bad ; color:var(--fg, red)');
  assert.equal(style.length,4);
  assert.equal(style.getPropertyValue('--Mixed'),'"a;b:c"');
  assert.equal(style.backgroundImage,'url("data:image/png;base64,AA==")');
  assert.equal(style.marginLeft,'2px');
  assert.equal(style.getPropertyPriority('margin-left'),'important');
  assert.equal(style.color,'var(--fg, red)');
  assert.equal(node.getAttribute('style'),style.cssText);
  const clone=node.cloneNode(true);
  assert.equal(clone.style.cssText,style.cssText);
  assert.equal(clone.style.marginLeft,'2px');
  assert.equal(clone.style.getPropertyPriority('margin-left'),'important');
  assert.throws(()=>{style.cssText='--property:1;'.repeat(513);},/Too many/);
  assert.equal(style.length,4);
  const source=Object.freeze({color:'red',height:24});
  node.style=source;
  assert.equal(node.style,style);
  assert.equal(style.height,'24');
  style.color='blue';
  assert.equal(source.color,'red');
  node.style='color:purple';
  assert.equal(style.cssText,'color: purple;');
  delete style.color;
  assert.equal(style.color,'');
  assert.equal(clone.style.length,4);
});

test('computed styles follow measured native boxes, inheritance, repaint and retirement', () => {
  const { document, getComputedStyle, CSSStyleDeclaration } = setup();
  const rule=document.createElement('style');
  rule.textContent=':root{--KeyColor:#112233;color:var(--KeyColor);font-size:18px;font-weight:600}' +
    '.slot{width:140px;height:38px;background:#aa33ee;opacity:0.75;margin-left:4px}';
  document.head.append(rule);
  const item=document.createElement('div');
  item.className='slot';
  document.body.append(item);
  const view=getComputedStyle(item);
  assert.ok(view instanceof CSSStyleDeclaration);
  assert.throws(()=>getComputedStyle({nodeType:1}),/plugin-owned/);
  assert.throws(()=>getComputedStyle(item,'::before'),/pseudo-element/);
  assert.throws(()=>{ view.color='red'; }, /read-only/);
  assert.throws(()=>view.setProperty('color','red'),/read-only/);
  assert.throws(()=>view.removeProperty('color'),/read-only/);
  assert.throws(()=>{delete view.opacity;},/read-only/);
  const layout=runInNewContext(embedded('panel_layout.inc'),
    {document,window:{innerWidth:1200,innerHeight:720}},{timeout:1000});
  const panel=layout(() => undefined);
  const paint = () => panel.paint(320,false,'',0,false);
  const pixels=paint()[1];
  assert.ok(pixels.some(op=>op[0]===0 && op[3]===140 && op[4]===38));
  assert.equal(view.width,'140px');
  assert.equal(view.height,'38px');
  assert.equal(view.marginLeft,'4px');
  assert.equal(view.getPropertyValue('--KeyColor'),'#112233');
  assert.equal(view.getPropertyValue('--keycolor'),'');
  assert.equal(view.color,'rgb(17, 34, 51)');
  assert.equal(view.backgroundColor,'rgb(170, 51, 238)');
  assert.equal(view.fontSize,'18px');
  assert.equal(view.fontWeight,'600');
  assert.equal(view.opacity,'0.75');
  assert.equal(view.visibility,'visible');
  assert.equal(view.getPropertyPriority('color'),'');
  assert.ok([...view].includes('--KeyColor'));
  item.style.setProperty('width','71px','important');
  item.style.setProperty('background-color','var(--KeyColor)');
  assert.equal(item.getBoundingClientRect().width,140);
  paint();
  assert.equal(view.width,'71px');
  assert.equal(view.backgroundColor,'rgb(17, 34, 51)');
  assert.equal(item.getBoundingClientRect().width,71);
  item.style.removeProperty('width');
  paint();
  assert.equal(view.width,'140px');
  item.remove();
  assert.equal(view.width,'');
  assert.equal(view.color,'');
  assert.equal(view.backgroundColor,'var(--KeyColor)');
  assert.equal(item.getBoundingClientRect().width,0);
});

test('visibility and focus follow the client once per edge without claiming pointer input', () => {
    const {document,api,addEventListener,removeEventListener} = setup();
    const seen=[];
    function record(event) {
        seen.push([event.type,document.hasFocus(),document.visibilityState,document.hidden]);
    }
    document.addEventListener('visibilitychange',record);
    addEventListener('focus',record);
    addEventListener('blur',record);
    api.updateWindow(false,true);
    api.updateWindow(true,true);
    api.updateWindow(true,true);
    api.updateWindow(true,false);
    api.updateWindow(true,true);
    api.updateWindow(false,true);
    removeEventListener('focus',record);
    document.removeEventListener('visibilitychange',record);
    api.updateWindow(true,true);
    assert.deepEqual(seen, [
        ['visibilitychange',true,'visible',false], ['focus',true,'visible',false],
        ['blur',false,'visible',false], ['focus',true,'visible',false],
        ['blur',false,'hidden',true], ['visibilitychange',false,'hidden',true]
    ]);
    assert.ok(!document.interactive);
    assert.throws(() => { document.hidden = true; }, TypeError);
});

test('CSS feature detection and numeric character references work before first render', () => {
    const {document}=setup();
    const el=document.createElement('div');
    for (const property of ['transition','transform','transition-duration','opacity','backgroundPosition'])
        assert.ok(property in el.style);
    assert.ok(!('fakeProperty' in el.style));
    assert.equal(el.style.length,0);
    el.style.transform='none';
    assert.ok(0 in el.style);
    assert.ok(!(1 in el.style));
    el.innerHTML='&#10052 &#x2744; &#x1f5a5X &#65&#66; &#0; &#999999999; &amp; &amp';
    assert.equal(el.textContent,'❄ ❄ 🖥X AB \ufffd \ufffd & &amp');
    el.addEventListener('transitionend',()=>{});
    assert.ok(!document.interactive);
});

function motionFixture(measure) {
    const scope={window:{innerWidth:1120,innerHeight:720},document:{
        addEventListener() {},removeEventListener() {},
        createElement(tag) {
            const tagName=tag.toUpperCase();
            return {ownerDocument:this,nodeType:1,tagName,nodeName:tagName,
                style:{},dataset:{},childNodes:[],parentNode:null};
        }
    }};
    const {document}=scope;
    document.head=document.createElement('head');
    document.body=document.createElement('body');
    runInNewContext(tree,scope);
    const {paint}=runInNewContext(embedded('panel_layout.inc'),scope)(()=>0xffffffff,measure);
    const layer=document.createElement('div');
    layer.style.cssText='position:fixed;pointer-events:none';
    const item=document.createElement('div');
    item.style.cssText='position:absolute;top:-40px;left:600px;width:20px;height:20px;transition:20s linear';
    item.innerHTML='&#9733';
    layer.appendChild(item);
    document.body.appendChild(layer);
    return {scope,layer,item,
        draw:(time,reduced=false,clockOnly=false)=>paint(320,false,'',time,reduced,undefined,2048,clockOnly)};
}

test('passive layers stay click-through, paint only the occupied bounds and dispatch transitions once', async()=>{
    const {scope,layer,item,draw}=motionFixture();
    const events=[];
    layer.addEventListener('transitionend',event=>{
        assert.ok(event instanceof scope.window.TransitionEvent);
        assert.equal(event.target,item);
        assert.equal(event.currentTarget,layer);
        events.push([event.propertyName,event.elapsedTime,event.bubbles]);
    });
    draw(0);
    item.style.transform='translate(80px,800px) rotate(2turn)';
    const start=draw(100);
    assert.equal(start[0],1);
    assert.equal(start[3],1);
    const [height,ops,hits,moving,,bounds]=draw(5100);
    assert.equal(hits.length,0);
    assert.equal(moving,1);
    assert.ok(height<=128 && bounds[0]<=128);
    const glyph=ops.find(op=>op[0]===1);
    assert.equal(glyph[6],'★');
    assert.equal(glyph[1]+bounds[1],620);
    assert.equal(glyph[2]+bounds[2],160);
    assert.equal(glyph[15],180);
    assert.equal(draw(20099)[3],1);
    assert.equal(draw(20100)[3],0);
    assert.equal(draw(22000)[3],0);
    assert.deepEqual(events,[]);
    await Promise.resolve();
    assert.deepEqual(events,[['transform',20,true]]);
    assert.ok(!scope.document.interactive);
});

test('reversal, reduced motion, removal and reinsertion cannot leak transitions into a reused node',async()=>{
    const {layer,item,draw}=motionFixture();
    const events=[];
    for (const name of ['transitionend','transitioncancel']) layer.addEventListener(name,event=>{
        events.push([event.type,event.propertyName,event.elapsedTime]);
        if(event.type==='transitionend') item.remove();
    });
    draw(0);
    item.style.opacity='.1';
    draw(100);
    draw(5100);
    item.style.opacity='1';
    draw(5100);
    await Promise.resolve();
    assert.deepEqual(events,[['transitioncancel','opacity',5]]);
    draw(10100);
    item.remove();
    layer.appendChild(item);
    item.style.opacity='.7';
    assert.equal(draw(10101)[3],0);
    await Promise.resolve();
    assert.equal(events.length,1);
    item.style.opacity='0';
    item.style.transform='translate(0px,100px) rotate(180deg)';
    assert.equal(draw(10102,true)[3],0);
    await Promise.resolve();
    assert.equal(events.length,2);
    assert.equal(events[1][0],'transitionend');
    assert.equal(item.parentNode,null);
});

test('clock-only samples match full layout, invalidate on resize and retire after the last transition', async()=>{
    const a=motionFixture(),b=motionFixture();
    const completed=[];
    a.layer.addEventListener('transitionend',event=>completed.push(event.propertyName));
    for (const x of [a,b]) {
        x.draw(1);
        x.item.style.transform='translate(60px,320px) rotate(1turn)';
        x.item.style.opacity='.3';
        x.draw(20);
    }
    for (const time of [200,1400,8913,19203,20020]) {
        if (time===8913) for (const x of [a,b]) x.scope.window.innerWidth=640;
        const fast=a.draw(time,false,true),full=b.draw(time);
        assert.deepEqual(JSON.parse(JSON.stringify(fast)),JSON.parse(JSON.stringify(full)));
    }
    await Promise.resolve();
    assert.deepEqual(completed.sort(),['opacity','transform']);
    a.item.style.left='5px';
    const frame=a.draw(21000);
    assert.equal(frame[1][0][1]+frame[5][1],65);
    a.layer.remove();
    assert.equal(a.draw(22000)[1].length,0);
});

test('many positioned copies of a glyph share intrinsic measurement without widening to the viewport',()=>{
    let measured=0;
    const {item,layer,draw}=motionFixture((_text,_width,_size,_mono,_bold,intrinsic)=>{
        if (intrinsic) { ++measured; return 18; }
    });
    item.style.top='15px';
    item.style.removeProperty('width');
    item.style.removeProperty('height');
    for(let i=1;i<90;++i) {
        const child=item.cloneNode(true);
        child.style.left=(i*10)+'px';
        layer.appendChild(child);
    }
    const frame=draw(1);
    assert.equal(frame[1].length,90);
    assert.ok(frame[1].every(op=>op[0]===1 && op[3]===18));
    assert.equal(frame[7],1);
    assert.equal(measured,1);
});

test('both window references report the same unavailable desktop permission and allow an in-app fallback', async () => {
  const { Notification } = setup();
  assert.equal(Notification.permission, 'denied');
  let result;
  const response = Notification.requestPermission(value => { result = value; });
  assert.equal(result, undefined);
  assert.equal(await response, 'denied');
  assert.equal(result, 'denied');
  assert.equal(await Notification.requestPermission(), 'denied');
  assert.throws(() => new Notification('sample'), /unavailable/);
});

test('active native fields expose UTF-16 ranges now and emit changes on the next input frame', () => {
  const input = 'a\n👋bc';
  const calls = [];
  const { document, getSelection } = setup((id, first, last, backward) => {
    calls.push([id, first, last, backward]);
    const end = Math.min(input.length, last);
    const start = Math.min(first, end);
    return [start, input.slice(start, end)];
  });
  assert.equal(document.bpSetFieldRange, undefined);
  const field = document.createElement('textarea');
  const other = document.createElement('input');
  document.body.append(field, other);
  document.bpDialog = document.body;
  document.activeElement = field;
  assert.equal(document.body.select, undefined);
  assert.equal(document.bpFieldSelection(field, 0, '', 27), true);
  let changes = 0;
  document.addEventListener('selectionchange', () => { changes++; });
  other.select();
  assert.equal(calls.length, 0);
  field.setSelectionRange(2, 4, 'backward');
  assert.deepEqual(calls, [[27, 2, 4, true]]);
  const range = getSelection();
  assert.deepEqual([String(range), range.anchorOffset, range.focusOffset], ['👋', 4, 2]);
  assert.equal(field.selectionDirection, 'backward');
  assert.equal(changes, 0);
  assert.equal(document.bpFieldSelection(field, 2, '👋', 27), true);
  assert.equal(document.bpFieldSelection(field, 2, '👋', 27), false);
  assert.equal(changes, 1);
  field.select();
  assert.deepEqual([field.selectionStart, field.selectionEnd], [0, input.length]);
  field.selectionStart = 2;
  field.selectionEnd = 5;
  assert.equal(String(range), '👋b');
  assert.equal(document.bpFieldSelection(field, 2, '👋b', 27), true);
  assert.equal(changes, 2);
  field.remove();
  const size = calls.length;
  field.setSelectionRange(1, 2);
  assert.equal(calls.length, size);
  assert.equal(range.rangeCount, 0);
  assert.equal(field.selectionStart, null);
});

test('failed or interrupted range requests cannot target a replacement edit', () => {
  let attempted = 0;
  const { document, getSelection } = setup(() => { attempted++; return null; });
  const field = document.createElement('input'), next = document.createElement('textarea');
  document.body.append(field, next);
  document.bpDialog = document.body;
  document.activeElement = field;
  document.bpFieldSelection(field, 0, 'first', 3);
  field.setSelectionRange(0, 1);
  assert.equal(String(getSelection()), 'first');
  assert.throws(() => field.setSelectionRange(1), { name: 'TypeError' });
  field.setSelectionRange({ valueOf() {
    document.activeElement = next;
    document.bpFieldSelection(next, 3, 'two', 4);
    return 0;
  } }, 5);
  assert.equal(attempted, 1);
  assert.equal(String(getSelection()), 'two');
  assert.equal(getSelection().anchorNode, next);
  assert.equal(field.selectionStart, null);
});

test('standalone target isolation, object listeners, cancellation, one-shot and custom bubbling', () => {
  const { EventTarget, Event, CustomEvent, document } = setup();
  const a = new EventTarget(), b = new EventTarget(), events = [];
  const before = document.interactive;
  const scope = new AbortController();
  const listener = { handleEvent(e) {
    assert.equal(this, listener);
    assert.equal(e.eventPhase, 2);
    assert.equal(e.composedPath()[0], a);
    events.push(e.detail.x);
  } };
  a.addEventListener('notify', listener, { signal: scope.signal });
  a.addEventListener('notify', listener);
  a.addEventListener('notify', e => e.preventDefault(), { once: true });
  const notify = new CustomEvent('notify', { detail: {x: 5}, cancelable: true });
  assert.equal(a.dispatchEvent(notify), false);
  assert.equal(notify.composedPath().length, 0);
  assert.equal(notify.eventPhase, 0);
  assert.equal(b.dispatchEvent(new Event('notify')), true);
  scope.abort();
  assert.equal(a.dispatchEvent(new Event('notify')), true);
  assert.deepEqual(events, [5]);
  assert.equal(document.interactive, before);
  const child = document.createElement('div');
  document.body.appendChild(child);
  assert.ok(child instanceof EventTarget && document instanceof EventTarget);
  document.addEventListener('custom', e => events.push(e.detail.x));
  child.addEventListener('custom', e => events.push(e.target === child));
  child.dispatchEvent(new CustomEvent('custom', { detail: {x: 6}, bubbles: true }));
  assert.deepEqual(events, [5, true, 6]);
});

function geometryFixture() {
  const tree = setup();
  const { document } = tree;
  const layer = runInNewContext(embedded('panel_layout.inc'),
    { document, window: {innerWidth:800, innerHeight:600} }, { timeout:1000 })(() => undefined);
  const root = document.createElement('div'), item = document.createElement('div');
  root.style.cssText = 'width:100px;height:60px;overflow:hidden';
  item.style.cssText = 'width:80px;height:30px;background-color:#ffffff';
  root.appendChild(item);
  document.body.appendChild(root);
  const paint = () => layer.paint(320,false,'',0,false);
  paint();
  return { ...tree, root, item, paint };
}
const geometryTurn = () => new Promise(resolve => setImmediate(resolve));

test('size observers use actual measured content, border and device boxes and sleep on unchanged frames', async () => {
  const { root, item, paint, ResizeObserver, ResizeObserverEntry, errors } = geometryFixture();
  const content=[], border=[];
  const size = new ResizeObserver(function (batch, observer) {
    assert.equal(observer, this);
    assert.equal(observer, size);
    content.push(...batch);
  });
  const outer = new ResizeObserver(batch => border.push(...batch));
  item.style.padding = '4px 6px';
  item.style.border = '2px solid #ffffff';
  size.observe(item);
  size.observe(item);
  outer.observe(item,{box:'border-box'});
  paint();
  assert.equal(content.length,0);
  await geometryTurn();
  assert.deepEqual(errors, []);
  assert.equal(content.length,1);
  assert.equal(border.length,1);
  const [entry] = content;
  assert.ok(entry instanceof ResizeObserverEntry);
  assert.equal(entry.target,item);
  assert.equal(entry.borderBoxSize[0].inlineSize,80);
  assert.equal(entry.contentBoxSize[0].inlineSize,64);
  assert.equal(entry.devicePixelContentBoxSize[0].blockSize,18);
  assert.equal(entry.contentRect.x,6);
  assert.equal(entry.contentRect.y,4);
  assert.equal(entry.contentRect.width,64);
  assert.equal(entry.contentRect.height,18);
  for (let i=0;i<20;++i) paint();
  await geometryTurn();
  assert.equal(content.length,1);
  assert.equal(border.length,1);
  item.style.padding='6px';
  paint();
  await geometryTurn();
  assert.equal(content.length,2);
  assert.equal(border.length,1);
  root.removeChild(item);
  await geometryTurn();
  assert.equal(content.at(-1).contentRect.height,0);
  assert.equal(border.at(-1).borderBoxSize[0].inlineSize,0);
  size.disconnect();
  outer.disconnect();
});

test('intersection observers track clipped panel geometry, thresholds, root margins and detachment',async () => {
  const {root,item,paint,IntersectionObserver,IntersectionObserverEntry,errors} = geometryFixture();
  const batches=[];
  const view=new IntersectionObserver(function(entries, observer) {
    assert.equal(this,observer);
    batches.push(...entries);
  },{root,threshold:[1,0.5,0.25]});
  assert.deepEqual(Array.from(view.thresholds),[0.25,0.5,1]);
  assert.equal(view.root,root);
  assert.equal(view.rootMargin,'0px 0px 0px 0px');
  view.observe(item);
  view.observe(item);
  await geometryTurn();
  assert.deepEqual(errors,[]);
  assert.equal(batches.length,1);
  assert.ok(batches[0] instanceof IntersectionObserverEntry);
  assert.equal(batches[0].intersectionRatio,1);
  assert.equal(batches[0].rootBounds.width,100);
  assert.equal(batches[0].boundingClientRect.height,30);
  item.style.marginLeft='60px';
  paint();
  assert.equal(batches.length,1);
  await geometryTurn();
  assert.equal(batches.at(-1).intersectionRatio,0.5);
  assert.equal(batches.at(-1).intersectionRect.width,40);
  item.style.marginLeft='50px';
  paint();
  await geometryTurn();
  assert.equal(batches.length,2);
  const inset=new IntersectionObserver(()=>assert.fail('drained intersection record'),{root,rootMargin:'0px -10%', threshold:0.5});
  assert.equal(inset.rootMargin,'0px -10% 0px -10%');
  inset.observe(item);
  paint();
  const [record]=inset.takeRecords();
  assert.equal(record.rootBounds.width,80);
  assert.equal(record.intersectionRatio,0.5);
  inset.disconnect();
  item.style.marginLeft='100px';
  paint();
  await geometryTurn();
  assert.equal(batches.at(-1).isIntersecting,true);
  assert.equal(batches.at(-1).intersectionRatio,0);
  item.remove();
  await geometryTurn();
  assert.equal(batches.at(-1).isIntersecting,false);
  assert.equal(batches.at(-1).boundingClientRect.width,0);
  assert.deepEqual(errors,[]);
  view.disconnect();
});

test('layout observer callbacks are isolated and pending work retires with the plugin',async () => {
  const {item,root,paint,document,api,ResizeObserver,IntersectionObserver,errors}=geometryFixture();
  assert.throws(()=>new ResizeObserver(null),/callback/);
  assert.throws(()=>new IntersectionObserver(()=>{},{threshold:[-1]}),/threshold/);
  assert.throws(()=>new IntersectionObserver(()=>{},{rootMargin:'4em'}),/margins/);
  assert.throws(()=>new IntersectionObserver(()=>{},{root:{nodeType:1}}),/plugin-owned/);
  const seen=[];
  const observe=new IntersectionObserver(rows=>seen.push(rows[0].isIntersecting));
  const crash=new ResizeObserver(()=>{throw Error('isolated');});
  assert.throws(()=>crash.observe(root,{box:'invalid'}),/box/);
  assert.throws(()=>observe.observe(document.createTextNode('text')),/plugin-owned/);
  assert.throws(()=>observe.observe(geometryFixture().item),/plugin-owned/);
  crash.observe(item);
  observe.observe(item);
  paint();
  await geometryTurn();
  assert.equal(errors.length,1);
  assert.deepEqual(seen,[true]);
  api.updateWindow(false,false);
  await geometryTurn();
  assert.deepEqual(seen,[true,false]);
  api.updateWindow(true,true);
  await geometryTurn();
  assert.deepEqual(seen,[true,false,true]);
  item.style.marginLeft='130px';
  paint();
  observe.unobserve(item);
  await geometryTurn();
  assert.equal(seen.length,3);
  observe.observe(item);
  paint();
  api.dispose();
  await geometryTurn();
  assert.equal(seen.length,3);
  assert.equal(errors.length,1);
});

test('worker-owned elements expose shared constructors and reversible prototype patches', () => {
  const {document,Element,Node,HTMLElement,HTMLImageElement,HTMLButtonElement,HTMLDivElement,
    HTMLTextAreaElement,HTMLInputElement,Text,DocumentFragment,EventTarget}=setup();
  const div=document.createElement('div'), button=document.createElement('button');
  const area=document.createElement('textarea'), input=document.createElement('input');
  const text=new Text('hello'), fragment=new DocumentFragment();
  assert.equal(text.data,'hello');
  assert.equal(text.nodeType,Node.TEXT_NODE);
  assert.ok(text instanceof Text && text instanceof Node && !(text instanceof Element));
  assert.ok(fragment instanceof DocumentFragment && fragment instanceof Node && !(fragment instanceof Element));
  assert.ok(document instanceof Node && document.nodeType===Node.DOCUMENT_NODE);
  assert.ok(div instanceof Node && div instanceof EventTarget && div instanceof Element);
  assert.ok(div instanceof HTMLElement && div instanceof HTMLDivElement && !(div instanceof HTMLImageElement));
  assert.ok(button instanceof HTMLButtonElement && !(button instanceof HTMLDivElement));
  assert.ok(area instanceof HTMLTextAreaElement && !(area instanceof HTMLInputElement));
  assert.ok(input instanceof HTMLInputElement && !(input instanceof HTMLTextAreaElement));
  assert.equal(input.constructor,HTMLInputElement);
  assert.equal(document.body.ELEMENT_NODE,1);
  assert.equal(Node.prototype.appendChild.call(fragment,text),text);
  div.appendChild(fragment);
  assert.equal(div.textContent,'hello');
  const b=setup();
  assert.equal(b.document.body instanceof Node,false);
  assert.throws(()=>new Element(),/createElement/);
  const original=Element.prototype.setAttribute;
  let patches=0;
  Element.prototype.setAttribute=function(name,value) {
    ++patches;
    original.call(this,name,value);
  };
  button.setAttribute('title','inside');
  b.document.body.setAttribute('title','different realm');
  assert.equal(patches,1);
  assert.equal(button.title,'inside');
  Element.prototype.setAttribute=original;
  input.setAttribute('title','after');
  assert.equal(patches,1);
});

test('image elements share local decode, attribute reflection, cloning and current-request events', async () => {
  const { api,document,Image,HTMLImageElement,HTMLElement,MutationObserver,errors }=setup();
  const decoded=[];
  api.installImageDecoder(url=>()=>{
    decoded.push(url);
    return [16,12];
  });
  const image=new Image(40,24), other=document.createElement('img');
  assert.ok(image instanceof Image && image instanceof HTMLImageElement && image instanceof HTMLElement);
  assert.ok(other instanceof HTMLImageElement && other instanceof Image);
  assert.equal(Object.getPrototypeOf(image),HTMLImageElement.prototype);
  assert.equal(other.complete,true);
  assert.equal(other.src,'');
  assert.equal(other.getAttribute('src'),null);
  assert.equal(image.getAttribute('width'),'40');
  assert.equal(image.height,24);
  const desc=Object.getOwnPropertyDescriptor(HTMLImageElement.prototype,'src');
  let writes=0;
  Object.defineProperty(HTMLImageElement.prototype,'src',{...desc,set(value){ ++writes; desc.set.call(this,value); }});
  const events=[],records=[];
  const watch=new MutationObserver(batch=>records.push(...batch));
  watch.observe(image,{attributes:true,attributeOldValue:true,attributeFilter:['src']});
  image.addEventListener('load',event=>events.push(event.target));
  image.onerror=()=>events.push('error');
  image.src='blob:null/old';
  const replaced=image.decode();
  image.src='blob:null/new';
  assert.equal(image.complete,false);
  assert.equal(image.currentSrc,'blob:null/new');
  image.srcset='blob:null/new 1x';
  document.body.appendChild(image);
  await assert.rejects(replaced,/changed/);
  await image.decode();
  assert.equal(writes,2);
  Object.defineProperty(HTMLImageElement.prototype,'src',desc);
  assert.deepEqual(decoded,['blob:null/new']);
  assert.equal(image.complete,true);
  assert.equal(image.naturalWidth,16);
  assert.equal(image.naturalHeight,12);
  assert.equal(image.width,40);
  assert.equal(image.height,24);
  assert.deepEqual(records.map(r=>r.oldValue),[null,'blob:null/old']);
  assert.deepEqual(events,[image]);
  assert.equal(document.querySelector('img[src="blob:null/new"]'),image);
  const clone=image.cloneNode();
  assert.equal(clone.src,image.src);
  assert.equal(clone.getAttribute('srcset'),image.srcset);
  assert.equal(clone.width,40);
  await clone.decode();
  assert.equal(clone.naturalHeight,12);
  watch.disconnect();
  image.removeAttribute('src');
  assert.equal(image.getAttribute('src'),null);
  assert.equal(image.complete,true);
  await assert.rejects(image.decode(),/Set an image source/);
  image.setAttribute('src','https://example.invalid/no-network.png');
  await assert.rejects(image.decode(),/Only local/);
  assert.equal(image.naturalWidth,0);
  assert.deepEqual(events,[image,'error']);
  assert.deepEqual(decoded,['blob:null/new','blob:null/new']);
  image.src='blob:null/late';
  const late=image.decode();
  api.dispose();
  await assert.rejects(late,/changed/);
  assert.deepEqual(events,[image,'error']);
  assert.deepEqual(errors,[]);
});

test('dataset is live through attributes, React updates, mutation records, selector matches and cloning', () => {
  const { document, MutationObserver } = setup();
  const node = document.createElement('button');
  const view = node.dataset;
  const watch = new MutationObserver(() => {});
  watch.observe(node, { attributes:true, attributeOldValue:true });
  assert.equal(node.dataset, view);
  node.setAttribute('data-emoji-id', 42);
  assert.equal(view.emojiId, '42');
  assert.ok(node.matches('[data-emoji-id="42"]'));
  view.emojiId = 43;
  assert.equal(node.getAttribute('DATA-EMOJI-ID'), '43');
  assert.equal(node.matches('[data-emoji-id="42"]'), false);
  assert.ok(node.matches('[data-emoji-id="43"]'));
  delete view.emojiId;
  assert.equal(node.hasAttribute('data-emoji-id'), false);
  assert.deepEqual(Array.from(watch.takeRecords(), r => [r.attributeName,r.oldValue]), [
    ['data-emoji-id',null], ['data-emoji-id','42'], ['data-emoji-id','43']
  ]);
  node.setAttribute('DATA-STATE', 'first');
  view.someBigID = null;
  view.__proto__ = 'plain';
  assert.equal(node.getAttribute('data-some-big-i-d'), 'null');
  assert.equal(node.getAttribute('data-__proto__'), 'plain');
  assert.equal(Object.getPrototypeOf(view), null);
  assert.throws(() => { view['a-b'] = 'no'; }, /Invalid dataset/);
  assert.throws(() => { view['with spaces'] = 'no'; }, /Invalid data/);
  assert.deepEqual(Object.keys(view).sort(), ['__proto__','someBigID','state']);
  const clone = node.cloneNode(true);
  node.removeAttribute('data-state');
  assert.equal('state' in view, false);
  assert.notEqual(clone.dataset, view);
  assert.equal(clone.dataset.state, 'first');
  assert.equal(clone.dataset.__proto__, 'plain');
  node.props = { 'data-tool-tip':false };
  assert.equal(view.toolTip, 'false');
  view.toolTip = 'now';
  assert.equal(node.getAttribute('data-tool-tip'), 'now');
  node.props = { 'data-icon': 92 };
  assert.equal(view.toolTip, undefined);
  assert.equal(view.icon, '92');
  delete view.icon;
  assert.equal(node.hasAttribute('data-icon'), false);
  const root = document.createElement('div');
  root.innerHTML = '<span data-key="7"></span>';
  const item = root.firstChild;
  item.removeAttribute('data-key');
  assert.equal(item.dataset.key, undefined);
  assert.equal(item.getAttribute('data-key'), null);
  watch.disconnect();
});

test('panel selector index preserves cascade, live attributes, hover and native class aliases', () => {
  const root = { tagName: 'DIV', nodeType: 1 };
  const engine = runInNewContext(embedded('selectors.inc') +
    '\ncreateSelectorEngine(() => root, () => null, () => false, true)', { root });
  const rules = [
    ...Array.from({ length: 400 }, (_, i) => '[class*="unused-' + i + '"]'),
    '[class*="ace"]', '[class*="ace"]:hover', '[class*="ACE" i]', '[class^="face"]',
    '[class$="a"]', '[class="face face"]', '[class|="face"]', '[class~="face"]',
    '[class*="input_"]', '[class^="input__"]', '[class^="a_"]', '[class*="ab_"]',
    '[class*="voiceStatus_"]', '[class*="panels_"]', '[class*="foo" s]',
    '[class*=""]', '[class]', '.face', '.input_123456', '.bp-input', '*',
    ':not([class*="ace"])', ':is(.other,[class*="foo"])', ':where([class*="ace"],.other)',
    'input[class*="face"]', '[class^="bp-"][class*="entry"]', '[class*="xyz"]:hover'
  ].map(selector => {
    const rule = engine.compile(selector);
    assert.ok(rule, selector);
    return rule;
  });
  const node = { nodeType: 1, parentNode: root, tagName: 'INPUT', className: 'face face', props: {} };
  const indexed = engine.index(rules);
  const match = (entries, fn) => Array.from(entries).filter(rule => fn(rule, node));
  const check = () => {
    const candidates = Array.from(indexed(node));
    assert.equal(candidates.length, new Set(candidates).size);
    assert.deepEqual(match(candidates, (r, n) => r.test(n)), match(rules, (r, n) => r.test(n)));
    const hover = rules.flatMap(rule => Array.from(rule.hovers));
    assert.deepEqual(match(engine.index(hover)(node), (r, n) => r(n)), match(hover, (r, n) => r(n)));
  };
  assert.ok(indexed(node).length < 40);
  for (const value of ['face face', 'foobarbaz', 'FACE', 'bp-field-entry', 'bd-setting-control',
                       'xyz abc', 'other', 'bp-a bp-ab', 'a'.repeat(1100) + 'face', '']) {
    node.className = value;
    check();
  }
  node.props.className = 'face';
  check();
  node.props.className = 'xyz';
  check();
  node.slot = 'voiceStatus';
  check();
  node.className = 'bp-field-entry';
  node.tagName = 'DIV';
  check();
});
