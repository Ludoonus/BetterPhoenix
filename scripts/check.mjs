import { readFile, readdir } from 'node:fs/promises';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
const root = fileURLToPath(new URL('../', import.meta.url));
const manifest = JSON.parse(await readFile(path.join(root, 'package.json'), 'utf8'));
const suites = new Set(manifest.scripts.test.split(/\s+/));
let count = 0;
async function checkDirectory(directory) {
  for (const entry of await readdir(path.join(root, directory), { withFileTypes: true })) {
    if (entry.isSymbolicLink()) continue;
    const filename = path.join(directory, entry.name);
    if (entry.isDirectory()) { await checkDirectory(filename); continue; }
    if (!entry.name.endsWith('.mjs')) continue;
    // Keep the explicit test list scoped to source files, including on Windows.
    if (entry.name.endsWith('.test.mjs') && !suites.has(filename.split(path.sep).join('/')))
      throw Error('Add ' + filename + ' to the test script in package.json.');
    const result = spawnSync(process.execPath, ['--check', path.join(root, filename)], { stdio: 'inherit', windowsHide: true });
    if (result.error) throw result.error;
    if (result.status !== 0) process.exit(result.status ?? 1);
    count++;
  }
}
for (const directory of ['src', 'scripts', 'studio', 'tests']) await checkDirectory(directory);
console.log(`Syntax checked ${count} JavaScript modules.`);
