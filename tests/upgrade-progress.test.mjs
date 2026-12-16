// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdtemp, rm, writeFile } from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { waitForUpgrade } from '../scripts/lib/upgrade-progress.mjs';
import { upgradeSource } from '../scripts/lib/upgrade-sources.mjs';

test('pinned upgrade sources keep live, local and older ZIP evidence separate', () => {
  assert.equal(upgradeSource().previous, '0.1.4');
  assert.equal(upgradeSource().receipt, 'upgrade-receipt.json');
  const last = upgradeSource({ zip: true });
  assert.equal(last.receipt, 'zip-upgrade-receipt.json');
  assert.equal(last.previous, '0.1.55');
  assert.equal(last.archiveSize, 3258006);
  assert.equal(last.archiveDigest, '5c4f42cdfe5ee8d5125f48be13735df898f8f6f3df43c1196938dfd462adb317');
  const v54 = upgradeSource({ zip: true, from: '0.1.54' });
  assert.equal(v54.archiveSize, 3228726);
  assert.equal(v54.archiveDigest, 'f44fea4ff15d47fcac79f781d259e1dbd9b214a96e30dfc7062cb08739b46f94');
  const v53 = upgradeSource({ zip: true, from: '0.1.53' });
  assert.equal(v53.archiveSize, 3205544);
  assert.equal(v53.archiveDigest, '49fcd35b4d26cc91ad1d160feb3bba2f74d62bfc3467654b1661c7cdaf14df36');
  const v52 = upgradeSource({ zip: true, from: '0.1.52' });
  assert.equal(v52.archiveSize, 3198555);
  assert.equal(v52.archiveDigest, 'a3ababc3523988663f3abbd8022b342c9396933395489f4b472fa8d657cc0618');
  const v51 = upgradeSource({ zip: true, from: '0.1.51' });
  assert.equal(v51.archiveSize, 3182425);
  assert.equal(v51.archiveDigest, '0b6eae0194c377328afbc95297729c456c91eaa270a4531ca17b07e102825256');
  const previous = upgradeSource({ zip: true, from: '0.1.49' });
  assert.equal(previous.archiveSize, 3124742);
  assert.equal(previous.archiveDigest, '8bd1c3c6c631274f35ff2f0b759842b6316a1e4705b9b05611cc79d9f9db907b');
  assert.equal(upgradeSource({ zip: true, from: '0.1.48' }).archiveSize, 3102507);
  assert.equal(upgradeSource({ zip: true, from: '0.1.47' }).archiveSize, 3073299);
  assert.equal(upgradeSource({ zip: true, from: '0.1.46' }).archiveSize, 3054527);
  assert.equal(upgradeSource({ zip: true, from: '0.1.45' }).archiveSize, 3039045);
  assert.equal(upgradeSource({ zip: true, from: '0.1.44' }).archiveSize, 3005545);
  assert.equal(upgradeSource({ zip: true, from: '0.1.41' }).archiveSize, 2790537);
  assert.equal(upgradeSource({ live: true }).previous, last.previous);
  assert.equal(upgradeSource({ live: true }).receipt, 'published-upgrade-receipt.json');
  for (const live of [false, true]) {
    const source = upgradeSource({ live, zip: !live, from: '0.1.20' });
    assert.equal(source.previous, '0.1.20');
    assert.equal(source.archiveSize, 2448403);
    assert.equal(source.archiveDigest, '36b271b1a573b2566b3b401fc77173fe1fc689e3f5dcb597818d84c0909f6813');
    assert.equal(source.receipt, (live ? 'published' : 'zip') + '-upgrade-receipt-from-0.1.20.json');
    for (const from of ['0.1.4', 'latest', 'v0.1.20', '0.1.20/path', '', '0.1.20\n'])
      assert.throws(() => upgradeSource({ live, zip: !live, from }), /exact pinned version/);
  }
  assert.throws(() => upgradeSource({ from: '0.1.20' }), /exact pinned version/);
});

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
