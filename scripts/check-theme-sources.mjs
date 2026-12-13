// SPDX-License-Identifier: Apache-2.0
// Optional maintainer check. --wallpapers also reads seven pinned CSS dependencies.
// Never follow URLs in a stylesheet or count a parsed palette as visual parity.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { mkdtemp, readFile, realpath, rm, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { zip } from './lib/plugin-zip-fixtures.mjs';
import { compileFile, compilerOptions } from './lib/theme-compiler.mjs';

const sources = [
  {
    name: 'ClearVision',
    url: 'https://raw.githubusercontent.com/ClearVision/ClearVision-v7/81822515a91db4b821e2573f635e80fec3e763a0/ClearVision-v7-BetterDiscord.theme.css',
    hash: '6d9970c318c8aa457cf082d2737c174459bf49e2921f7d35cadad4476e531204',
    accent: '#2780e6', text: '#d8d8db', muted: '#aeaeb4'
  },
  {
    name: 'Frosted Glass',
    url: 'https://raw.githubusercontent.com/DiscordStyles/FrostedGlass/c87ce3498268bdb3757f20858365c1f4f505cec3/dist/FrostedGlass.theme.css',
    hash: 'a5abb873fb6148902df48ef6db4693a3be6003d08c0194dc22952ac0b311d3f4',
    wallpaper: {
      expected: 'https://i.imgur.com/kYW2H5C.jpg\ncover 0.5 0.5 5',
      sheets: [
        ['FrostedGlass-link.css', 'https://discordstyles.github.io/FrostedGlass/dist/FrostedGlass.css',
          '8f27d075733e49d4dcee9cb482415b4b9e3d4d3a3dde2f0c9002a37e0fb2e0e5'],
        ['FrostedGlass.css', 'https://discordstyles.github.io/FrostedGlass/FrostedGlass.css',
          '1f71e32bb1c211e2602e394378a4559def8c810e4a050c5e05141e163d594056'],
        ['user-tags.css', 'https://monstrousdev.github.io/themes/addons/user-tags.css',
          '7de41181e0c7719075c162cc5d4dbd6edfcd2d80f999044b7c81836e9825b067'],
        ['windows-titlebar.css', 'https://gibbu.github.io/BetterDiscord-Themes/addons/windows-titlebar.css',
          '25d548fa2126db00ed12a9ae22405c9233de5f4d4e0c223178d1cb86cc35ea69'],
        ['nested-donator-tags.css', 'https://monstrousdev.github.io/themes/addons/donator-tags.css',
          'fd8d51e24594565610e1b985f8374946bb88081bf1f4325ba30a6eb57fafdda4'],
        ['nested-tag-animations.css', 'https://monstrousdev.github.io/themes/addons/tag-animations.css',
          'c1358d9fbc9a96ab94014829234a8b927b540812ec629119bbf1b81004ec6a2a'],
        ['nested-windows-titlebar.css', 'https://discordstyles.github.io/Addons/windows-titlebar.css',
          '27af7300d7be65370143b692d191fec0e870df7a667326934d45f2dcd41dbe02']
      ]
    }
  },
  {
    name: 'midnight',
    url: 'https://raw.githubusercontent.com/refact0r/midnight-discord/fe87a21144207852cdfe382af32bdf05eda1cfb8/themes/midnight.theme.css',
    hash: '70981accbba0a5c737b75c0ea277944c5d383b19eb98c62ce372bf5b49892756',
    accent: '#58bed5'
  }
];

async function download(url) {
  const response = await fetch(url, { redirect: 'error', signal: AbortSignal.timeout(15000) });
  if (!response.ok) throw Error(url + ' returned ' + response.status);
  let size = 0;
  const chunks = [];
  for await (const chunk of response.body) {
    size += chunk.length;
    if (size > 65536) throw Error('Unexpected theme size');
    chunks.push(chunk);
  }
  return Buffer.concat(chunks);
}

const args = process.argv.slice(2);
const compiler = compilerOptions(args);
const wallpapers = args[0] === '--wallpapers';
if (wallpapers) args.shift();
const preview = args[0] === '--zip-preview';
if (preview) args.shift();
if (args.length !== 1 || (args[0].startsWith('-') && args[0] !== '--download'))
  throw Error('Usage: node scripts/check-theme-sources.mjs [--build-dir DIR] [--wallpapers] [--zip-preview] (--download | SOURCE_DIR)');
const build = await realpath(path.dirname(compiler));
const folder = await mkdtemp(path.join(build, 'pinned-themes-'));
try {
  for (const { name, url, hash, accent, text, muted, wallpaper } of sources) {
    const file = path.basename(new URL(url).pathname);
    const bytes = args[0] === '--download' ? await download(url) : await readFile(path.join(args[0], file));
    assert.equal(createHash('sha256').update(bytes).digest('hex'), hash, name + ' source mismatch');
    const input = path.join(folder, file);
    await writeFile(input, bytes, { flag: 'wx' });
    if (preview) {
      const sandbox = await mkdtemp(path.join(folder, 'pinned-themes-'));
      const archive = zip([['source/' + file, bytes]]);
      await writeFile(path.join(sandbox, 'Original.zip'), archive, { flag: 'wx' });
      await writeFile(path.join(sandbox, 'Original.theme.css'), bytes, { flag: 'wx' });
      const result = spawnSync(path.join(build, 'desktop-ui-tests.exe'),
        [path.join(build, 'dist', 'betterphoenix.exe'), '--theme-zip'],
        { cwd: sandbox, encoding: 'utf8', windowsHide: true, timeout: 30000 });
      if (result.error) throw result.error;
      assert.equal(result.status, 0, result.stderr + result.stdout);
      assert.match(result.stdout, /PASS original theme ZIP preview matched source/);
      assert.deepEqual(await readFile(path.join(sandbox, 'Original.zip')), archive);
      console.log(name + ' | native ZIP preview matched the full entry stylesheet');
    }
    if (wallpapers && wallpaper) {
      const options = ['--wallpaper', input];
      for (const [filename, address, expectedHash] of wallpaper.sheets) {
        const snapshot = args[0] === '--download' ? await download(address) : await readFile(path.join(args[0], filename));
        assert.equal(createHash('sha256').update(snapshot).digest('hex'), expectedHash, filename + ' snapshot mismatch');
        const local = path.join(folder, filename);
        await writeFile(local, snapshot, { flag: 'wx' });
        options.push(address, local);
      }
      const result = spawnSync(compiler, options, { encoding: 'utf8', windowsHide: true, timeout: 10000 });
      if (result.error) throw result.error;
      assert.equal(result.status, 0, result.stderr);
      assert.equal(result.stdout.trim().replaceAll('\r\n', '\n'), wallpaper.expected);
      console.log(name + ' | wallpaper URL, framing and blur verified from pinned CSS | no image downloaded');
    }
    if (!accent) {
      assert.throws(() => compileFile(compiler, input), /No local styles found.*Remote and conditional imports are skipped/);
      console.log(name + ' | no native palette | remote imports skipped');
      continue;
    }
    const { theme, summary } = compileFile(compiler, input);
    assert.equal(theme.colors.accent, accent, name + ' accent');
    if (text) {
      assert.equal(theme.colors.text, text, name + ' normal text');
      assert.equal(theme.colors.muted, muted, name + ' muted text');
    }
    assert.ok(summary.startsWith((text ? '3' : '1') + '/8 colors,'));
    assert.match(summary, /skipped @import/);
    console.log(name + ' | accent ' + accent + ' | ' + summary);
  }
} finally {
  await rm(folder, { recursive: true, force: true });
}
