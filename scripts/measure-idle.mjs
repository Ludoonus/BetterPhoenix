// SPDX-License-Identifier: Apache-2.0
import { execFile } from 'node:child_process';
import { lstat, mkdtemp, readFile, realpath, writeFile } from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { parseArgs, promisify } from 'node:util';
import { outputDirectory, root, sha256 } from './lib/release.mjs';
import { summarizeIdle, validateTargets } from './lib/idle-metrics.mjs';

const { values } = parseArgs({ options: {
  'test-dir': { type: 'string', default: 'build/desktop' },
  client: { type: 'string' }, manager: { type: 'string' }, worker: { type: 'string', multiple: true },
  warmup: { type: 'string', default: '60' }, seconds: { type: 'string', default: '300' },
  workload: { type: 'string', default: 'observe' }, fixture: { type: 'string', default: 'unspecified' },
  help: { type: 'boolean', short: 'h' }
} });
if (values.help) {
  console.log('npm run perf:idle -- [--client PID] [--manager PID] [--worker PID ...] [--warmup 60] [--seconds 300]');
  console.log('Optional --test-dir build/desktop --workload stock|theme|plugins|manager|observe --fixture LABEL');
  console.log('Choose already running processes. The probe never starts or closes them.');
  process.exit(0);
}
if (process.platform !== 'win32') throw Error('Sampling requires Windows.');
function integer(value, max) {
  if (!/^(?:0|[1-9]\d*)$/.test(value) || Number(value) > max) throw Error('Invalid process ID or time interval.');
  return Number(value);
}
const targets = ['client', 'manager', 'worker'].flatMap(role =>
  [values[role] ?? []].flat().map(id => ({ role, pid: integer(id, 0xffffffff) })));
validateTargets(targets);
const warmup = integer(values.warmup, 600), seconds = integer(values.seconds, 3600);
if (!seconds) throw Error('Sample at least one second.');
const { workload, fixture } = values;
if (!/^[A-Za-z0-9][-A-Za-z0-9_.]{0,79}$/.test(fixture)) throw Error('Use a short label without spaces for the fixture.');
const roles = targets.map(t => t.role);
if (!['observe', 'stock', 'theme', 'plugins', 'manager'].includes(workload) ||
    (['stock', 'theme'].includes(workload) && roles.join() !== 'client') ||
    (workload === 'plugins' && !(roles.includes('client') && roles.includes('worker'))) ||
    (workload === 'manager' && roles.join() !== 'manager'))
  throw Error('Process roles do not match the requested workload.');
const project = await realpath(root);
const build = path.join(project, 'build');
const probe = path.resolve(project, values['test-dir'], 'manager-idle.exe');
if (!probe.startsWith(build + path.sep) || await realpath(build) !== build ||
    await realpath(probe) !== probe || !(await lstat(probe)).isFile())
  throw Error('Expected manager-idle.exe in the physical project build folder.');
const base = await outputDirectory('build/desktop/measurements');
const folder = await mkdtemp(path.join(base, 'idle-'));
const started = new Date().toISOString();
const config = { schema: 1, started, platform: os.release(), architecture: os.arch(), workload, fixture,
  warmup, seconds, targets, probeSha256: sha256(await readFile(probe)) };
const save = (name, data) => writeFile(path.join(folder, name), data, { flag: 'wx' });
const json = data => JSON.stringify(data, null, 2) + '\n';
await save('request.json', json(config));
console.log('Measuring ' + targets.length + ' processes. Results in ' + folder);
let csv = '';
try {
  const args = ['--group', String(warmup), String(seconds), ...targets.flatMap(t => ['--' + t.role, String(t.pid)])];
  const result = await promisify(execFile)(probe, args, {
    cwd: folder, windowsHide: true, timeout: (warmup + seconds + 30) * 1000, maxBuffer: 48 * 1024 * 1024,
    env: { ...process.env, TEMP: folder, TMP: folder, TMPDIR: folder }
  });
  csv = result.stdout;
  await save('samples.csv', csv);
  const summary = summarizeIdle(csv, targets, seconds);
  await save('result.json', json({ ...config, finished: new Date().toISOString(), csvSha256: sha256(csv), ...summary }));
  const rows = [...summary.processes, { role: 'combined', pid: '-', ...summary.combined }];
  const mib = metric => metric ? (metric.median / 1048576).toFixed(2) : 'unavailable';
  console.table(rows.map(row => ({
    role: row.role, pid: row.pid, cpuPercentOneCore: row.cpuPercentOneCore.toFixed(3),
    privateMiB: mib(row.privateBytes), workingSetMiB: mib(row.workingSetBytes),
    dedicatedMiB: mib(row.gpuDedicatedBytes), sharedMiB: mib(row.gpuSharedBytes),
    handles: row.handles.median, processWriteBytes: row.writeBytes
  })));
  console.log('One observation. Shared pages can be counted twice. Process I/O includes non-disk activity.');
} catch (error) {
  if (!csv && error.stdout) await save('partial.csv', error.stdout);
  const reason = (error.stderr || error.message).trim();
  await save('failure.json', json({ finished: new Date().toISOString(), reason }));
  console.error(reason);
  process.exitCode = 1;
}
