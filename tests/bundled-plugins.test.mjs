// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdtemp, mkdir, realpath, rm, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { bundledPlugins } from '../scripts/lib/bundled-plugins.mjs';

test('the desktop embeds only the reviewed files of independent packages', async t => {
  const root = await realpath('.');
  const fixture = await mkdtemp(path.join(root, '.test-bundles-'));
  t.after(async () => {
    const owned = await realpath(fixture);
    assert.equal(path.dirname(owned), root);
    assert.equal(owned, fixture);
    await rm(owned, { recursive: true });
  });
  const specs = [];
  for (const folder of ['test-first', 'test-second']) {
    const dir = path.join(fixture, 'plugins', folder);
    await mkdir(path.join(dir, 'src'), { recursive: true });
    const hashes = {};
    for (const [name, text] of Object.entries({
      'plugin.json': JSON.stringify({ id: folder, runtime: 'js', entry: 'src/main.js' }),
      'src/main.js': 'console.log(' + JSON.stringify(folder) + ');\n',
      'license.txt': 'Test attribution for ' + folder
    })) {
      await writeFile(path.join(dir, name), text);
      hashes[name] = createHash('sha256').update(text).digest('hex');
    }
    await writeFile(path.join(dir, 'state.json'), '{}');
    specs.push({ folder, credit: folder + ' contributors', hashes, notice: 'license.txt' });
  }
  const result = await bundledPlugins(fixture, specs);
  assert.deepEqual(result.folders, ['test-first', 'test-second']);
  assert.equal(result.files.length, 6);
  assert.equal(result.files.some(f => f.relative.endsWith('state.json')), false);
  assert.ok(result.header.includes('test-second\\\\src\\\\main.js'));
  assert.ok(result.notices.includes('Test attribution for test-first'));
  assert.ok(result.notices.includes('Test attribution for test-second'));
  await assert.rejects(bundledPlugins(fixture, [specs[0], specs[0]]), /duplicate/);
  for (const name of ['../other.js', 'src\\other.js', '/file.js', 'CON.txt', 'src/MaIn.Js']) {
    const hashes = { ...specs[0].hashes, [name]: '0'.repeat(64) };
    await assert.rejects(bundledPlugins(fixture, [{ ...specs[0], hashes }]), /Invalid file/);
  }
  await writeFile(path.join(fixture, 'plugins/test-second/src/main.js'), 'changed');
  await assert.rejects(bundledPlugins(fixture, specs), /pinned bytes/);
});
