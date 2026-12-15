// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';

const source = async file => readFile(new URL('../native/plugins/compat/vencord/' + file, import.meta.url), 'utf8');
const code = (await source('utils-types.js')).replace('export const OptionType', 'const T').split('export default')[0]
    + (await source('api-Settings.js')).replace(/^import .*$/gm, '').replace(/^export (?=function |const )/gm, '')
    + '\n({ definePluginSettings, sourceSettings, useSettings, Settings, updateCatalog, T })';

function worker(saved = new Map()) {
    let writes = 0, full = false;
    const localStorage = {
        getItem: key => saved.get(key) ?? null,
        setItem(key, value) {
            if (full) throw RangeError('quota');
            saved.set(key, value);
            writes++;
        },
        removeItem(key) { saved.delete(key); }
    };
    const subscriptions = [];
    function useSyncExternalStore(subscribe, get) {
        const record = { current: get(), renders: 0 };
        record.unsubscribe = subscribe(() => {
            if (record.current !== get()) { record.current = get(); record.renders++; }
        });
        subscriptions.push(record);
    }
    const watches = [];
    const BetterPhoenixUI = { watchControls(enabled) { watches.push(enabled); } };
    const { definePluginSettings, sourceSettings, useSettings, Settings, updateCatalog, T } = runInNewContext(code,
        { localStorage, useSyncExternalStore, Object, Array, BetterPhoenixUI });
    const def = {
        list: { type: T.CUSTOM, default: [{ id: 'a' }, { id: 'b' }] },
        labels: { type: T.CUSTOM, default: {} }
    };
    return { open: () => definePluginSettings(def), def, subscriptions, useSettings, Settings, sourceSettings, updateCatalog, watches, T,
        writes: () => writes, saved: () => JSON.parse(localStorage.getItem("vencord.settings.v1")), quota: value => { full = value; } };
}

test('module settings migrations respect owner, existing values, storage failures and reload', () => {
    const key = 'vencord.settings.v1';
    const disk = new Map([[key, JSON.stringify({ old: false, keep: 2, already: 9, former: 7 })]]);
    const w = worker(disk);
    const def = { current: { type: w.T.BOOLEAN, default: true } };
    const entry = w.sourceSettings('');
    entry.migratePluginSetting('Main', 'old', 'current');
    entry.migratePluginSetting('Main', 'former', 'already');
    entry.migratePluginSetting('Other', 'keep', 'other');
    const settings = entry.definePluginSettings(def);
    assert.equal(w.writes(), 0);
    entry.bind({ name:'Main', settings });
    assert.equal(settings.store.current, false);
    assert.equal('old' in settings.store, false);
    assert.deepEqual(w.saved(), {current:false, keep:2, already:9, former:7});
    assert.equal(w.writes(), 1);
    const library = w.sourceSettings('helpers').definePluginSettings(def);
    assert.equal(library.store.current, true);
    library.store.current = false;
    assert.equal(worker(disk).sourceSettings('helpers').definePluginSettings(def).store.current, false);
    assert.equal(worker(disk).sourceSettings('other').definePluginSettings(def).store.current, true);
    w.quota(true);
    assert.throws(()=>entry.migratePluginSetting('Main','keep','renamed'), /quota/);
    assert.equal(settings.store.keep, 2);
    assert.equal(w.saved().keep, 2);
});

test('pre-bind migrations see only their own plain settings and notify subscribers on commit', () => {
  const disk = new Map([['vencord.settings.v1', JSON.stringify({ previous: 'saved', score: 9 })]]);
  const w = worker(disk);
  const main = w.sourceSettings('', 'Primary'), sibling = w.sourceSettings('related', 'Elsewhere');
  const def = { title:{ type:w.T.STRING, default:'fresh' } };
  const a = main.definePluginSettings(def), b = sibling.definePluginSettings(def);
  assert.equal(main.PlainSettings.plugins.Primary, a.plain);
  assert.equal(main.SettingsStore.plain, main.PlainSettings);
  assert.equal(main.Settings.plugins.Primary, a.store);
  assert.equal(sibling.Settings.plugins.Primary, undefined);
  assert.equal(main.PlainSettings.plugins.Elsewhere, undefined);
  assert.equal(sibling.Settings.plugins.Elsewhere, b.store);
  main.migratePluginSettings('Previous', 'Before');
  main.migratePluginSettings('Primary', 'Previous');
  main.migratePluginSetting('Before', 'previous', 'title');
  main.bind({name:'Primary',settings:a});
  assert.equal(a.store.title, 'saved');
  assert.equal(b.store.title, 'fresh');
  assert.equal(main.useSettings(['plugins.Primary.title']).plugins.Primary, a.store);
  main.PlainSettings.plugins.Primary.title = 'new';
  assert.equal(w.subscriptions[0].renders, 0);
  assert.equal(w.saved().title, 'saved');
  main.SettingsStore.markAsChanged();
  assert.equal(w.subscriptions[0].renders, 1);
  assert.deepEqual(w.saved(), {title:'new',score:9});
  assert.equal(worker(disk).sourceSettings('', 'Primary').definePluginSettings(def).store.title, 'new');
  assert.equal(disk.has('vencord.import.related.v1'), false);
});

test('notification preferences persist without changing a plugin option of the same name', () => {
    const disk = new Map();
    const w = worker(disk);
    const plugin = w.open();
    plugin.store.timeout = 25;
    const { notifications } = w.useSettings(['notifications.position', 'notifications.timeout']);
    assert.equal(notifications.position, 'bottom-right');
    assert.equal(notifications.timeout, 5000);
    assert.equal(notifications.logLimit, 50);
    notifications.timeout = 0;
    notifications.position = 'top-right';
    assert.equal(w.subscriptions[0].renders, 2);
    assert.equal(plugin.store.timeout, 25);
    const next = worker(disk);
    assert.equal(next.open().store.timeout, 25);
    assert.equal(next.Settings.notifications.timeout, 0);
    assert.equal(next.Settings.notifications.position, 'top-right');
    assert.equal(worker().Settings.notifications.position, 'bottom-right');
});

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

test('a mounted settings consumer refreshes only on catalog events and stops observing on close', () => {
    const w = worker();
    const source = w.sourceSettings('', 'Menu');
    assert.equal(source.useSettings(), source.Settings);
    assert.equal(source.useSettings(['enabledThemes', 'useQuickCss']), source.Settings);
    assert.deepEqual(w.watches, [true]);
    w.updateCatalog();
    const [a, b] = w.subscriptions;
    assert.deepEqual([a.renders, b.renders], [1, 1]);
    a.unsubscribe();
    a.unsubscribe();
    w.updateCatalog();
    assert.deepEqual([a.renders, b.renders], [1, 2]);
    b.unsubscribe();
    w.updateCatalog();
    assert.deepEqual([a.renders, b.renders], [1, 2]);
    assert.deepEqual(w.watches, [true, false]);
});
