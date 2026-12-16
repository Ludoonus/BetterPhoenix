// SPDX-License-Identifier: Apache-2.0
// Opt-in. Unlike the source check this runs third-party code. Do not invoke
// from installation, package builds, regular tests or the release workflow.
import { execFileSync } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';
import { snapshot, verifyManifest, runtimeTable, runtimeResult, pluginFilename } from './lib/community-coverage.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const research = path.join(root, 'docs', 'research');
const { values: args } = parseArgs({ options: {
  'build-dir': { type: 'string', default: path.join(root, 'build', 'desktop') },
  cache: { type: 'string', default: path.join(root, 'build', 'community') },
  record: { type: 'boolean' },
} });
const manifest = JSON.parse(await readFile(path.join(research, 'community-sources.json'), 'utf8'));
verifyManifest(manifest);
const build = path.resolve(args['build-dir']);
const cache = path.resolve(args.cache);
const exe = path.join(build, 'bd-package-tests.exe');
const rows = [], counts = {}, panels = {};
async function probe(mode, file, original) {
  const dir = await mkdtemp(path.join(build, 'runtime-'));
  try {
    await writeFile(path.join(dir, file), original, { flag: 'wx' });
    // One source and one fresh QuickJS process. No modules, app data, network
    // provider or client connection. The child returns fixed diagnostic codes.
    return JSON.parse(execFileSync(exe, [mode, file], {
      encoding: 'utf8', cwd: dir, timeout: 8000, maxBuffer: 8192, windowsHide: true,
      stdio: ['ignore', 'pipe', 'pipe'],
    }));
  } finally {
    await rm(dir, { recursive: true });
  }
}

for (const entry of manifest.sources) {
  if (entry.type !== 'plugin') continue;
  const original = await snapshot(cache, entry);
  const file = pluginFilename(entry);
  try {
    const result = await probe('--inspect-bd-runtime', file, original);
    // Configure can be available before startup, including on a plugin whose
    // start() needs a missing dependency. Never share state between these runs.
    const { panel } = await probe('--inspect-bd-settings', file, original);
    const row = runtimeResult(entry, { ...result, panel }, original.toString('utf8'));
    rows.push(row);
    counts[row.stage] = (counts[row.stage] ?? 0) + 1;
    panels[row.panel] = (panels[row.panel] ?? 0) + 1;
  } catch (error) {
    throw Error('Probe failed for store entry ' + entry.id + ' (' + (error.code ?? error.status ?? 'invalid report') + ')');
  }
}

const actual = runtimeTable(rows);
console.log('Isolated lifecycle results', counts);
console.log('Disabled plugin settings', panels);
const baseline = path.join(research, 'BETTERDISCORD_RUNTIME.tsv');
if (args.record) await writeFile(baseline, actual);
else if ((await readFile(baseline, 'utf8')).replaceAll('\r\n', '\n') !== actual)
  throw Error('Lifecycle results changed. Run with --record and review the difference.');
