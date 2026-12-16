// SPDX-License-Identifier: Apache-2.0
import assert from 'node:assert/strict';
import test from 'node:test';
import { sha256 } from '../scripts/lib/release.mjs';
import { compareIdle } from '../scripts/lib/idle-comparison.mjs';
import { header, matchesIdleWorkload, summarizeIdle, validateTargets } from '../scripts/lib/idle-metrics.mjs';

const targets = [{ role: 'client', pid: 17 }, { role: 'worker', pid: 23 }];
const samples = [
  [0, 100, 40, 'client', 17, 0, 200, 400, 9, 0, 0, 0, 0, 2, 3, 11, 21],
  [0, 100, 40, 'worker', 23, 0, 10, 25, 3, 0, 0, 0, 0, 2, 2, -1, -1],
  [1, 1000200, 55, 'client', 17, 2500000, 10, 400, 8, 10, 25, 2, 70, 1, 4, 13, 22],
  [1, 1000200, 55, 'worker', 23, 1000000, 200, 50, 4, 20, 40, 4, 50, 3, 1, 3, 5],
  [2, 2000100, 10, 'client', 17, 4000000, 10, 400, 8, 50, 50, 3, 85, 1, 4, 9, 20],
  [2, 2000100, 10, 'worker', 23, 1000000, 10, 30, 5, 50, 40, 4, 79, 3, 1, 3, 6]
];
const csv = rows => [header, ...rows.map(r => r.join(','))].join('\r\n') + '\r\n';
const parse = rows => summarizeIdle(csv(rows), targets, 2);

test('idle metrics sum simultaneous samples before taking medians', () => {
  const { combined, processes, durationUs, maxScheduleErrorUs, maxSpanUs } = parse(samples);
  assert.equal(durationUs, 2000000);
  assert.equal(maxSpanUs, 55);
  assert.equal(maxScheduleErrorUs, 200);
  assert.equal(combined.cpuPercentOneCore, 25);
  assert.equal(processes[1].cpuPercentOneCore, 5);
  assert.deepEqual(combined.privateBytes, { first: 210, median: 210, last: 20, peak: 210 });
  assert.equal(processes[0].privateBytes.median + processes[1].privateBytes.median, 20);
  assert.equal(combined.readBytes, 100);
  assert.equal(combined.writeBytes, 90);
  assert.equal(combined.writeOps, 7);
  assert.equal(combined.handles.last, 13);
  assert.equal(combined.userObjects.peak, 5);
  assert.equal(combined.cycles, 164);
});

test('idle metrics distinguish missing GPU counters from measured zero', () => {
  const { combined, processes } = parse(samples);
  assert.equal(processes[0].gpuDedicatedBytes.median, 11);
  assert.equal(processes[1].gpuDedicatedBytes, null);
  assert.equal(combined.gpuDedicatedBytes, null);
  assert.equal(combined.gpuSharedBytes, null);
  const rows = structuredClone(samples);
  rows[1][15] = 0;
  const withZero = parse(rows);
  assert.equal(withZero.processes[1].gpuDedicatedBytes.first, 0);
  assert.equal(withZero.combined.gpuDedicatedBytes.median, 12);
  assert.equal(withZero.combined.gpuSharedBytes, null);
});

test('a capture cannot silently skip a process, restart, counter reset or missed time point', () => {
  for (const [row, column, value] of [
    [2, 0, 2], [1, 1, 102], [3, 2, 35], [5, 3, 'manager'], [5, 4, 29], [2, 5, ''],
    [1, 5, 1], [4, 5, 500], [3, 6, -1], [5, 10, 0], [5, 11, '4.2'], [0, 12, 1],
    [3, 13, '1e3'], [3, 14, '9007199254740992'], [3, 15, -2]
  ]) {
    const rows = structuredClone(samples);
    rows[row][column] = value;
    assert.throws(() => parse(rows));
  }
  assert.throws(() => parse(samples.slice(0, -1)), /Incomplete/);
  assert.throws(() => summarizeIdle(csv(samples), targets, 3), /Incomplete/);
  assert.throws(() => parse([...samples, ...samples]), /Incomplete/);
  assert.throws(() => summarizeIdle('bad header', targets, 2), /header/);
  assert.throws(() => summarizeIdle(csv(samples), targets, 0), /duration/);
});

