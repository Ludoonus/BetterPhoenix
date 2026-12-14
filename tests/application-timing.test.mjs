// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { applicationTiming } from '../native/plugins/compat/vencord/application-timing.js';
import { registeredPages } from '../native/plugins/compat/vencord/settings-pages.js';

test('launch timing waits for a measured snapshot and keeps its units and identity', () => {
  let source, reads = 0;
  const time = applicationTiming(() => { reads++; return source; });
  assert.equal(reads, 0);
  assert.equal(time.logs, undefined);
  assert.deepEqual(time.logGroups, []);
  assert.equal(time.endTime_, undefined);
  const first = 1730000000000;
  source = [{ timestamp: first, log: 'Open' }, { timestamp: first + 11.5, log: 'Draw' }];
  const logs = time.logs;
  const readyReads = reads;
  source[1].timestamp = 0;
  assert.equal(time.logs, logs);
  assert.equal(time.endTime_, first + 11.5);
  assert.equal(time.logGroups[0].nativeLogs, logs);
  assert.equal(reads, readyReads);
  assert.ok(logs.every(row => row.prefix.includes('BetterPhoenix')));
  assert.deepEqual(logs.map(row => row.delta), [0, 11.5]);
  assert.throws(() => { logs[0].timestamp = 999; }, TypeError);
  assert.throws(() => logs.push({}), TypeError);
});

test('invalid readings cannot become timings and plugin marks cannot rewrite the manager clock', () => {
  const row = { timestamp: 15, log: 'Entry' };
  for (const source of [[], [{ ...row, timestamp: NaN }], [row, { ...row, timestamp: 14 }],
    [{ log: '', timestamp: 1 }], Array(65).fill(row)]) {
    assert.equal(applicationTiming(() => source).logs, undefined);
  }
  const time = applicationTiming(() => [row]);
  assert.throws(() => time.markAt('bad', NaN), TypeError);
  assert.throws(() => time.markWithDelta('bad', Infinity), TypeError);
  time.markAt('custom', 19);
  assert.equal(time.logs[1].timestamp, 19);
  assert.equal(time.endTime_, 15);
  assert.equal(time.logGroups[0].nativeLogs.length, 1);
  assert.notEqual(time.logs[1].prefix, time.logs[0].prefix);
  for (let i = 1; i < 64; i++) time.markAt('mark', 19 + i);
  assert.throws(() => time.markAt('large', 301), RangeError);
});

test('custom settings follow the original registry between start, removal and reload', () => {
  const registry = { customEntries: [] };
  const panel = { key: 'tools', title: 'Tools', panelTitle: 'More tools', Component: () => null };
  assert.deepEqual(registeredPages(undefined), []);
  registry.customEntries.push(panel);
  const [page] = registeredPages(registry);
  assert.equal(page.title, 'More tools');
  assert.equal(page.Component, panel.Component);
  registry.customEntries.push({ ...panel });
  assert.throws(() => registeredPages(registry), /duplicate/);
  registry.customEntries.splice(0);
  assert.deepEqual(registeredPages(registry), []);
  registry.customEntries.push({ ...panel, key: 'other', Component: null });
  assert.throws(() => registeredPages(registry), /Invalid/);
  assert.throws(() => registeredPages({ customEntries: Array(33).fill(panel) }), RangeError);
});
