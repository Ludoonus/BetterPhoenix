// SPDX-License-Identifier: Apache-2.0
// Optional maintainer check. Only the three pinned entry files are read.
// Never follow URLs in a stylesheet or count a parsed palette as visual parity.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdtemp, readFile, realpath, rm, writeFile } from 'node:fs/promises';
import path from 'node:path';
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
    hash: 'a5abb873fb6148902df48ef6db4693a3be6003d08c0194dc22952ac0b311d3f4'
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
if (args.length !== 1 || (args[0].startsWith('-') && args[0] !== '--download'))
  throw Error('Usage: node scripts/check-theme-sources.mjs [--build-dir DIR] (--download | SOURCE_DIR)');
const build = await realpath(path.dirname(compiler));
const folder = await mkdtemp(path.join(build, 'pinned-themes-'));
try {
  for (const { name, url, hash, accent, text, muted } of sources) {
    const file = path.basename(new URL(url).pathname);
    const bytes = args[0] === '--download' ? await download(url) : await readFile(path.join(args[0], file));
    assert.equal(createHash('sha256').update(bytes).digest('hex'), hash, name + ' source mismatch');
    const input = path.join(folder, file);
    await writeFile(input, bytes, { flag: 'wx' });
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
