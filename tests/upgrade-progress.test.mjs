// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdtemp, rm, writeFile } from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { waitForUpgrade } from '../scripts/lib/upgrade-progress.mjs';

async function fixture(t) {
  const root = await mkdtemp(path.join(os.tmpdir(), 'bp-upgrade-progress-'));
  t.after(() => rm(root, { recursive: true, force: true }));
  const save = (fields, name = 'apply-last.json') => writeFile(path.join(root, name),
    JSON.stringify({ parentPid: 21, helperPid: 31, installRoot: 'app', phase: 'verifying', ...fields }));
  return { root, save };
}

test('upgrade retains distinct helpers and requires the final install receipt', async t => {
  const { root, save } = await fixture(t);
  await save({ message: 'Checking' });
  let ticks = 0;
  const proof = await waitForUpgrade(root, 21, 'app', async ms => {
    assert.equal(ms, 100);
    if (++ticks === 3) await save({ helperPid: 32, message: 'Verified' });
    if (ticks === 6) await save({ helperPid: 32, phase: 'complete', guiPid: 77 });
  });
  assert.deepEqual(proof.transitions.map(r => r.helperPid), [31, 32, 32]);
  assert.deepEqual(proof.observedPhases, ['verifying', 'complete']);
  assert.equal(proof.receipt.guiPid, 77);
});

test('a per-helper receipt cannot authorize a restart or disclose a different installation', async t => {
  const { root, save } = await fixture(t);
  await save({ message: 'Bootstrap' });
  await save({ message: 'Bootstrap' }, 'apply-01234567-89AB-CDEF-0123-456789ABCDEF.json');
  await save({ helperPid: 32, phase: 'complete' }, 'apply-01234567-89AB-CDEF-0123-456789ABCDE1.json');
  await save({ installRoot: 'elsewhere', message: 'foreign' }, 'apply-01234567-89AB-CDEF-0123-456789ABCDE2.json');
  await save({ parentPid: 20, message: 'foreign' }, 'apply-01234567-89AB-CDEF-0123-456789ABCDE3.json');
  let ticks = 0;
  await assert.rejects(waitForUpgrade(root, 21, 'app', async () => { ++ticks; }), error => {
    assert.match(error.message, /45 seconds \(verifying\)/);
    assert.match(error.message, /helper 31 verifying Bootstrap/);
    assert.match(error.message, /helper 32 complete/);
    assert.doesNotMatch(error.message, /foreign/);
    return true;
  });
  assert.equal(ticks, 450);
});

test('upgrade rejects a foreign parent, wrong install root and reported failure', async t => {
  const { root, save } = await fixture(t);
  for (const fields of [{ parentPid: 20 }, { installRoot: 'other' }, { phase: 'error' }]) {
    await save({ phase: 'complete', ...fields });
    await assert.rejects(waitForUpgrade(root, 21, 'app', async () => {}),
      fields.phase ? /helper 31 error/ : { code: 'ERR_ASSERTION' });
  }
});
