import { execFileSync } from 'node:child_process';
import { mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';
import { cacheName, importsFor, pluginRow, snapshot, table, themeRow, totals, verifyManifest } from './lib/community-coverage.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const research = path.join(root, 'docs', 'research');
const { values: args } = parseArgs({ options: {
  'build-dir': { type: 'string', default: path.join(root, 'build', 'desktop') },
  cache: { type: 'string', default: path.join(root, 'build', 'community') },
  fetch: { type: 'boolean' }, record: { type: 'boolean' },
} });
const build = path.resolve(args['build-dir']), cache = path.resolve(args.cache);
const manifest = JSON.parse(await readFile(path.join(research, 'community-sources.json'), 'utf8'));
verifyManifest(manifest);
const { sources, stylesheets } = manifest;

function run(tool, params) {
  return JSON.parse(execFileSync(path.join(build, tool + '.exe'), params, {
    encoding: 'utf8', timeout: 15000, maxBuffer: 8192, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'],
  }));
}

// Compare the offline pin list with the same leading-import reader used by
// the app. New URLs are reported for review and never fetched automatically.
function checkImports(pin) {
  const file = path.join(cache, cacheName(pin));
  const actual = run('theme-compiler', ['--imports', file, ...(pin.id ? [] : [pin.url])]);
  const expected = pin.imports.map(i => stylesheets[i].url).sort();
  if (expected.length !== actual.length || expected.some((url, i) => actual[i] !== url))
    throw Error('Review the changed CSS links for ' + cacheName(pin) + ' using theme-compiler --imports.');
}

function inspectTheme(filename, dependencies = []) {
  try {
    return run('theme-compiler', ['--coverage', filename,
      ...dependencies.flatMap(pin => [pin.url, pin.unavailable === 'missing' ? '--missing' : path.join(cache, cacheName(pin))])]);
  } catch (error) {
    if (error.status !== 1) throw error;
    const reason = error.stderr?.trim();
    if (reason === 'Missing linked stylesheet snapshot.' || reason === 'Could not find any of the requested stylesheets.') return { error: 'missing-import' };
    if (reason === 'Combined CSS exceeds 3 MiB.') return { error: 'size-limit' };
    if (/^CSS line \d+\./.test(reason)) return { error: 'parse-error' };
    throw error;
  }
}

if (args.fetch) {
  await mkdir(cache, { recursive: true });
  const queue = [...sources, ...stylesheets.filter(sheet => !sheet.unavailable)];
  const failed = [];
  await Promise.all(Array.from({ length: 4 }, async () => {
    while (queue.length) {
      const pin = queue.shift();
      try { await snapshot(cache, pin, true); } catch { failed.push(cacheName(pin)); }
    }
  }));
  if (failed.length) throw Error(failed.length + ' unavailable or changed snapshots including ' + failed.slice(0, 3).join(', '));
}

const rows = [];
const dir = await mkdtemp(path.join(build, 'community-'));
try {
  for (const pin of stylesheets) if (!pin.unavailable) {
    await snapshot(cache, pin);
    checkImports(pin);
  }
  for (const entry of sources) {
    const original = await snapshot(cache, entry);
    if (entry.type === 'plugin') {
      // The native command parses metadata and runs QuickJS in compile-only mode.
      const result = run('bd-package-tests', ['--check-bd-source', path.join(cache, cacheName(entry))]);
      rows.push(pluginRow(entry, result, original.toString('utf8')));
      continue;
    }
    const filename = path.join(dir, entry.id + '.theme.css');
    await writeFile(filename, original, { flag: 'wx' });
    checkImports(entry);
    const { sheets, unavailable, missing } = importsFor(entry, stylesheets);
    const local = inspectTheme(filename);
    const linked = sheets.length ? inspectTheme(filename, [...sheets, ...missing]) : null;
    rows.push(themeRow(entry, local, linked, unavailable));
  }
} finally { await rm(dir, { recursive: true }); }

console.log('Community source and CSS checks', totals(rows));
const actual = table(rows);
const baseline = path.join(research, 'COMMUNITY_COVERAGE.tsv');
if (args.record) await writeFile(baseline, actual);
else if ((await readFile(baseline, 'utf8')).replaceAll('\r\n', '\n') !== actual)
  throw Error('Coverage changed. Use --record and review the table diff before updating the baseline.');
