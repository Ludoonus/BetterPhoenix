// SPDX-License-Identifier: Apache-2.0
import { lstat, readFile, realpath } from 'node:fs/promises';
import path from 'node:path';
import { root } from './lib/release.mjs';
import { compareIdle } from './lib/idle-comparison.mjs';

const names = process.argv.slice(2);
if (names.length !== 10 || new Set(names).size !== 10 || !names.every(n => /^idle-[A-Za-z0-9]{6}$/.test(n)))
  throw Error('Pass ten unique idle-XXXXXX folder names in alternating stock and modified order.');
const base = path.join(await realpath(root), 'build', 'desktop', 'measurements');
async function read(name, file, max) {
  const target = path.join(base, name, file);
  const stat = await lstat(target);
  if (!stat.isFile() || stat.isSymbolicLink() || stat.size > max || (await realpath(target)) !== target)
    throw Error('Expected a local measurement file in the project build folder.');
  return readFile(target, 'utf8');
}
const observations = [];
for (const name of names) observations.push({
  receipt: JSON.parse(await read(name, 'result.json', 256 * 1024)),
  csv: await read(name, 'samples.csv', 48 * 1024 * 1024)
});
const report = compareIdle(observations);
console.log(JSON.stringify({ ...report, sources: names }, null, 2));
