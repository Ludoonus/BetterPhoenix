// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { catalogHeader, inventory } from '../scripts/lib/vencord-runtime-probe.mjs';

test('worker inventory separates entry, activation, shutdown, active settings, commands and configuration', () => {
  const entries = new Set(['one', 'two', 'three', 'four']);
  const output = [
    'two\tstart\tnone\t0\tcontrols\tMissing provider',
    'one\tentry\tnone\t0\tnone\tImport failed',
    'four\tcompleted\tavailable\t2\tcontrols\t',
    'three\tstop\tno-visible-fields\t0\tpartial\tCleanup failed'
  ].join('\r\n');
  const {table, ...counts} = inventory(output, entries);
  assert.deepEqual(counts, {loaded:3, started:2, completed:1, editors:1, commandPlugins:1, configurable:2, partial:1});
  assert.deepEqual(table.trimEnd().split('\n').slice(1), [
    'one\tfailed\t-\t-\t-\t-\t-\tImport failed',
    'two\tpass\tfailed\t-\t-\t-\tcontrols\tMissing provider',
    'three\tpass\tpass\tfailed\tno-visible-fields\t0\tpartial\tCleanup failed',
    'four\tpass\tpass\tpass\tavailable\t2\tcontrols\t-'
  ]);
});

test('worker inventory rejects missing, repeated, unknown and inconsistent observations', () => {
  const entries = new Set(['one']);
  const ok = 'one\tcompleted\tavailable\t2\tcontrols\t';
  for (const row of ['', ok + '\n' + ok, 'unknown\tcompleted\tnone\t0\tnone\t',
    'one\tstart\tnone\t0\tnone\t', 'one\tentry\tavailable\t2\tcontrols\tProblem', 'one\tcompleted\tunknown\t0\tnone\t',
    'one\tcompleted\tavailable\t2\tcontrols\tfailed', ok + '\tunexpected',
    'one\tstart\tnone\t1\tnone\tmissing', 'one\tcompleted\tnone\t-1\tnone\t',
    'one\tentry\tnone\t0\tcontrols\tProblem', 'one\tstart\tnone\t0\tbogus\tProblem',
    'one\tcompleted\tnone\t0f\tnone\t', 'one\tcompleted\tnone\t257\tnone\t'])
    assert.throws(() => inventory(row, entries), /runtime/);
});

test('desktop catalog is tied to the original archive, strictly typed and safe to embed', () => {
  const compiler = 'folder\tcompiler\tfirst_error\n' +
    'alpha\tcompiled\nbeta\tcompiled\ngamma.desktop\tcompiled\n';
  const { table } = inventory('alpha\tcompleted\tavailable\t2\tcontrols\t\n' +
    'beta\tstart\tnone\t0\tcontrols\tNo Phoenix composer connection. "ignored"\n' +
    'gamma.desktop\tentry\tnone\t0\tnone\tUnknown module', new Set(['alpha','beta','gamma.desktop']));
  const header = catalogHeader(compiler, table);
  assert.match(header, /static_assert\(digest == "[0-9a-f]{64}"/);
  assert.match(header, /"alpha", Status::passed, true, 2, Editor::controls/);
  assert.match(header, /"beta", Status::composer, false, 0, Editor::controls/);
  assert.match(header, /"gamma.desktop", Status::importFailed, false/);
  assert.doesNotMatch(header, /ignored|Unknown module/);
  assert.throws(() => catalogHeader(compiler.replace('beta', 'beta"'), table));
  assert.throws(() => catalogHeader(compiler, table.replace('beta','alpha')));
  assert.throws(() => catalogHeader(compiler, table.replace('\tpass\tfailed', '\tfailed\tfailed')));
  assert.throws(() => catalogHeader(compiler, table.replace('gamma.desktop', 'unexpected')));
  assert.throws(() => catalogHeader(compiler, table.replace('alpha', 'alpha"')));
  assert.throws(() => catalogHeader(compiler, table.replace('pass\tpass\tpass','pass\tpass\t-')));
});
