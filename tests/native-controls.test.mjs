// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';
import assert from 'node:assert/strict';
import { declaredMounts } from '../native/plugins/compat/vencord/component-declarations.js';
import { peerSettings, publishControls, resolveControl } from '../native/plugins/compat/vencord/shared-controls.js';
import { OptionType as T } from '../native/plugins/compat/vencord/utils-types.js';

const header = '?"BACK_FORWARD_NAVIGATION":';
const independent = { match: /\({showBackForwardButtons:(\i)/, replace: '({showBackForwardButtons:($1=true)' };
const trailing = { match: /(trailing:.{0,50}?)\i\.Fragment,(?=\{children:\[)/, replace: '$1$self.Actions,' };
const Actions = () => null;
function extensions(replacement) {
    return { patches: [{ find: header, replacement }], Actions };
}

test('one source module can supply independent navigation and trailing controls', () => {
    assert.equal(declaredMounts(extensions(independent)).size, 0);
    const views = declaredMounts(extensions([independent, trailing]));
    assert.deepEqual([...views.keys()], ['titlebarTrailing']);
    const view = views.get('titlebarTrailing');
    assert.equal(view.component, Actions);
    assert.deepEqual(view.project({ unrelated: 1 }), { children: null });
    const disabled = extensions(trailing);
    disabled.patches[0].predicate = () => false;
    assert.equal(declaredMounts(disabled).size, 0);
    assert.equal(declaredMounts(extensions({ ...trailing, predicate: () => false })).size, 0);
});

test('unknown, computed, duplicate and inherited components cannot claim a trailing slot', () => {
    for (const replace of ['$1$self.load(),', '$1$self[prop],', '$1$self.Missing,', '$1$self.constructor,', () => {}])
        assert.throws(() => declaredMounts(extensions({ ...trailing, replace })));
    assert.throws(() => declaredMounts(extensions([trailing, trailing])));
    assert.throws(() => declaredMounts({ ...Object.create({ Actions }), patches: extensions(trailing).patches }));
    assert.throws(() => declaredMounts(extensions({ ...trailing, match: /(trailing:)\i\.Other/ })));
});

function context(t) {
    const before = Object.getOwnPropertyDescriptor(globalThis, 'BetterPhoenixUI');
    t.after(() => {
        if (before) Object.defineProperty(globalThis, 'BetterPhoenixUI', before);
        else delete globalThis.BetterPhoenixUI;
    });
    const messages = [], actions = [];
    const row = { id: 'sample', filename: 'sample.vencord.js' };
    const ui = globalThis.BetterPhoenixUI = {
        shareControls(json) {
            messages.push(json);
            ui.record = json && JSON.stringify([123, messages.length, JSON.parse(json)]);
            return true;
        },
        readControls(id) { return id === row.id ? ui.record : undefined; },
        changeControl(...args) { actions.push(args); return true; }
    };
    const settings = {
        def: {
            toggle: { type: T.BOOLEAN },
            choice: { type: T.SELECT, restartNeeded: true, options: [{ label: 'Day', value: 5 }, { label: 'Night', value: 'dark' }] },
            size: { type: T.SLIDER, markers: [-1, 0, 2] },
            secret: { type: T.STRING }, locked: { type: T.BOOLEAN, disabled: () => true },
            hidden: { type: T.BOOLEAN, hidden() { return this.store.toggle; } },
            private: { type: T.BOOLEAN, private: true }, other: { type: T.BOOLEAN, target: 'WEB' },
            component: { type: T.COMPONENT }, custom: { type: T.CUSTOM },
            restricted: { type: T.SLIDER, markers: [1, 2], stickToMarkers: true }
        },
        store: { toggle: true, choice: 'dark', size: 0, secret: 'keep-local', locked: false, hidden: false,
            private: true, other: false, component: 1, custom: 'data', restricted: 1 }
    };
    let send;
    const connect = () => publishControls(settings, fn => { send = fn; return () => { send = undefined; }; });
    return { ui, row, actions, messages, settings, connect, publish: () => send?.() };
}

test('shared controls contain only bounded visible options, update on change and retire subscriptions', t => {
    const { messages, connect, publish, settings } = context(t);
    const stop = connect();
    const fields = JSON.parse(messages[0]);
    assert.deepEqual(fields.map(f => f.key), ['toggle', 'choice', 'size', 'locked']);
    assert.equal(fields[3].field.disabled, true);
    assert.equal(fields[1].field.restartNeeded, true);
    assert.ok(!messages[0].includes('keep-local'));
    publish();
    assert.equal(messages.length, 1);
    settings.store.toggle = false;
    publish();
    assert.equal(JSON.parse(messages[1]).at(-1).key, 'hidden');
    stop();
    settings.store.toggle = true;
    publish();
    assert.equal(messages.length, 2);
});

test('peer settings send typed choices through the owner with a pinned revision and never edit a cached value', t => {
    const { actions, row, ui, connect, publish, settings } = context(t);
    connect();
    const peer = peerSettings(row);
    assert.equal(peerSettings(row), peer);
    assert.equal(peerSettings({ ...row, filename: 'sample.plugin.js' }), undefined);
    assert.equal(peer.store.choice, 'dark');
    assert.throws(() => { peer.def.choice.options[0].value = 'different'; });
    assert.throws(() => { peer.store.newField = 'no'; });
    peer.store.toggle = true;
    peer.store.locked = true;
    assert.equal(actions.length, 0);
    peer.store.toggle = false;
    peer.store.choice = 5;
    peer.store.size = -0.25;
    assert.deepEqual(actions, [['sample', 'toggle', 123, 1, 0], ['sample', 'choice', 123, 1, 0],
        ['sample', 'size', 123, 1, -0.25]]);
    assert.equal(peer.store.toggle, true);
    for (const [key, value] of [['choice', 'unknown'], ['toggle', 0], ['size', 3], ['size', NaN]])
        assert.throws(() => { peer.store[key] = value; });
    settings.store.choice = 5;
    publish();
    assert.throws(() => { peer.store.toggle = false; }, /changed/);
    assert.equal(peerSettings(row).store.choice, 5);
    ui.record = '';
    assert.equal(peerSettings(row), undefined);
    assert.throws(() => { peer.store.toggle = false; }, /changed/);
    assert.equal(actions.length, 3);
});

test('owner rechecks availability and type even if a previous menu advertised an option', t => {
    const { settings } = context(t);
    const resolve = request => resolveControl(settings, 'control:' + request);
    assert.deepEqual(resolve('toggle:0'), { key: 'toggle', input: 'false' });
    assert.deepEqual(resolve('size:-2e-1'), { key: 'size', input: '-0.2' });
    assert.deepEqual(resolve('choice:1'), { key: 'choice', input: '1' });
    for (const invalid of ['toggle:2', 'choice:3', 'choice:1.25', 'size:9', 'size:1e999', 'size:.',
        'locked:1', 'hidden:1', 'private:1', 'other:1', 'restricted:1', 'secret:1', '__proto__:0',
        'constructor:1', 'toggle:0:1', 'custom:1', 'component:1'])
        assert.equal(resolve(invalid), undefined, invalid);
    settings.def.toggle.disabled = () => true;
    assert.equal(resolve('toggle:0'), undefined);
});

test('the descriptor budget is measured in UTF-8 and invalid generations and oversized snapshots are ignored', t => {
    const { messages, ui, row, settings, connect } = context(t);
    for (let i = 0; i < 64; i++) {
        settings.def['select' + i] = { type: T.SELECT, options: [{ label: '音'.repeat(96), value: i }] };
        settings.store['select' + i] = i;
    }
    connect();
    const snapshot = JSON.parse(messages[0]);
    assert.ok(snapshot.length > 4 && snapshot.length < 32 && Buffer.byteLength(messages[0]) <= 8192);
    for (const record of ['wrong', '[0,1,[]]', '[1,-1,[]]', '[1,1.5,[]]', '[1,4294967296,[]]',
        JSON.stringify([1, 1, Array(33).fill(snapshot[0])])]) {
        ui.record = record;
        assert.equal(peerSettings(row), undefined);
    }
});

const discordSource = await readFile(new URL('../native/plugins/compat/vencord/utils-discord.js', import.meta.url), 'utf8');
function confirmHost() {
    let dialog;
    function showConfirmationModal(title, content, options) { dialog = { title, content, ...options }; }
    const source = discordSource.replace(/^import .*$/gm, '').replace(/^export /gm, '');
    const ask = runInNewContext(source + '\nconfirmAction', { showConfirmationModal });
    return { ask, current: () => dialog };
}

test('confirmation waits for the original asynchronous action and reports its failures', async () => {
    const { ask, current } = confirmHost();
    let finish, done = false, closes = 0;
    const accepted = ask({
        title: 'Confirm', subtitle: 'Save data', confirmText: 'Save', variant: 'danger',
        onConfirm: () => new Promise(resolve => { finish = resolve; }),
        onCloseCallback: () => { closes++; }
    }).then(value => { done = true; return value; });
    const dialog = current();
    assert.equal(dialog.title, 'Confirm');
    assert.equal(dialog.content, 'Save data');
    assert.equal(dialog.confirmText, 'Save');
    assert.equal(dialog.danger, true);
    dialog.onConfirm();
    dialog.onClose();
    await new Promise(resolve => setImmediate(resolve));
    assert.equal(done, false);
    assert.equal(closes, 1);
    finish();
    assert.equal(await accepted, true);
    const failed = ask({ onConfirm: async () => { throw Error('storage unavailable'); } });
    current().onConfirm();
    current().onClose();
    await assert.rejects(failed, /storage unavailable/);
});

test('dismissal cannot turn into a second decision', async () => {
    const { ask, current } = confirmHost();
    const trace = [];
    const answer = ask({
        onCancel: () => trace.push('cancel'), onConfirm: () => trace.push('accept'),
        onCloseCallback: () => trace.push('close')
    });
    current().onCancel();
    current().onConfirm();
    current().onClose();
    assert.equal(await answer, false);
    assert.deepEqual(trace, ['cancel', 'close']);
});
