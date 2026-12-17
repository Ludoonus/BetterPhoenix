// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { runInNewContext } from 'node:vm';

// Match the native worker's local includes before extracting the JS strings.
async function source(name) {
  const text = await readFile(new URL('../native/plugins/compat/' + name, import.meta.url), 'utf8');
  const parts = text.split(/^(#include "[a-z_]+\.inc")\s*$/m);
  return (await Promise.all(parts.map((part, i) => i % 2 ? source(part.split('"')[1]) : part))).join('\n');
}
const files = await Promise.all(['stores.inc', 'server_stores.inc', 'flux.inc', 'webpack.inc'].map(source));
const extract = files => files
  .flatMap(text => [...text.matchAll(/R"(\w+)\(([\s\S]*?)\)\1"/g)].map(m => m[2])).join('\n');

const code = extract([await source('media_queries.inc'), files[0], ...files.slice(2)]);

function worker(host) {
  const document = {};
  let loads = 0;
  const errors = [];
  const watched=[];
  const window = { reduced:false, matchMedia: () => ({ native:true, matches:window.reduced }) };
  const { webpack, clear, appearance, viewport, navigation } = runInNewContext(code + '\n({ webpack, clear: flux.clear, navigation: flux.navigation, appearance: stores.appearance, viewport: stores.viewport })', {
    window, watchMotion: value=>watched.push(value),
    loadServerList() { ++loads; return runInNewContext(extract([files[1]]), {}, { timeout: 1000 }); },
    VencordHost: host, document, console: { error: (...args) => errors.push(args) }
  }, { timeout: 1000 });
  const dispatcher = webpack.getByKeys('dispatch', 'subscribe');
  return { webpack, clear, appearance, viewport, navigation, watched, window, document, errors, get loads() { return loads; }, emit: event => dispatcher.dispatch(event), ...webpack.Stores };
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

test('onSwitch fires once after accepted route changes and stops with its worker', () => {
  const a = worker(), b = worker(), order = [];
  const bus = a.webpack.getByKeys('dispatch', 'subscribe');
  const plugin = {
    onSwitch() {
      assert.equal(this, plugin);
      assert.equal(arguments.length, 0);
      const id = a.SelectedChannelStore.getChannelId();
      order.push('switch ' + id);
      if (id === '22') throw Error('local switch error');
    }
  };
  a.navigation(plugin);
  const snapshot = { ...connection(), channelId: '11', privateChannels: [
    { id: '22', type: 1, recipients: [{ id: '4' }] }
  ] };
  const select = channelId => ({ type: 'CHANNEL_SELECT', channelId });
  a.emit(select('22'));
  a.emit(snapshot);
  b.emit(snapshot);
  b.emit(select('22'));
  a.emit(select('11'));
  a.emit(select('33'));
  a.emit({ type: 'VOICE_STATE_UPDATES', voiceStates: [] });
  const cancel = bus.addInterceptor(event => event.type === 'CHANNEL_SELECT');
  a.emit(select('22'));
  cancel();
  assert.deepEqual(order, []);
  bus.subscribe('CHANNEL_SELECT', event => {
    order.push('flux ' + event.channelId);
    if (event.channelId === '22') a.emit(select('11'));
  });
  a.emit(select('22'));
  assert.deepEqual(order, ['flux 22', 'switch 22', 'flux 11', 'switch 11']);
  assert.ok(a.errors.some(([name]) => name === 'Flux onSwitch'));
  a.navigation();
  a.emit(select('22'));
  a.navigation(plugin);
  a.clear();
  a.emit(snapshot);
  a.emit(select('22'));
  assert.equal(order.filter(value => value.startsWith('switch')).length, 2);
});

test('joined threads with missing types keep the snapshot and other channel methods intact', () => {
  const a = worker(), event = connection();
  event.guilds[0].joinedThreads = [
    { id: '12', parent_id: '11' },
    { id: '13', parent_id: '11', type: 12 }
  ];
  a.emit(event);
  assert.deepEqual(a.errors, []);
  assert.equal(a.GuildStore.isReady(), true);
  const threads = a.ActiveJoinedThreadsStore.getActiveJoinedThreadsForGuild('1')['11'];
  for (const id of ['12', '13']) {
    const view = a.ChannelStore.getChannel(id);
    assert.equal(view, threads[id].channel);
    assert.equal(view.isThread(), true);
    assert.equal(view.getGuildId(), '1');
    assert.equal(view.parent_id, '11');
    assert.equal(Object.isFrozen(view), true);
  }
  assert.equal(threads['12'].channel.type, undefined);
  assert.equal(threads['13'].channel.type, 12);
  assert.equal(a.ChannelStore.getChannel('11').isThread(), false);
  a.emit({ type: 'LOGOUT' });
  assert.equal(a.ChannelStore.getChannel('12'), undefined);
});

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

test('guild pickers follow provider order, publish atomic snapshots and retire on logout', () => {
  const a = worker(), b = worker();
  const sorted = a.webpack.getStore('SortedGuildStore');
  const list = () => sorted.getFlattenedGuildIds();
  assert.equal(sorted, a.webpack.getByKeys('getFlattenedGuildIds'));
  assert.throws(list, /No Phoenix server list connection/);
  const events = [];
  sorted.addChangeListener(() => events.push(a.GuildStore.isReady() ? [...list()] : null));
  const snapshot = connection();
  snapshot.guilds.unshift({ id: '23', name: 'Top', joinedThreads: [], channels: [] });
  a.emit(snapshot);
  const ids = list();
  assert.deepEqual([...ids], ['23', '1']);
  assert.equal(ids, list());
  assert.ok(Object.isFrozen(ids));
  assert.deepEqual(Array.from(a.GuildStore.getGuildsArray(), g => g.id), [...ids]);
  assert.equal(a.GuildStore.getGuildsArray()[0], a.GuildStore.getGuild('23'));
  assert.throws(() => ids.reverse(), { name: 'TypeError' });
  assert.throws(() => b.SortedGuildStore.getFlattenedGuildIds(), /No Phoenix server list connection/);
  snapshot.guilds.reverse();
  assert.equal(list(), ids);
  a.emit(snapshot);
  assert.deepEqual([...list()], ['1', '23']);
  assert.deepEqual([...ids], ['23', '1']);
  a.emit({ type: 'LOGOUT' });
  assert.throws(list, /No Phoenix server list connection/);
  assert.deepEqual(events, [['23', '1'], ['1', '23'], null]);
  assert.deepEqual(a.errors, []);
});

test('server folders keep user order, add ungrouped guilds and notify only changed views', () => {
  const a = worker(), order = a.SortedGuildStore, expanded = a.ExpandedGuildFolderStore;
  const folders = () => order.getGuildFolders();
  const ids = () => [...order.getFlattenedGuildIds()];
  const input = connection();
  input.guilds.push(...['102', '103'].map(id => ({ id, channels: [], joinedThreads: [] })));
  const group = { folderId: 44, folderName: 'Art', folderColor: 0, guildIds: ['103', '1'] };
  a.emit({ ...input, guildFolders: { folders: [group] }, expandedGuildFolders: [44] });
  group.guildIds.reverse();
  assert.deepEqual(ids(), ['103', '1', '102']);
  const first = folders();
  assert.equal(order.getGuildFolderById(44), first[0]);
  assert.equal(first[0].folderColor, 0);
  assert.equal(first[1].folderId, undefined);
  assert.equal(first[1].guildIds[0], '102');
  assert.ok(Object.isFrozen(first) && Object.isFrozen(first[0]) && Object.isFrozen(first[0].guildIds));
  expanded.getExpandedFolders().clear();
  assert.equal(expanded.isFolderExpanded(44), true);
  let layouts = 0, changes = 0;
  order.addChangeListener(() => layouts++);
  expanded.addChangeListener(() => changes++);
  const update = fields => a.emit({ type: 'USER_SETTINGS_PROTO_UPDATE', ...fields });
  const layout = rows => update({ settings: { guildFolders: { folders: rows } } });
  update({ expandedGuildFolders: [] });
  assert.equal(folders(), first);
  assert.equal(expanded.isFolderExpanded(44), false);
  update({ expandedGuildFolders: [44, 125] });
  assert.deepEqual([...expanded.getExpandedFolders()], [44]);
  assert.deepEqual([layouts, changes], [0, 2]);
  layout([group, { guildIds: ['103'] }]);
  layout([group, { folderId: 44, guildIds: ['102'] }]);
  layout([{ guildIds: ['999'] }]);
  layout([{ folderId: 1, folderColor: -1, guildIds: ['102'] }]);
  assert.equal(folders(), first);
  assert.deepEqual([layouts, changes], [0, 2]);
  layout([{ guildIds: ['102'] }, group]);
  assert.deepEqual(ids(), ['102', '1', '103']);
  assert.deepEqual([layouts, changes], [1, 2]);
  layout([]);
  assert.equal(order.getGuildFolderById(44), undefined);
  assert.equal(expanded.getExpandedFolders().size, 0);
  assert.deepEqual([layouts, changes], [2, 3]);
  a.emit({ ...input, guildFolders: { folders: [group] }, expandedGuildFolders: [44] });
  a.emit(connection());
  assert.deepEqual(ids(), ['1']);
  assert.equal(expanded.isFolderExpanded(44), false);
  a.emit({ type: 'LOGOUT' });
  assert.throws(folders, /No Phoenix server list connection/);
  assert.throws(() => expanded.getExpandedFolders(), /No Phoenix server list connection/);
});

test('guild emoji updates replace only validated picker data and clear on account changes', () => {
  const a = worker(), b = worker();
  const emoji = a.webpack.getStore('RawGuildEmojiStore');
  assert.equal(a.webpack.getByKeys('getGuildEmojis'), emoji);
  const read = () => emoji.getGuildEmojis('1');
  assert.throws(read, /No Phoenix server list connection/);
  const first = connection();
  const item = { id: '53', name: 'star', animated: true, user: { id: '4' }, roles: ['7'] };
  first.guilds[0].emojis = [item];
  a.emit(first);
  item.name = 'changed';
  const rows = read();
  assert.equal(rows, read());
  assert.ok(Object.isFrozen(rows) && Object.isFrozen(rows['53']));
  assert.deepEqual({ ...rows['53'] }, {
    id: '53', guildId: '1', name: 'star', animated: true, available: true, managed: false
  });
  assert.throws(() => b.RawGuildEmojiStore.getGuildEmojis('1'), /No Phoenix server list connection/);
  let listEvents = 0, emojiEvents = 0;
  a.SortedGuildStore.addChangeListener(() => listEvents++);
  emoji.addChangeListener(() => emojiEvents++);
  const update = (emojis, guildId = '1') => a.emit({ type: 'GUILD_EMOJIS_UPDATE', guildId, emojis });
  update([item], '999');
  update([item, item]);
  update([{ ...item, guild_id: '2' }]);
  update([{ ...item, animated: 'yes' }]);
  update(new Array(1025));
  assert.equal(read(), rows);
  assert.equal(emojiEvents, 0);
  a.emit({ type: 'GUILD_EMOJIS_UPDATE', guild_id: '1', emojis: [{ id: '11', name: 'moon' }] });
  assert.equal(read()['11'].name, 'moon');
  assert.equal(read()['53'], undefined);
  assert.equal(rows['53'].name, 'star');
  assert.equal(listEvents, 0);
  assert.equal(emojiEvents, 1);
  a.emit(connection());
  assert.deepEqual(Object.keys(read()), []);
  a.emit({ type: 'LOGOUT' });
  assert.throws(read, /No Phoenix server list connection/);
});

test('shortcut layers use last registration, remove stale handles and remain worker-local', () => {
  const a = worker(), b = worker();
  const layer = a.webpack.getByKeys('locks', 'toggleLayer');
  const removeFirst = layer.add('panel', () => {});
  const removeNext = layer.add('panel', () => {});
  assert.equal(removeFirst(), false);
  assert.equal(layer.toggleLayer('popup', () => {}), true);
  assert.deepEqual([...layer.locks], ['panel', 'popup']);
  layer.locks.pop();
  assert.equal(layer.locks.length, 2);
  assert.equal(layer.toggleLayer('popup'), false);
  assert.deepEqual([...b.webpack.getByKeys('locks', 'toggleLayer').locks], []);
  assert.equal(removeNext(), true);
  assert.deepEqual([...layer.locks], []);
  assert.throws(() => layer.add('panel', null), /handler/);
});

test('shared channel, roster and permission views follow selection and reject contradictory updates', () => {
  const a = worker(), b = worker(), first = connection();
  const channel = first.guilds[0].channels[0];
  Object.assign(channel, { name: 'Chat', permissions: '1024' });
  Object.assign(first.guilds[0], {
    permissions: '3072', roles: [{ id: '55', name: 'Guests', color: 255, permissions: '3072' }],
    members: [{ userId: '4', roles: ['55'], nick: 'Guest' }],
  });
  a.emit({ ...first, channelId: '11', privateChannels: [{ id: '22', type: 1, recipients: [{ id: '4' }] }] });
  const current = a.ChannelStore.getChannel('11');
  assert.equal(current.getGuildId(), '1');
  assert.equal(a.SelectedGuildStore.getGuildId(), '1');
  assert.equal(a.SelectedChannelStore.getChannelId(), '11');
  assert.equal(a.GuildMemberStore.getNick('1', '4'), 'Guest');
  assert.equal(a.GuildRoleStore.getRole('1', '55').colorString, '#0000ff');
  assert.ok(Object.isFrozen(a.GuildMemberStore.getMember('1', '4').roles));
  channel.name = 'Changed upstream';
  assert.equal(current.name, 'Chat');
  const { VIEW_CHANNEL, SEND_MESSAGES } = a.webpack.getByKeys('VIEW_CHANNEL', 'SEND_MESSAGES');
  assert.equal(a.PermissionStore.can(VIEW_CHANNEL, current), true);
  assert.equal(a.PermissionStore.can(SEND_MESSAGES, { id: '11', permissions: '3072' }), false);
  assert.equal(a.PermissionStore.can(VIEW_CHANNEL | SEND_MESSAGES, '1'), true);
  assert.equal(a.PermissionStore.can(VIEW_CHANNEL, '22'), false);
  assert.equal(b.ChannelStore.hasChannel('11'), false);
  assert.equal(a.ChannelStore.getDMFromUserId('4'), '22');
  a.emit({ type: 'CHANNEL_SELECT', channelId: '22' });
  assert.equal(a.SelectedGuildStore.getGuildId(), null);
  assert.equal(a.SelectedChannelStore.getChannelId('1'), '11');
  a.emit({ type: 'CHANNEL_SELECT', channelId: '11', guildId: '898' });
  assert.equal(a.SelectedChannelStore.getChannelId(), '22');
  a.emit({ type: 'LOGOUT' });
  assert.equal(a.ChannelStore.hasChannel('11'), false);
  assert.equal(a.PermissionStore.can(VIEW_CHANNEL, current), false);
  assert.equal(a.GuildMemberStore.getMember('1', '4'), undefined);
});

test('public value helpers preserve integer precision across large snowflakes', () => {
  const { webpack } = worker();
  const ids = webpack.getByKeys('extractTimestamp', 'fromTimestamp');
  const when = 1797000000123;
  const id = ids.fromTimestamp(when);
  assert.equal(ids.extractTimestamp(String(BigInt(id) + 7n)), when);
  assert.equal(ids.compare(id, String(BigInt(id) + 1n)), -1);
  assert.throws(() => ids.extractTimestamp(1), /Discord ID/);
  assert.throws(() => ids.fromTimestamp(0), /range/);
  const users = webpack.getByKeys('getGlobalName', 'getName');
  assert.equal(users.getName({ global_name: 'Alias', username: 'login' }), 'Alias');
  assert.equal(users.getName({ username: 'login' }), 'login');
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

test('combined viewport and motion queries emit transitions only and retire their subscriptions', () => {
  const a=worker(), b=worker();
  const w=a.window, changes=[];
  w.innerWidth=1200;
  w.innerHeight=800;
  const query=w.matchMedia('screen and (min-width: 55em) and (prefers-reduced-motion: no-preference)');
  const resizeOnly=w.matchMedia('(orientation: portrait)');
  const add=e=>changes.push([e.type,e.matches,e.target===query]);
  query.addEventListener('change',add);
  query.addListener(add);
  const other=w.matchMedia('(prefers-reduced-motion)');
  other.addEventListener('change',()=>changes.push('motion'),{once:true});
  resizeOnly.onchange=e=>changes.push(['orientation',e.matches]);
  assert.deepEqual(a.watched,[true]);
  assert.deepEqual(b.watched,[]);
  assert.equal(query.matches,true);
  w.innerWidth=1120;
  a.viewport(true,false);
  assert.deepEqual(changes,[]);
  w.innerWidth=700;
  a.viewport(true,false);
  a.viewport(true,false);
  assert.deepEqual(changes,[['change',false,true],['orientation',true]]);
  w.reduced=true;
  a.viewport(false,true);
  assert.deepEqual(changes.at(-1),'motion');
  w.innerWidth=950;
  a.viewport(true,false);
  assert.equal(query.matches,false);
  assert.deepEqual(changes.at(-1),['orientation',false]);
  w.reduced=false;
  a.viewport(false,true);
  assert.deepEqual(changes.at(-1),['change',true,true]);
  assert.equal(changes.length,5);
  query.removeListener(add);
  assert.deepEqual(a.watched,[true,false]);
  other.onchange=add;
  a.clear();
  assert.deepEqual(a.watched,[true,false,true,false]);
  w.reduced=true;
  w.innerWidth=200;
  a.viewport(true,true);
  assert.equal(changes.length,5);
  assert.deepEqual(b.watched,[]);
});

test('worker profiles keep only local presentation data and never survive an account switch', () => {
  const a = worker(), b = worker(), user = { id: '40', username: 'Artist', global_name: 'A', ignored: 'private' };
  const profile = { userId: '40', bio: 'global', themeColors: [0x123456, 0x56789a], ignored: 'private' };
  const member = { userId: '40', guildId: '1', bio: 'club', pronouns: 'she/her' };
  const names = [], profiles = [];
  assert.equal(a.webpack.getStore('UserProfileStore'), a.UserProfileStore);
  assert.equal(a.AuthenticationStore.getId(), null);
  assert.equal(a.UserStore.getCurrentUser(), undefined);
  assert.equal(a.UserProfileStore.getUserProfile('40'), undefined);
  assert.equal(a.UserProfileStore.getGuildMemberProfile('40', '1'), null);
  a.UserStore.addChangeListener(() => names.push(a.UserStore.getCurrentUser()?.username));
  a.UserProfileStore.addChangeListener(() => profiles.push(a.UserProfileStore.getUserProfile('40')?.bio));
  a.emit({ ...connection(), user, users: [{ id:'44', username:'Guest' }], profiles: [profile, member] });
  user.username = 'Changed after receipt';
  profile.themeColors[0] = 0;
  assert.equal(a.UserStore.getCurrentUser().username, 'Artist');
  assert.equal(a.UserStore.getCurrentUser().globalName, 'A');
  assert.equal(a.UserStore.getUser('44').username, 'Guest');
  assert.equal(a.UserStore.getUser('45'), undefined);
  assert.equal(a.UserStore.getUser('40').ignored, undefined);
  assert.equal(a.AuthenticationStore.getId(), '40');
  const read = a.UserProfileStore.getUserProfile('40');
  assert.equal(read.ignored, undefined);
  assert.equal(read.themeColors[0], 0x123456);
  assert.ok(Object.isFrozen(read) && Object.isFrozen(read.themeColors));
  assert.equal(a.UserProfileStore.getGuildMemberProfile('40', '1').pronouns, 'she/her');
  assert.equal(a.UserProfileStore.getGuildMemberProfile('40', '2'), null);
  assert.equal(b.UserStore.getCurrentUser(), undefined);
  assert.equal(b.UserProfileStore.getUserProfile('40'), undefined);
  a.emit({ type:'USER_UPDATE', user:{ id:'40', username:'New' } });
  assert.equal(a.UserStore.getCurrentUser().username, 'New');
  assert.equal(a.UserStore.getCurrentUser().globalName, 'A');
  a.emit({ type:'USER_PROFILE_FETCH_SUCCESS', user:{ id:'40' }, user_profile:{ bio:'updated', theme_colors:[2,3] } });
  assert.equal(a.UserProfileStore.getUserProfile('40').bio, 'updated');
  assert.equal(a.UserProfileStore.getGuildMemberProfile('40', '1').bio, 'club');
  a.emit({ ...connection(), user:{ id:'50', username:'Other' } });
  assert.equal(a.UserProfileStore.getUserProfile('40'), undefined);
  assert.equal(a.UserStore.getUser('40'), undefined);
  assert.equal(a.AuthenticationStore.getId(), '50');
  a.emit({ type:'LOGOUT' });
  assert.equal(a.AuthenticationStore.getId(), null);
  assert.deepEqual(names, ['Artist','New','Other',undefined]);
  assert.deepEqual(profiles, ['global','updated',undefined,undefined]);
});

test('invalid local profile data cannot mutate a good snapshot or expose an earlier account', () => {
  const host = worker();
  const valid = () => ({ ...connection(), user:{ id:'40', username:'Example' }, profiles:[{ userId:'40', bio:'first' }] });
  host.emit(valid());
  host.emit({ type:'USER_PROFILE_FETCH_SUCCESS', user:{ id:'40' },
    user_profile:{ bio:'rejected', theme_colors:[0, 0x1000000] } });
  assert.equal(host.errors.length, 1);
  assert.match(host.errors[0].join(' '), /USER_PROFILE_FETCH_SUCCESS.*profile colors/);
  assert.equal(host.UserProfileStore.getUserProfile('40').bio, 'first');
  for (const entry of [
    { profiles:Array.from({ length:33 }, (_, i) => ({userId:String(i+1), bio:'a'.repeat(4096)})) },
    { user:{ id:'not-an-id' } }, { users:new Array(513).fill({id:'44'}) },
    { profiles:[{userId:'40'}, {userId:'40'}] }, { profiles:[{userId:'40', bio:'a'.repeat(4097)}] }
  ]) {
    host.emit(valid());
    const before = host.errors.length;
    host.emit({ ...valid(), ...entry });
    assert.equal(host.errors.length, before + 1);
    assert.equal(host.errors.at(-1)[0], 'Flux CONNECTION_OPEN');
    assert.equal(host.AuthenticationStore.getId(), null);
    assert.equal(host.UserProfileStore.getUserProfile('40'), undefined);
  }
  host.emit(valid());
  host.clear();
  assert.equal(host.AuthenticationStore.getId(), null);
  assert.equal(host.UserStore.getUser('40'), undefined);
});

// Run the same source-search and patcher fragments together, as QuickJS does.
// A module provider can publish immediately, later or during cancellation.
const moduleCode = extract([await source('patcher.inc'), files[3]]);
function registry(extra = new Map(), surfaces = []) {
  const counts = [], changes = [];
  const { webpack, patches, stop } = runInNewContext(moduleCode +
    '\n({ webpack, patches, stop(){ for (const cancel of moduleWaiters) cancel(); } })', {
    reportPending: n => counts.push(n),
    renderer: {
      surfaces: { change: (...args) => changes.push(['surface', ...args]) },
      menus: { change: (...args) => changes.push(['menu', ...args]) }
    },
    flux: { dispatcher: {} }, stores: { entries: {} }, relativeClock: { api: {} },
    react: () => ({ React: {}, ReactDOM: {}, surfaces: { modules: surfaces } }),
    VencordHost: { modules: extra }, RegExp
  }, { timeout: 1000 });
  return { webpack, patches, counts, stop, changes };
}

test('source queries use real factories, alias patches reach the mounted export and restore on cleanup', () => {
  const original = value => value + 3;
  const target = { get unavailable() { throw Error('Optional export'); }, a: original };
  const factory = function makePanel() { return target; };
  const { webpack, patches, changes } = registry(new Map(), [
    ['one', target, factory], ['two', { b: original }, function makePanel() { return { b: original }; }]
  ]);
  const query = /makePanel/g;
  assert.equal(webpack.getAllBySource(query).length, 2);
  assert.equal(webpack.getBySource(query, 'return target'), target);
  assert.equal(query.lastIndex, 0);
  assert.equal(webpack.getBySource('not a supplied factory'), undefined);
  const alias = webpack.getBySource('return target', { map: { render: value => value === original } });
  const scope = patches.scope('Addon');
  scope.after(alias, 'render', (_self, _args, result) => result * 2);
  assert.equal(target.a(5), 16);
  assert.equal(alias.render, target.a);
  scope.unpatchAll();
  assert.equal(alias.render, original);
  assert.equal(target.a, original);
  assert.equal(scope.getPatchesByCaller().length, 0);
  assert.deepEqual(changes, [
    ['surface', target, 'a', true], ['menu', target, 'a', true],
    ['surface', target, 'a', false], ['menu', target, 'a', false]
  ]);
});

test('only unresolved module lookups count, without duplicate listeners after resolution or stop', async () => {
  const extra = new Map();
  const callbacks = new Set();
  extra.subscribe = f => { callbacks.add(f); return () => callbacks.delete(f); };
  const { webpack, counts, stop } = registry(extra);
  const byKey = webpack.Filters.byKeys;
  const abort = new AbortController();
  const future = webpack.waitForModule(byKey('later'));
  const cancelled = webpack.waitForModule(byKey('missing'), { signal: abort.signal });
  const fatal = webpack.waitForModule(byKey('notHere'), { fatal: true });
  assert.equal(callbacks.size, 3);
  abort.abort();
  assert.equal(await cancelled, undefined);
  const exported = { later: true };
  extra.set('deferred', exported);
  for (const run of callbacks) run();
  assert.equal(await future, exported);
  assert.equal(await webpack.waitForModule(byKey('later')), exported);
  assert.equal(callbacks.size, 1);
  stop();
  await assert.rejects(fatal, /cancelled/);
  stop();
  assert.equal(callbacks.size, 0);
  assert.deepEqual(counts, [1, 2, 3, 2, 1, 0]);
});

test('a synchronous provider or an abort during initial search leaves no stale module status', async () => {
  const extra = new Map();
  const { webpack, counts } = registry(extra);
  let subscribed = 0, retired = 0;
  const target = { ready: true };
  extra.subscribe = f => {
    ++subscribed;
    extra.set('early', target);
    f();
    return () => { ++retired; };
  };
  assert.equal(await webpack.waitForModule(webpack.Filters.byKeys('ready')), target);
  assert.equal(retired, 1);
  const abort = new AbortController();
  const cancelled = webpack.waitForModule(() => {
    abort.abort();
    return false;
  }, { signal: abort.signal });
  assert.equal(subscribed, 1);
  assert.equal(await cancelled, undefined);
  extra.subscribe = () => { throw Error('Cannot subscribe'); };
  await assert.rejects(webpack.waitForModule(() => false), /Cannot subscribe/);
  assert.deepEqual(counts, [1, 0, 1, 0]);
});

test('plugin-created stores use the same per-worker dispatcher and release subscriptions', () => {
  const a = worker(), b = worker();
  const { Store, connectStores } = a.webpack.getByKeys('Store', 'connectStores');
  const dispatch = a.UserStore._dispatcher;
  assert.equal(typeof connectStores, 'function');
  assert.equal(dispatch, a.webpack.getByKeys('_dispatch'));
  assert.equal(dispatch, a.ChannelStore._dispatcher);
  assert.notEqual(dispatch, b.UserStore._dispatcher);
  class Counter extends Store {
    value = 0;
    constructor() {
      super(dispatch, {
        COUNT(event) { this.value += event.step; },
        MUTED() { this.value++; return false; },
        MANUAL() { this.value++; this.emitChange(); },
      });
    }
  }
  const counter = new Counter(), seen = [];
  const cancel = counter.addChangeListener(() => seen.push(counter.value));
  const release = dispatch.addInterceptor(e => e.type === 'COUNT' && e.step === 99);
  dispatch._dispatch({ type: 'COUNT', step: 99 });
  a.emit({ type: 'COUNT', step: 4 });
  b.emit({ type: 'COUNT', step: 8 });
  a.emit({ type: 'MUTED' });
  a.emit({ type: 'MANUAL' });
  assert.deepEqual(seen, [4, 6]);
  release();
  a.emit({ type: 'COUNT', step: 99 });
  cancel();
  assert.deepEqual(seen, [4, 6, 105]);
  counter.destroy();
  a.emit({ type: 'COUNT', step: 1 });
  assert.equal(counter.value, 105);
  assert.equal(a.LocaleStore.locale, a.LocaleStore.getLocale());
  assert.deepEqual(a.errors, []);
});

test('external store middleware handles selectors, unsubscribe, identity, and replacement', () => {
  const { webpack } = worker();
  const api = webpack.getByKeys('create', 'createStore', 'useStore');
  assert.equal(webpack.getBySource('useSyncExternalStoreWithSelector', 'useDebugValue'), api);
  const middleware = webpack.getModule(webpack.Filters.byStrings('getState', 'equalityFn', 'fireImmediately'),
    { searchExports: true });
  assert.equal(middleware, api.subscribeWithSelector);
  const store = api.create()(middleware(set => ({ value: 1, extra: 0, bump() { set(s => ({value: s.value + 1})); } })));
  const events = [], all = [];
  const off = store.subscribe(s => s.value, (next, prev) => events.push([next, prev]),
    { fireImmediately: true, equalityFn: (a, b) => (a % 2) === (b % 2) });
  const finish = store.subscribe((next, prev) => all.push([next.extra, prev.extra]));
  store.setState({ extra: 1 });
  store.getState().bump();
  store.setState({ value: 4 });
  store.setState(store.getState());
  assert.deepEqual(events, [[1, 1], [2, 1]]);
  assert.deepEqual(all, [[1, 0], [1, 1], [1, 1]]);
  assert.equal(store.getInitialState().value, 1);
  off();
  finish();
  store.setState({ value: 5 }, true);
  assert.equal(store.getState().extra, undefined);
  assert.equal(events.length, 2);
  assert.equal(all.length, 3);
  assert.notEqual(worker().webpack.getByKeys('createStore', 'useStore'), api);
});

test('voice state updates are atomic, bounded, read-only and separate from the local call indicator', () => {
  const a = worker(), b = worker(), store = a.VoiceStateStore;
  const packet = connection();
  packet.guilds[0].channels.push({ id: '12', type: 2 }, { id: '13', type: 13 });
  packet.user = { id: '24', username: 'Listener' };
  packet.voiceStates = [{ user_id: '24', channel_id: '12', guild_id: '1', self_mute: true, session_id: 'ignored' }];
  let calls = 0, channelChanges = 0;
  store.addChangeListener(() => ++calls);
  a.SelectedChannelStore.addChangeListener(() => ++channelChanges);
  assert.equal(store.getVoiceStateForUser('24'), undefined);
  a.emit(packet);
  const first = store.getVoiceStatesForChannel('12'), user = first['24'];
  assert.equal(user.selfMute, true);
  assert.equal(user.session_id, undefined);
  assert.equal(store.getVoiceStates('1')['24'], user);
  assert.equal(store.getVoiceStateForChannel('12'), user);
  assert.equal(a.SelectedChannelStore.getVoiceChannelId(), '12');
  assert.ok(Object.isFrozen(user) && Object.isFrozen(first));
  assert.equal(b.VoiceStateStore.getVoiceStateForUser('24'), undefined);
  const update = (...voiceStates) => a.emit({ type: 'VOICE_STATE_UPDATES', voiceStates });
  for (const bad of [
    { userId: '2', channelId: '11' }, { userId: '2', channelId: '12', guildId: '5' },
    { userId: '2', channelId: '13', mute: 1 }, { userId: '24', channelId: '13' }
  ]) {
    update({ userId: '24', channelId: null }, bad);
    assert.equal(store.getVoiceStatesForChannel('12'), first);
  }
  assert.equal(a.errors.length, 4);
  assert.equal(calls, 1);
  update({ userId: '25', channelId: '12' });
  assert.equal(channelChanges, 1);
  update({ userId: '24', channelId: '13', selfVideo: true });
  assert.equal(channelChanges, 2);
  assert.equal(store.getVoiceStateForUser('24').selfVideo, true);
  assert.equal(store.getVoiceStateForChannel('12', '24'), undefined);
  assert.equal(first['24'], user);
  assert.equal(store.getVoiceStateForChannel('12', '25').userId, '25');
  update({ userId: '24', channelId: null });
  assert.equal(a.SelectedChannelStore.getVoiceChannelId(), null);
  assert.equal(calls, 4);
  a.emit({ type: 'CONNECTION_CLOSED' });
  assert.equal(store.getVoiceStateForUser('25'), undefined);
  assert.equal(Object.keys(store.getVoiceStates('1')).length, 0);
  assert.equal(calls, 5);
});
