// SPDX-License-Identifier: Apache-2.0
import { sha256 } from './release.mjs';
import { summarizeIdle } from './idle-metrics.mjs';

const metrics = {
  cpuPercentagePoints: s => s.cpuPercentOneCore,
  privateMiB: s => s.privateBytes.median / 1048576,
  workingSetMiB: s => s.workingSetBytes.median / 1048576,
  handles: s => s.handles.median,
  processWriteBytes: s => s.writeBytes,
  gpuDedicatedMiB: s => s.gpuDedicatedBytes && s.gpuDedicatedBytes.median / 1048576,
  gpuSharedMiB: s => s.gpuSharedBytes && s.gpuSharedBytes.median / 1048576
};
function distribution(values) {
  if (values.some(v => !Number.isFinite(v))) return null;
  const sorted = [...values].sort((a, b) => a - b);
  return { min: sorted[0], median: sorted[2], max: sorted[4] };
}

// Compare only like-for-like, consecutive stock/modified pairs. Metadata
// describes the operator's setup. It cannot prove a given renderer was loaded.
export function compareIdle(observations) {
  if (observations.length !== 10) throw Error('Supply five alternating pairs of stock and modified observations.');
  const first = observations[0].receipt, variant = observations[1].receipt;
  if (!['theme', 'plugins'].includes(variant.workload) || !first.fixture || first.fixture === 'unspecified' ||
      !Number.isInteger(first.warmup) || first.warmup < 60 || first.seconds < 300)
    throw Error('Choose a named fixture, warm up for at least 60 seconds and sample for at least 300 seconds.');
  const expected = ['fixture', 'platform', 'architecture', 'probeSha256', 'seconds', 'warmup'];
  let last = 0;
  const runs = observations.map(({ receipt, csv }, i) => {
    if (receipt.schema !== 1 || expected.some(key => !receipt[key] || receipt[key] !== first[key]))
      throw Error('Cannot mix fixture, machine, build tools or observation lengths.');
    const baseline = i % 2 === 0;
    const roles = receipt.targets.map(t => t.role).join();
    if (receipt.workload !== (baseline ? 'stock' : variant.workload) ||
        ((baseline || variant.workload === 'theme') ? roles !== 'client' :
          !/^client,(manager,)?worker(,worker)*$/.test(roles) || roles !== variant.targets.map(t => t.role).join()))
      throw Error('Expected alternating stock and modified observations with consistent process roles.');
    const begin = Date.parse(receipt.started), end = Date.parse(receipt.finished);
    if (!(begin >= last && end > begin)) throw Error('Runs overlap or are out of order.');
    last = end;
    if (sha256(csv) !== receipt.csvSha256) throw Error('The recorded CSV hash does not match the file.');
    const s = summarizeIdle(csv, receipt.targets, receipt.seconds);
    // One missing second invalidates pairing even if a delayed probe caught up later.
    if (s.maxScheduleErrorUs >= 1000000 || s.maxSpanUs >= 1000000)
      throw Error('One or more sample windows were missed.');
    return s;
  });
  const pairs = [];
  for (let i = 0; i < runs.length; i += 2) {
    const values = {};
    for (const [key, get] of Object.entries(metrics)) {
      const a = get(runs[i].combined), b = get(runs[i + 1].combined);
      values[key] = a === null || b === null ? null : b - a;
    }
    pairs.push(values);
  }
  const deltas = Object.fromEntries(Object.keys(metrics).map(key => [key, distribution(pairs.map(row => row[key]))]));
  return { fixture: first.fixture, workload: variant.workload, pairs, deltas,
    maxScheduleErrorUs: Math.max(...runs.map(r => r.maxScheduleErrorUs)), maxSpanUs: Math.max(...runs.map(r => r.maxSpanUs)) };
}
