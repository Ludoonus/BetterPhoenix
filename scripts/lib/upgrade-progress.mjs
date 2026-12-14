// SPDX-License-Identifier: Apache-2.0
import assert from 'node:assert/strict';
import { lstat, readFile, readdir } from 'node:fs/promises';
import path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

const detail = value => String(value ?? '').replace(/[\u0000-\u001f]+/g, ' ').slice(0, 160);
const summary = receipt => 'helper ' + receipt.helperPid + ' ' + detail(receipt.phase) + ' ' + detail(receipt.message);
const perHelper = /^apply-[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}\.json$/i;
async function readState(file) {
  const info = await lstat(file, { bigint: true }).catch(error => {
    if (error.code !== 'ENOENT') throw error;
  });
  if (!info) return;
  if (!info.isFile() || info.size > 65536n) throw Error('Invalid upgrade receipt');
  return [info.ino, info.size, info.mtimeNs].join('/');
}

async function diagnostics(updates, parentPid, installRoot) {
  // Bootstrap and detached runner can report the same phase. Look at their
  // separate records on failure only. These never establish installation proof.
  const notes = [];
  const entries = await readdir(updates, { withFileTypes: true });
  for (const entry of entries.filter(e => e.isFile() && perHelper.test(e.name)).slice(0, 8)) {
    const file = path.join(updates, entry.name);
    try {
      if (!await readState(file)) continue;
      const receipt = JSON.parse(await readFile(file, 'utf8'));
      if (receipt.parentPid === parentPid && receipt.installRoot === installRoot)
        notes.push(summary(receipt));
    } catch { notes.push('unreadable helper receipt'); }
  }
  return notes.slice(-3);
}

export async function waitForUpgrade(updates, parentPid, installRoot, wait = delay) {
  const file = path.join(updates, 'apply-last.json');
  const observedPhases = [], transitions = [];
  let last, seen;
  const started = performance.now();
  for (let i = 0; i < 450; i++) {
    // Old helpers replace this file in one attempt. Avoid repeatedly opening
    // it while they are writing and skip unchanged records during long waits.
    const state = await readState(file);
    if (state && state !== seen && (state === last || i === 449)) {
      const receipt = JSON.parse(await readFile(file, 'utf8'));
      assert.equal(receipt.parentPid, parentPid);
      assert.equal(receipt.installRoot, installRoot);
      if (observedPhases.at(-1) !== receipt.phase) observedPhases.push(receipt.phase);
      transitions.push({ elapsedMs: Math.round(performance.now() - started),
        helperPid: receipt.helperPid, phase: receipt.phase, message: detail(receipt.message) });
      if (receipt.phase === 'complete') return { receipt, observedPhases, transitions };
      if (!['verifying', 'preparing', 'applying', 'starting', 'installed'].includes(receipt.phase))
        throw Error(summary(receipt));
      seen = state;
    }
    last = state;
    await wait(100);
  }
  const progress = observedPhases.length ? observedPhases.join(' → ') : 'no receipt written';
  const notes = await diagnostics(updates, parentPid, installRoot).catch(() => ['helper diagnostics unavailable']);
  if (!notes.length && transitions.length) notes.push(summary(transitions.at(-1)));
  throw Error(['The published updater did not complete within 45 seconds (' + progress + ').', ...notes].join(' | '));
}
