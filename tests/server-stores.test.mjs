// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';

const source = async name => readFile(new URL('../native/plugins/compat/' + name, import.meta.url), 'utf8');
const files = await Promise.all(['stores.inc', 'server_stores.inc', 'flux.inc', 'webpack.inc'].map(source));
const extract = files => files
  .flatMap(text => [...text.matchAll(/R"(\w+)\(([\s\S]*?)\)\1"/g)].map(m => m[2])).join('\n');

const code = extract([files[0], ...files.slice(2)]);

function worker(host) {
  const document = {};
  let loads = 0;
  const errors = [];
  const window = { matchMedia: () => ({ native: true }) };
  const { webpack, clear, appearance } = runInNewContext(code + '\n({ webpack, clear: flux.clear, appearance: stores.appearance })', {
    window,
    loadServerList() { ++loads; return runInNewContext(extract([files[1]]), {}, { timeout: 1000 }); },
    VencordHost: host, document, console: { error: (...args) => errors.push(args) }
  }, { timeout: 1000 });
  const dispatcher = webpack.getByKeys('dispatch', 'subscribe');
  return { webpack, clear, appearance, window, document, errors, get loads() { return loads; }, emit: event => dispatcher.dispatch(event), ...webpack.Stores };
}

function connection() {
  return {
    type: 'CONNECTION_OPEN',
    guilds: [{ id: '1', name: 'One', joinedThreads: [], channels: [
      { id: '11', type: 0, last_message_id: '9007199254740993' }
    ] }],
    readStates: [{ id: '11', last_message_id: '9007199254740992' }],
    guildJoinRequests: [], relationships: [{ id: '4', type: 1 }],
    presences: [{ user: { id: '4' }, status: 'idle' }]
  };
}

test('BetterDiscord store lookup, immutable snapshots, replacement and worker isolation', () => {
  const a = worker(), b = worker();
  const store = a.webpack.getStore('GuildStore');
  assert.equal(a.webpack.getByKeys('getGuilds', 'getGuildCount'), store);
  assert.throws(() => store.getGuildCount(), /No Phoenix server list connection/);
  const events = [];
  store.addChangeListener(() => events.push(store.isReady() ? a.PresenceStore.getStatus('4') : null));
  assert.equal(a.loads, 0);
  const first = connection();
  a.emit(first);
  first.guilds[0].name = 'mutated';
  assert.equal(store.getGuild('1').name, 'One');
  assert.throws(() => { store.getGuilds()['1'].name = 'changed'; }, TypeError);
  assert.equal(b.GuildStore.isReady(), false);
  a.emit({ ...connection(), guilds: [], presences: [] });
  assert.equal(store.getGuildCount(), 0);
  a.emit({ type: 'LOGOUT' });
  assert.equal(a.loads, 1);
  assert.equal(b.loads, 0);
  assert.deepEqual(events, ['idle', 'offline', null]);
  a.clear();
  a.emit(connection());
  assert.equal(events.length, 3);
  assert.deepEqual(a.errors, []);
});

test('personal tokens are frozen, reset independently and stay in the originating worker', () => {
  const a = worker(), b = worker();
  const palette = Symbol.for('betterphoenix.palette');
  const overrides = Symbol.for('betterphoenix.paletteOverrides');
  const tokens = { '--brand-500': '#112233', '--text-muted': '#7b6834' };
  const custom = { '--brand-500': '#112233' };
  a.appearance('dark', { accent: 0x112233 }, null, tokens, custom);
  assert.equal(a.document[palette], tokens);
  assert.equal(a.document[overrides], custom);
  assert.ok(Object.isFrozen(tokens) && Object.isFrozen(custom));
  assert.throws(() => { custom['--brand-500'] = '#ffeeee'; }, TypeError);
  assert.equal(b.document[overrides], undefined);
  a.appearance('dark', { accent: 0x112233 }, null, tokens);
  assert.equal(a.document[palette], tokens);
  assert.equal(a.document[overrides], undefined);
  a.appearance('dark', null, null);
  assert.equal(a.document[palette], undefined);
});

