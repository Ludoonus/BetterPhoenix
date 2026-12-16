// SPDX-License-Identifier: Apache-2.0
// The Windows probe samples one group at a time. Never add independent
// medians or align wall-clock timestamps from different application runs.
const columns = [
  'index', 'elapsedUs', 'spanUs', 'role', 'pid', 'cpu100ns', 'privateBytes', 'workingSetBytes',
  'handles', 'readBytes', 'writeBytes', 'writeOps', 'cycles', 'gdiObjects', 'userObjects',
  'gpuDedicatedBytes', 'gpuSharedBytes'
];
export const header = columns.join(',');
const cumulative = ['cpu100ns', 'readBytes', 'writeBytes', 'writeOps', 'cycles'];
const optional = new Set(['gpuDedicatedBytes', 'gpuSharedBytes']);
const resources = ['privateBytes', 'workingSetBytes', 'handles', 'gdiObjects', 'userObjects', ...optional];

function number(value, key) {
  if (optional.has(key) && value === '-1') return null;
  const parsed = Number(value);
  if (!/^(?:0|[1-9]\d*)$/.test(value) || !Number.isSafeInteger(parsed))
    throw Error('Invalid counter for ' + key);
  return parsed;
}

// Settings is the cost of keeping the tray host available with no renderer
// or plugin workers. A manager-only diagnostic isn't a whole-client pair.
export function matchesIdleWorkload(workload, targets) {
  const roles = targets.map(t => t.role).join();
  switch (workload) {
    case 'observe': return true;
    case 'stock':
    case 'theme': return roles === 'client';
    case 'settings': return roles === 'client,manager';
    case 'plugins': return /^client,(manager,)?worker(,worker)*$/.test(roles);
    case 'manager': return roles === 'manager';
    default: return false;
  }
}

export function validateTargets(targets) {
  if (!Array.isArray(targets) || !targets.length || targets.length > 32) throw Error('Select one to 32 processes.');
  const ids = new Set(), single = new Set();
  for (const { role, pid } of targets) {
    if (!['client', 'manager', 'worker'].includes(role) || (role !== 'worker' && single.has(role)))
      throw Error('Choose at most one client and one manager.');
    if (!Number.isInteger(pid) || pid < 1 || pid > 0xffffffff || ids.has(pid))
      throw Error('Use distinct, positive Windows process IDs.');
    single.add(role);
    ids.add(pid);
  }
}

function median(values) {
  const sorted = [...values].sort((a, b) => a - b), mid = Math.floor(sorted.length / 2);
  return sorted.length % 2 ? sorted[mid] : (sorted[mid - 1] + sorted[mid]) / 2;
}

function summarize(rows, durationUs) {
  const end = rows.at(-1), result = { cpuPercentOneCore: 10 * end.cpu100ns / durationUs };
  for (const key of cumulative) result[key] = end[key];
  for (const key of resources) {
    const values = rows.map(row => row[key]);
    result[key] = values.includes(null) ? null : {
      first: values[0], median: median(values), last: values.at(-1), peak: Math.max(...values)
    };
  }
  return result;
}

function total(rows) {
  const result = {};
  for (const key of [...cumulative, ...resources]) {
    const values = rows.map(row => row[key]);
    if (values.includes(null)) { result[key] = null; continue; }
    const sum = values.reduce((n, v) => n + v, 0);
    if (!Number.isSafeInteger(sum)) throw Error('Combined counter out of range for ' + key);
    result[key] = sum;
  }
  return result;
}

export function summarizeIdle(csv, targets, seconds) {
  validateTargets(targets);
  if (!Number.isInteger(seconds) || seconds < 1 || seconds > 3600) throw Error('Invalid sample duration.');
  const lines = csv.trimEnd().split(/\r?\n/);
  if (lines[0] !== header) throw Error('Unexpected counter header.');
  if (lines.length !== 1 + targets.length * (seconds + 1)) throw Error('Incomplete group or sample period.');
  const groups = targets.map(() => []), combined = [], times = [];
  let cursor = 1, maxSpanUs = 0, maxScheduleErrorUs = 0;
  for (let index = 0; index <= seconds; index++) {
    const records = targets.map(({ role, pid }, member) => {
      const fields = lines[cursor++].split(',');
      if (fields.length !== columns.length) throw Error('Incomplete counter row.');
      const row = {};
      for (const [i, key] of columns.entries()) row[key] = key === 'role' ? fields[i] : number(fields[i], key);
      if (row.index !== index || row.role !== role || row.pid !== pid)
        throw Error('Process or sample changed during capture.');
      const previous = groups[member].at(-1);
      for (const key of cumulative) {
        if (previous ? row[key] < previous[key] : row[key] !== 0) throw Error('Invalid counter baseline or reset for ' + key);
      }
      groups[member].push(row);
      return row;
    });
    const { elapsedUs, spanUs } = records[0];
    if (records.some(r => r.elapsedUs !== elapsedUs || r.spanUs !== spanUs) ||
        (index && elapsedUs <= times.at(-1))) throw Error('Unsynchronized or nonmonotonic sample.');
    maxSpanUs = Math.max(maxSpanUs, spanUs);
    maxScheduleErrorUs = Math.max(maxScheduleErrorUs, Math.abs(elapsedUs - index * 1e6));
    times.push(elapsedUs);
    combined.push(total(records));
  }
  const durationUs = times.at(-1) - times[0];
  return {
    durationUs, samples: times.length, maxSpanUs, maxScheduleErrorUs,
    processes: targets.map(({ pid, role }, i) => ({ pid, role, ...summarize(groups[i], durationUs) })),
    combined: summarize(combined, durationUs)
  };
}
