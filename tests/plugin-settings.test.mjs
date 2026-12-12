// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';

const source = async file => readFile(new URL('../native/plugins/compat/vencord/' + file, import.meta.url), 'utf8');
const code = (await source('utils-types.js')).replace('export const OptionType', 'const T').split('export default')[0]
    + (await source('api-Settings.js')).replace(/^import .*$/gm, '').replaceAll('export function', 'function')
    + '\n({ definePluginSettings, T })';

function worker() {
    let saved = null, writes = 0, full = false;
    const localStorage = {
        getItem: () => saved,
        setItem(_, value) {
            if (full) throw RangeError('quota');
            saved = value;
            writes++;
        },
        removeItem() { saved = null; }
    };
    const subscriptions = [];
    function useSyncExternalStore(subscribe, get) {
        const record = { current: get(), renders: 0 };
        record.unsubscribe = subscribe(() => {
            if (record.current !== get()) { record.current = get(); record.renders++; }
        });
        subscriptions.push(record);
    }
    const { definePluginSettings, T } = runInNewContext(code, { localStorage, useSyncExternalStore, Object, Array });
    const def = {
        list: { type: T.CUSTOM, default: [{ id: 'a' }, { id: 'b' }] },
        labels: { type: T.CUSTOM, default: {} }
    };
    return { open: () => definePluginSettings(def), def, subscriptions,
        writes: () => writes, saved: () => JSON.parse(saved), quota: value => { full = value; } };
}

test('nested settings notify the owner once per array edit and restore after reordering', () => {
    const w = worker(), s = w.open(), changes = [];
    w.def.list.onChange = list => changes.push(list.map(item => item.id).join(','));
    s.use(['list']);
    s.use(['labels']);
    s.use();
    const { list } = s.store;
    assert.equal(list, s.store.list);
    assert.notEqual(list, s.plain.list);
    const second = list[1];
    list.splice(0, 1);
    assert.equal(list[0], second);
    second.id = 'c';
    list.push({ id: 'd' }, { id: 'e' });
    list.reverse();
    list[0] = list[0];
    assert.equal(w.writes(), 4);
    assert.deepEqual(changes, ['b', 'c', 'c,d,e', 'e,d,c']);
    assert.deepEqual(w.subscriptions.map(s => s.renders), [4, 0, 4]);
    assert.equal(w.open().store.list[2].id, 'c');
    assert.equal(w.def.list.default[1].id, 'b');
    assert.equal(s.plain.list[2].id, 'c');
    w.subscriptions.forEach(s => s.unsubscribe());
    list.length = 1;
    assert.equal(w.saved().list.length, 1);
    assert.deepEqual(w.subscriptions.map(s => s.renders), [4, 0, 4]);
});

test('private settings, map keys, deletion and plain reads are isolated', () => {
    const w = worker(), s = w.open();
    s.store.privateData = { flags: { visible: true } };
    delete s.store.privateData.flags.visible;
    s.store.labels.__proto__ = { title: 'own key' };
    assert.equal(w.saved().labels.__proto__.title, 'own key');
    assert.equal(Object.getPrototypeOf(s.plain.labels), Object.prototype);
    delete s.store.labels.__proto__;
    delete s.store.labels.absent;
    s.plain.labels.x = 1;
    assert.equal(w.writes(), 4);
    assert.deepEqual(w.saved(), { list: [{ id: 'a' }, { id: 'b' }], labels: {}, privateData: { flags: {} } });
    delete s.store.privateData;
    assert.equal(w.open().store.privateData, undefined);
});

test('failed nested edits roll back arrays, object keys and notifications', () => {
    const w = worker(), s = w.open();
    s.use();
    const { labels, list } = s.store;
    labels.key = 1;
    const before = w.saved();
    w.quota(true);
    for (const mutate of [
        () => list.splice(0, 1), () => list.push({ id: 'c' }), () => { list.length = 0; },
        () => { list[5] = 3; }, () => { delete labels.key; }, () => { list[0].id = 'x'; }
    ]) {
        assert.throws(mutate, /quota/);
        assert.deepEqual(JSON.parse(JSON.stringify(s.plain)), before);
    }
    w.quota(false);
    assert.throws(() => { labels.self = labels; }, /circular|cyclic/i);
    assert.equal(Object.hasOwn(labels, 'self'), false);
    w.def.list.onChange = () => { throw Error('declined'); };
    assert.throws(() => list.pop(), /declined/);
    assert.equal(list.length, 2);
    assert.deepEqual(w.saved(), before);
    assert.equal(w.subscriptions[0].renders, 1);
});