test('worker-local theme subscriptions, immutable snapshots, atomic gradients and color scheme changes', () => {
  const a = worker(), b = worker();
  const theme = a.webpack.getStore('ThemeStore');
  const wallpaper = a.webpack.getStore('ClientThemesBackgroundStore');
  const events = [];
  const light = a.window.matchMedia(' (PREFERS-color-SCHEME: Light) ');
  const dark = a.window.matchMedia('(prefers-color-scheme:dark)');
  assert.equal(light.matches, false);
  assert.equal(dark.matches, true);
  assert.equal(a.window.matchMedia('(prefers-reduced-motion: reduce)').native, true);
  const watch = e => events.push([e.type, e.target === light, e.matches]);
  light.addListener(watch);
  light.addListener(watch);
  dark.addEventListener('change', { handleEvent: e => events.push(['once', e.matches]) }, { once: true });
  dark.onchange = () => { throw Error('isolated'); };
  const profile = () => events.push([theme.theme, wallpaper.getLinearGradient()]);
  theme.addChangeListener(profile);
  wallpaper.addChangeListener(() => events.push(['gradient', theme.getState().colors.accent]));
  const gradient = 'linear-gradient(90deg, red, blue)';
  a.appearance('light', { accent: 0x112233 }, gradient);
  const snapshot = theme.getState();
  assert.ok(Object.isFrozen(snapshot) && Object.isFrozen(snapshot.colors));
  assert.throws(() => { snapshot.colors.accent = 0; }, TypeError);
  assert.deepEqual(events, [['light', gradient], ['gradient', 0x112233], ['change', true, true], ['once', false]]);
  assert.equal(a.errors.length, 1);
  assert.equal(wallpaper.gradientPreset, undefined);
  assert.equal(b.ThemeStore.theme, 'dark');
  assert.equal(b.ClientThemesBackgroundStore.getLinearGradient(), null);
  a.appearance('light', { accent: 0x112233 }, gradient);
  assert.equal(theme.getState(), snapshot);
  assert.equal(events.length, 4);
  a.emit({ type: 'THEME_UPDATE', theme: 'dark' });
  assert.equal(theme.theme, 'light');
  dark.onchange = null;
  a.appearance('midnight', { accent: 0 }, gradient);
  a.appearance('midnight', { accent: 0 }, null);
  assert.equal(snapshot.colors.accent, 0x112233);
  assert.deepEqual(events.slice(4), [['midnight', gradient], ['change', true, false], ['gradient', 0]]);
  light.removeListener(watch);
  theme.removeChangeListener(profile);
  a.appearance('light', { accent: 0 }, null);
  light.onchange = watch;
  theme.addChangeListener(profile);
  a.clear();
  a.appearance('darker', { accent: 0 }, gradient);
  assert.equal(events.length, 7);
  assert.equal(a.errors.length, 1);
  assert.equal(a.loads, 0);
});

test('malformed batches cannot partially update stores or acknowledge stale message IDs', () => {
  const a = worker();
  a.emit(connection());
  let changes = 0;
  a.ReadStateStore.addChangeListener(() => ++changes);
  const ack = { channelId: '11', readStateType: 0, messageId: '9007199254740993' };
  for (const channels of [[{ ...ack, messageId: '9007199254740992' }], [{ ...ack, readStateType: 1 }],
    [{ ...ack, channelId: '15' }], [ack, { ...ack, channelId: 'invalid' }]]) {
    a.emit({ type: 'BULK_ACK', channels });
    assert.equal(a.ReadStateStore.hasUnread('11'), true);
    assert.equal(changes, 0);
  }
  a.emit({ type: 'BULK_ACK', channels: [ack] });
  a.emit({ type: 'BULK_ACK', channels: [ack] });
  assert.equal(changes, 1);
  assert.equal(a.ReadStateStore.hasUnread('11'), false);
  a.emit({ type: 'PRESENCE_UPDATES', updates: [{ userId: '4', status: 'dnd' }, { userId: 'bad' }] });
  assert.equal(a.PresenceStore.getStatus('4'), 'idle');
  a.emit({ type: 'PRESENCE_UPDATES', updates: new Array(4097) });
  assert.equal(a.errors.length, 3);
  a.emit({ type: 'CONNECTION_CLOSED' });
  assert.throws(() => a.RelationshipStore.getFriendIDs(), /No Phoenix/);
});

test('invalid initial collections cannot activate the server list', () => {
  const a = worker();
  for (const bad of [{ guilds: new Array(513) }, { relationships: undefined },
    { guilds: [{ id: '__proto__' }] }, { guilds: [...connection().guilds, ...connection().guilds] }]) {
    a.emit({ ...connection(), ...bad });
    assert.equal(a.GuildStore.isReady(), false);
  }
  assert.equal(a.errors.length, 4);
  a.emit(connection());
  const transitions = [];
  a.GuildStore.addChangeListener(() => transitions.push(a.GuildStore.isReady()));
  a.emit({ type: 'CONNECTION_OPEN', guilds: null });
  assert.deepEqual(transitions, [false]);
  assert.throws(() => a.PresenceStore.getStatus('4'), /No Phoenix/);
});

