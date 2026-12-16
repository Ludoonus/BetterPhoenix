// SPDX-License-Identifier: Apache-2.0
import { execFileSync } from 'node:child_process';
import { mkdir, mkdtemp, readFile, realpath, rm, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';
import { repositoryStyles, snapshot } from './lib/community-coverage.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const { values: options } = parseArgs({ options: {
  'build-dir': { type: 'string', default: path.join(root, 'build', 'desktop') },
  cache: { type: 'string', default: path.join(root, 'build', 'community') },
  fetch: { type: 'boolean', default: false }, live: { type: 'string' }
} });
const build = await realpath(options['build-dir']);
const read = async name => JSON.parse(await readFile(path.join(root, 'docs', 'research', name), 'utf8'));
const manifest = await read('community-sources.json');
const pins = await read('repository-styles.json');
const files = repositoryStyles(manifest, pins);
if (options.live !== undefined && !pins.some(item => String(item.id) === options.live))
  throw Error('Choose an entry with verified repository CSS for the live approval test.');
const cache = path.resolve(options.cache);
if (options.fetch) await mkdir(cache, { recursive: true });
const bytes = pin => snapshot(cache, pin, options.fetch);

// Deliberately separate from the original linked-site measurements.
// No script or unreviewed nested import can participate in this run.
for (const { id, source } of pins) {
  const entry = manifest.sources.find(item => item.id === id);
  const styles = files.filter(item => item.source === source);
  const dir = await mkdtemp(path.join(build, 'repository-css-'));
  try {
    const file = path.join(dir, 'entry.theme.css');
    await writeFile(file, await bytes(entry), { flag: 'wx' });
    const saved = new Set();
    for (const { path: pathname, sha256, bytes: size } of styles) {
      if (saved.has(sha256)) continue;
      const data = await bytes({ url: 'https://raw.githubusercontent.com' + pathname, bytes: size, sha256 });
      await writeFile(path.join(dir, sha256 + '.css'), data, { flag: 'wx' });
      saved.add(sha256);
    }
    const result = JSON.parse(execFileSync(path.join(build, 'desktop-core-tests.exe'), ['--repository-css', file], {
      encoding: 'utf8', timeout: 15000, windowsHide: true, maxBuffer: 8192
    }));
    if (result.sheets !== styles.length) throw Error('Incomplete response from repository CSS verifier.');
    console.log('PASS', entry.name, result);
    if (options.live && options.live === String(id)) {
      const exe = path.join(build, 'dist', 'betterphoenix.exe');
      const test = execFileSync(path.join(build, 'desktop-ui-tests.exe'), [exe, '--repository-css'], {
        cwd: dir, encoding: 'utf8', timeout: 70000, windowsHide: true
      });
      if (!test.includes('PASS repository CSS')) throw Error('Missing repository CSS UI result.');
      console.log(test.trim());
    }
  } finally {
    const physical = await realpath(dir);
    if (physical !== dir || path.dirname(physical) !== build || !path.basename(dir).startsWith('repository-css-'))
      throw Error('Unexpected test directory.');
    await rm(physical, { recursive: true });
  }
}
