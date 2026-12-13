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

function worker() {
  let loads = 0;
  const errors = [];
  const { webpack, clear } = runInNewContext(code + '\n({ webpack, clear: flux.clear })', {
    loadServerList() { ++loads; return runInNewContext(extract([files[1]]), {}, { timeout: 1000 }); },
    document: {}, console: { error: (...args) => errors.push(args) }
  }, { timeout: 1000 });
  const dispatcher = webpack.getByKeys('dispatch', 'subscribe');
  return { webpack, clear, errors, get loads() { return loads; }, emit: event => dispatcher.dispatch(event), ...webpack.Stores };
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
