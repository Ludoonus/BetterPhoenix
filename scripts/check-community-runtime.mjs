// SPDX-License-Identifier: Apache-2.0
// Opt-in. Unlike the source check this runs third-party code. Do not invoke
// from installation, package builds, regular tests or the release workflow.
import { execFileSync } from 'node:child_process';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';
import { snapshot, verifyManifest, runtimeTable, runtimeResult, pluginFilename, switchModes, switchTable, isSwitchOutcome } from './lib/community-coverage.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const research = path.join(root, 'docs', 'research');
const { values: args } = parseArgs({ options: {
  'build-dir': { type: 'string', default: path.join(root, 'build', 'desktop') },
  cache: { type: 'string', default: path.join(root, 'build', 'community') },
  record: { type: 'boolean' },
  switches: { type: 'boolean' },
  'artwork-plugin': { type: 'string' },
  'library-menus': { type: 'boolean' },
} });
const manifest = JSON.parse(await readFile(path.join(research, 'community-sources.json'), 'utf8'));
verifyManifest(manifest);
const build = path.resolve(args['build-dir']);
const cache = path.resolve(args.cache);
const exe = path.join(build, 'bd-package-tests.exe');
const rows = [], trials = [], counts = {}, panels = {}, switches = {}, running = {};
const artwork = args['artwork-plugin'];
if (artwork !== undefined && !manifest.sources.some(item => item.type === 'plugin' && String(item.id) === artwork))
  throw Error('Choose a pinned BetterDiscord source ID for --artwork-plugin.');
async function probe(mode, file, original) {
  const dir = await mkdtemp(path.join(build, 'runtime-'));
  try {
    await writeFile(path.join(dir, file), original, { flag: 'wx' });
    if (mode === '--test-configured-switch' || mode === '--test-running-switch' ||
        mode === '--test-artwork-palette' || mode === '--inspect-bd-menus' || mode.startsWith('--test-library-'))
      await writeFile(path.join(dir, 'settings-test.flag'), '', { flag: 'wx' });
    // One source and one fresh QuickJS process. No modules, app data, network
    // provider or client connection. The child returns fixed diagnostic codes.
    const result = JSON.parse(execFileSync(exe, [mode, file], {
      encoding: 'utf8', cwd: dir, timeout: mode.startsWith('--test-library-') ? 25000 : 8000, maxBuffer: 8192, windowsHide: true,
      stdio: ['ignore', 'pipe', 'pipe'],
    }));
    if (mode === '--test-library-submit' || mode === '--test-library-editor') {
      if (result.libraryDraft !== true) throw Error('Missing original editor result.');
    } else if (mode.startsWith('--test-library-') && result.libraryMenu !== true) throw Error('Missing menu result.');
    if (mode === '--test-artwork-palette') {
      if (!result.artwork) throw Error('Missing artwork response.');
      const colors = ['first', 'second'].map(snapshot => {
        const file = path.join(dir, 'palette', snapshot + '.theme.css');
        const output = execFileSync(path.join(build, 'theme-compiler.exe'), ['--linked-palette', file], {
          encoding: 'utf8', cwd: dir, timeout: 8000, maxBuffer: 8192, windowsHide: true,
          stdio: ['ignore', 'pipe', 'pipe'],
        });
        const [count, ...slots] = output.trim().split(/\s+/);
        if (!(Number(count) >= 1 && slots.length === 8)) throw Error('No native palette.');
        return slots;
      });
      // Verify the artist's stylesheet changed a native surface from green
      // to blue, independently of the exact brightness selected by the plugin.
      if (!colors[0].slice(0, 4).some((ink, i) =>
        /^#00(?!00)[a-f0-9]{2}00$/i.test(ink) && /^#0000(?!00)[a-f0-9]{2}$/i.test(colors[1][i])))
        throw Error('Native theme colors did not follow the two local artwork samples.');
      console.log('PASS original artwork responses, native palette and cleanup', colors);
    }
    return result;
  } finally {
    await rm(dir, { recursive: true });
  }
}

// Opt-in focused verification with pinned originals. This mode never records
// partial tables or falls through into the store-wide checks.
if (args['library-menus']) {
  if (args.record || args.switches || artwork !== undefined) throw Error('Run --library-menus separately.');
  for (const [id, mode, kind] of [
    [80, '--test-library-search', 'menu'], [110, '--test-library-note', 'menu'],
    [65, '--test-library-submit', 'preview'], [111, '--test-library-editor', 'editor']
  ]) {
    const entry = manifest.sources.find(item => item.type === 'plugin' && item.id === id);
    if (!entry) throw Error('Missing original library menu fixture ' + id);
    await probe(mode, pluginFilename(entry), await snapshot(cache, entry));
    console.log('PASS original BetterDiscord library ' + kind, id, 'keyboard, action and teardown');
  }
} else {
  for (const entry of manifest.sources) {
    if (entry.type !== 'plugin') continue;
    const original = await snapshot(cache, entry);
    const file = pluginFilename(entry);
    try {
      const result = await probe('--inspect-bd-runtime', file, original);
      if (result.stage === 'draft') {
        const targets = ['text', 'user', 'emoji', 'server', 'channel', 'image', 'link', 'role', 'editor'];
        const { examples } = await probe('--inspect-bd-menus', file, original);
        if (!Number.isInteger(examples) || examples < 0 || examples >= 2 ** targets.length)
          throw Error('Invalid menu evidence.');
        if (!examples) result.stage = 'registered';
        console.log('Draft examples', entry.id, targets.filter((_, i) => examples & (1 << i)).join(',') || 'none');
      }
      // Configure can be available before startup, including on a plugin whose
      // start() needs a missing dependency. Never share state between these runs.
      const { panel } = await probe('--inspect-bd-settings', file, original);
      const row = runtimeResult(entry, { ...result, panel }, original.toString('utf8'));
      const modes = switchModes(row);
      if (args.switches && modes.length) {
        const result = { id: entry.id, name: entry.name, sha256: entry.sha256 };
        for (const mode of modes) {
          const command = mode === 'running' ? '--test-running-switch' : '--test-configured-switch';
          const outcomes = mode === 'running' ? running : switches;
          const trial = await probe(command, file, original);
          result[mode] = trial.switch;
          if (!isSwitchOutcome(trial.switch)) throw Error('Unknown switch result.');
          outcomes[trial.switch] = (outcomes[trial.switch] ?? 0) + 1;
          if (!['persisted', 'no-switch'].includes(trial.switch))
            console.log('Check switch for store entry', entry.id, mode, trial.switch,
              ...(trial.stage ? ['pass', trial.pass, trial.stage] : []));
        }
        trials.push(result);
      }
      if (String(entry.id) === artwork) await probe('--test-artwork-palette', file, original);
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
  if (args.switches) {
    console.log('Switch trials while disabled', switches);
    console.log('Switch trials while running', running);
  }
  const baseline = path.join(research, 'BETTERDISCORD_RUNTIME.tsv');
  if (args.record) await writeFile(baseline, actual);
  else if ((await readFile(baseline, 'utf8')).replaceAll('\r\n', '\n') !== actual)
    throw Error('Lifecycle results changed. Run with --record and review the difference.');
  if (args.switches) {
    const details = path.join(research, 'BETTERDISCORD_SETTINGS.tsv');
    const report = switchTable(trials);
    if (args.record) await writeFile(details, report);
    else if ((await readFile(details, 'utf8')).replaceAll('\r\n', '\n') !== report)
      throw Error('Settings interactions changed. Run with --switches --record and review the difference.');
  }
}