test('targets reject duplicate processes, ambiguous roles and invalid IDs', () => {
  assert.throws(() => validateTargets([]));
  assert.throws(() => validateTargets([...targets, { role: 'manager', pid: 23 }]));
  assert.throws(() => validateTargets([...targets, { role: 'client', pid: 24 }]));
  for (const pid of [0, 1.5, -1, 2 ** 32, NaN]) assert.throws(() => validateTargets([{ pid, role: 'worker' }]));
  assert.throws(() => validateTargets([{ pid: 2, role: 'other' }]));
  assert.doesNotThrow(() => validateTargets([...targets, { role: 'worker', pid: 123 }]));
});

function observations() {
  return Array.from({ length: 10 }, (_, run) => {
    const modified = run % 2 === 1;
    const rows = Array.from({ length: 301 }, (_, i) => [
      i, i * 1e6, 70, 'client', 100 + run, i * (modified ? 200000 : 100000),
      (100 + run) * 1048576, 150 * 1048576, 20, i, i * (modified ? 4 : 3), i, 10 * i, 1, 2, 0, -1
    ]);
    const text = csv(rows);
    return { csv: text, receipt: { schema: 1, warmup: 60, seconds: 300, fixture: 'display-A',
      platform: 'windows', architecture: 'x64', probeSha256: 'same', workload: modified ? 'theme' : 'stock',
      started: new Date(run * 370000).toISOString(), finished: new Date(run * 370000 + 360000).toISOString(),
      targets: [{ pid: 100 + run, role: 'client' }], csvSha256: sha256(text),
      combined: { privateBytes: { median: 0 } } } };
  });
}

test('paired observations recompute counters from the verified CSV payloads', () => {
  const result = compareIdle(observations());
  assert.equal(result.pairs.length, 5);
  assert.deepEqual(result.deltas.privateMiB, { min: 1, median: 1, max: 1 });
  assert.equal(result.deltas.cpuPercentagePoints.median, 1);
  assert.equal(result.deltas.processWriteBytes.median, 300);
  assert.equal(result.deltas.gpuDedicatedMiB.median, 0);
  assert.equal(result.deltas.gpuSharedMiB, null);
});

test('a tray comparison includes the native client in both runs and only the manager on top', () => {
  const data = observations();
  for (const item of data.filter((_, i) => i % 2)) {
    const { receipt } = item;
    receipt.workload = 'settings';
    receipt.targets.push({ role: 'manager', pid: 500 });
    const lines = item.csv.trimEnd().split('\r\n');
    item.csv = [lines[0], ...lines.slice(1).flatMap(line => {
      const manager = line.split(',');
      manager.splice(3, 4, 'manager', '500', '0', String(4 * 1048576));
      return [line, manager.join(',')];
    })].join('\r\n') + '\r\n';
    receipt.csvSha256 = sha256(item.csv);
  }
  const result = compareIdle(data);
  assert.equal(result.workload, 'settings');
  assert.equal(result.deltas.privateMiB.median, 5);
  assert.equal(result.deltas.cpuPercentagePoints.median, 1);
  const { targets } = data[1].receipt;
  assert.equal(matchesIdleWorkload('settings', targets), true);
  assert.equal(matchesIdleWorkload('plugins', targets), false);
  assert.equal(matchesIdleWorkload('theme', targets), false);
  assert.equal(matchesIdleWorkload('settings', [...targets, { role: 'worker', pid: 17 }]), false);
  targets.pop();
  assert.throws(() => compareIdle(data), /consistent process roles/);
});

test('comparisons reject partial, edited, irregular, overlapping or mismatched runs', () => {
  const data = observations();
  assert.throws(() => compareIdle(data.slice(0, 8)), /five alternating/);
  for (const update of [
    item => { item.csv += '\n'; },
    item => { item.receipt.workload = 'observe'; },
    item => { item.receipt.fixture = 'B'; },
    item => { item.receipt.probeSha256 = 'other'; },
    item => { item.receipt.started = data[0].receipt.started; },
    item => { item.receipt.warmup = 1; },
    item => { item.csv = item.csv.replace(',70,client,', ',2000000,client,'); item.receipt.csvSha256 = sha256(item.csv); }
  ]) {
    const changed = structuredClone(data);
    update(changed[1]);
    assert.throws(() => compareIdle(changed));
  }
});