const settingsSource = (await source('vencord/webpack.js') + '\n' +
    await source('vencord/user-settings.js')).replace(/^import .*$/gm, '').replace(/^export /gm, '');

function providerWorker() {
  const host = { modules: new Map() };
  const store = worker(host);
  const realm = { BdApi: { Webpack: store.webpack }, store: store.UserSettingsProtoStore };
  const bridge = runInNewContext(settingsSource + '\n({connectUserSettings,findModuleId,wreq})', realm, {timeout:1000});
  const signature = '"display","contrast"';
  const lookup = () => bridge.findModuleId(signature);
  const get = () => bridge.wreq(lookup())[signature];
  Object.assign(host, {
    userSettings: { get UserSettings() { return bridge.wreq(lookup()); } },
    dispatch(event) { store.emit(event); }
  });
  realm.VencordHost = host;
  let listener, changes = 0;
  store.UserSettingsProtoStore.addChangeListener(() => changes++);
  const connect = settings => bridge.connectUserSettings(host, { settings, subscribe(fn) {
    listener = fn;
    return () => { listener = null; };
  }});
  return { connect, get, lookup, update: () => listener?.(), changes: () => changes,
    ready: () => store.UserSettingsProtoStore.isReady(), bridge, host };
}

test('native setting references are scoped to a connection and expose only supplied names', async () => {
  const a = providerWorker(), b = providerWorker();
  const value = {group:'display',name:'contrast',read:()=>false};
  assert.throws(()=>a.bridge.connectUserSettings(a.host), /No Phoenix user settings/);
  assert.throws(()=>a.connect([value,value]), /Duplicate/);
  assert.throws(()=>a.connect([{...value,group:'other'}]), /Unknown worker module/);
  assert.equal(a.ready(),false);
  const close = a.connect([value]);
  assert.equal(a.ready(),true);
  assert.equal(a.host.modules.get("user-settings")['"display","contrast"'],a.get());
  assert.equal(b.host.modules.size,0);
  assert.equal(b.lookup(),undefined);
  assert.equal(a.bridge.findModuleId('contrast'),undefined);
  assert.equal(a.bridge.findModuleId('"display","contrast"','extra'),undefined);
  assert.throws(()=>a.bridge.wreq('../file'), /Unknown/);
  const setting = a.get();
  assert.equal(setting.getSetting(),false);
  await assert.rejects(setting.updateSetting(true), /read-only/);
  a.update();
  assert.equal(a.changes(),1);
  assert.equal(b.changes(),0);
  close();
  close();
  a.update();
  assert.equal(a.changes(),1);
  assert.equal(a.ready(),false);
  assert.equal(a.lookup(),undefined);
  assert.equal(a.host.modules.size,0);
  assert.throws(()=>setting.getSetting(), /closed/);
});

test('callback edits use confirmed values, recover from rejection and retire queued writes', async () => {
  const worker = providerWorker();
  let value = 3, release;
  const writes = [];
  const close = worker.connect([{group:'display',name:'contrast',read:()=>value,
    async write(next) {
      writes.push(next);
      if (next === 9) throw Error('denied');
      await new Promise(resolve => { release = resolve; });
      value = next;
      worker.update();
    }
  }]);
  const setting = worker.get();
  const first = setting.updateSetting(n=>n+1);
  const second = setting.updateSetting(n=>n+2);
  assert.equal(setting.getSetting(),3);
  assert.deepEqual(writes,[4]);
  release();
  await first;
  await Promise.resolve();
  assert.deepEqual(writes,[4,6]);
  release();
  await second;
  await assert.rejects(setting.updateSetting(9), /denied/);
  await assert.rejects(setting.updateSetting(null), /Invalid/);
  assert.equal(setting.getSetting(),6);
  const third = setting.updateSetting(2);
  const fourth = setting.updateSetting(1);
  await Promise.resolve();
  close();
  release();
  await assert.rejects(third, /closed/);
  await assert.rejects(fourth, /closed/);
  assert.deepEqual(writes,[4,6,9,2]);
  assert.equal(worker.changes(),2);
});
