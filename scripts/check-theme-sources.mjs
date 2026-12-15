// SPDX-License-Identifier: Apache-2.0
// Optional maintainer check. --linked-palettes reads eleven pinned dependencies.
// --wallpapers alone reads just the seven involved in the image case.
// Never follow URLs in a stylesheet or count a parsed palette as visual parity.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { copyFile, mkdtemp, readFile, realpath, rm, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { zip } from './lib/plugin-zip-fixtures.mjs';
import { compileFile, compilerOptions } from './lib/theme-compiler.mjs';

const sources = [
  {
    name: 'ClearVision',
    filterList: 'Saturation 100%',
    ink: '.outerRadioBase_oJuRbG{stroke:var(--icon-strong);stroke-width:4;}',
    switches: ['80848e ffffff 80848e 242429', '5865f2 ffffff 5865f2 242429'],
    typography: ['font-family:var(--main-font);', '--font-primary:var(--main-font);'],
    hover: '0e0e0f 1db954 1db954 f2f3f5',
    url: 'https://raw.githubusercontent.com/ClearVision/ClearVision-v7/81822515a91db4b821e2573f635e80fec3e763a0/ClearVision-v7-BetterDiscord.theme.css',
    hash: '6d9970c318c8aa457cf082d2737c174459bf49e2921f7d35cadad4476e531204',
    expectedPalette: '6 #151216 #1d1820 #161217 #131014 #2780e6 #443449 #d8d8db #aeaeb4',
    overWallpaper: '6 #151216 #1d182000 #00000066 #00000099 #2780e6 #443449 #d8d8db #aeaeb4',
    sheets: [
      ['clear-main.css', 'https://clearvision.github.io/ClearVision-v7/main.css',
        'f78c589285182cf5c77bb78bf4da967cedfeddffe26a569368912739476df3b5'],
      ['clear-betterdiscord.css', 'https://clearvision.github.io/ClearVision-v7/betterdiscord.css',
        '0b6569a00fc8cbc2618962322410721b75b84682d5ff8acd6de765e7d49eb688']
    ],
    accent: '#2780e6', text: '#d8d8db', muted: '#aeaeb4'
  },
  {
    name: 'Frosted Glass',
    filterList: 'Blur 5 px',
    hint: ['18181c', 'ffffff'],
    ink: 'polyline{stroke:rgb(var(--gradient-primary));}',
    switches: ['80848e ffffff 80848e 000000', '5865f2 ffffff 5865f2 000000'],
    typography: ['font-family:var(--font, "gg sans"), "gg sans";', "--font:'Whitney';"],
    hover: '000000 454eb5 5b41b6 ffffff',
    url: 'https://raw.githubusercontent.com/DiscordStyles/FrostedGlass/c87ce3498268bdb3757f20858365c1f4f505cec3/dist/FrostedGlass.theme.css',
    hash: 'a5abb873fb6148902df48ef6db4693a3be6003d08c0194dc22952ac0b311d3f4',
    wallpaper: 'https://i.imgur.com/kYW2H5C.jpg\ncover 0.5 0.5 5',
    expectedPalette: '8 #151216 #141116 #241e27 #302733 #5346b6 #ffffff1a #ffffff #aaaaaa',
    overWallpaper: '8 #15121600 #0000004d #241e2700 #30273300 #5346b6 #ffffff1a #ffffff #aaaaaa',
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
        '27af7300d7be65370143b692d191fec0e870df7a667326934d45f2dcd41dbe02'],
      ['nested-compact-title-bar.css', 'https://chloecinders.github.io/visual-refresh-compact-title-bar/desktop.css',
        'd24105df5f4045ba1a1b32ccc26e3a809c3009a98d7c94573b22c0216f74d983']
    ]
  },
  {
    name: 'midnight',
    hint: ['1c1f26', '8592ad'],
    // The track, thumb and mark use the theme's 200 ms ease curve.
    motion: ['2b303b 8592ad', '366373 586072', '4195aa 2c3039', '46aec5 16181d'],
    ink: '.vc-switch-container .vc-switch-slider > svg > path{fill:var(--bg-1)!important;transition:fill 0.2s ease;}',
    switches: ['2b303b 8592ad 2b303b 16181d', '46aec5 16181d 46aec5 16181d'],
    typography: ["--font-primary:var(--font), 'gg sans', 'Noto Sans', 'Helvetica Neue', Helvetica, Arial, sans-serif;"],
    hover: '16181d 46aec5 46aec5 8592ad',
    url: 'https://raw.githubusercontent.com/refact0r/midnight-discord/fe87a21144207852cdfe382af32bdf05eda1cfb8/themes/midnight.theme.css',
    hash: '70981accbba0a5c737b75c0ea277944c5d383b19eb98c62ce372bf5b49892756',
    expectedPalette: '8 #16181d #16181d #1c1f26 #1c1f26 #46aec5 #53607933 #8592ad #363d49',
    overWallpaper: '8 #16181d #16181d #1c1f26 #1c1f26 #46aec5 #53607933 #8592ad #363d49',
    standalone: 'midnight.css',
    sheets: [
      ['midnight.css', 'https://refact0r.github.io/midnight-discord/build/midnight.css',
        '2acac37c71ec7cfd8044c57705d87cad77dffbefed42bb3131d563f7602d6592']
    ],
    accent: '#58bed5'
  }
];

async function download(url, limit = 65536) {
  const response = await fetch(url, { redirect: 'error', signal: AbortSignal.timeout(15000) });
  if (!response.ok) throw Error(url + ' returned ' + response.status);
  let size = 0;
  const chunks = [];
  for await (const chunk of response.body) {
    size += chunk.length;
    if (size > limit) throw Error('Unexpected theme size');
    chunks.push(chunk);
  }
  return Buffer.concat(chunks);
}

// Check the frozen component with real Windows media events from the
// probe's own muted player. The pinned CSS is data, never executable code.
async function checkPlayer(build, folder, name, css, expected, hint) {
  const frames = await mkdtemp(path.join(folder, 'player-'));
  const sheet = path.join(frames, 'panel.css');
  await writeFile(sheet, css, { flag: 'wx' });
  const player = path.join(import.meta.dirname, '../plugins/spotify-controls-js/bundle/spotify-controls-js-bundle.js');
  const result = spawnSync(path.join(build, 'music-tests.exe'),
    ['--live', player, '--capture-style', sheet, frames],
    { cwd: frames, encoding: 'utf8', windowsHide: true, timeout: 30000 });
  if (result.error) throw result.error;
  assert.equal(result.status, 0, name + '\n' + result.stderr + result.stdout);
  assert.match(result.stdout, /PASS original theme hover and reset at 01:30 of 02:00/);
  assert.match(result.stdout, /PASS music-live original-component owned-silent-session/);
  assert.ok(result.stdout.includes('PASS formatted range hover follows original component, no seek or panel uploads, CSS reset and leave'));
  const hints = Array.from(result.stdout.matchAll(/Range preview background=([a-f0-9]{6}) text=([a-f0-9]{6})/g), m => m.slice(1));
  assert.equal(hints.length, 4, name + ' missing range label samples');
  assert.deepEqual(hints[1], hints[3], name + ' did not restore the label');
  const palette = [['000000', 'ffff00'], ['18181c', 'f9f9fb'], hint ?? ['18181c', 'f9f9fb']];
  for (const [index, [background, text]] of palette.entries()) {
    const [bg, ink] = hints[index];
    assert.equal(bg, background, name + ' range label background');
    // Read the most opaque glyph sample. Antialiasing can change its exact ink.
    for (const i of [0, 2, 4])
      assert.ok(Math.abs(parseInt(ink.slice(i, i + 2), 16) - parseInt(text.slice(i, i + 2), 16)) <= 8,
        name + ' range label text ' + ink + ' differs from ' + text);
  }
  console.log(name + ' | range preview | ' + hints[2].join(' ') + ' | formatter, pixels and reset verified');
  const samples = result.stdout.match(/Hover samples background=([a-f0-9]{6}) track=([a-f0-9]{6}),([a-f0-9]{6}) thumb=([a-f0-9]{6})/);
  assert.ok(samples, name + ' missing hover samples');
  const colors = samples.slice(1).join(' ');
  assert.equal(colors, expected, name + ' changed the background, track or thumb');
  for (const state of ['', '-hover']) {
    const [base, themed, reset] = await Promise.all(['original', 'theme', 'cleared'].map(part =>
      readFile(path.join(frames, part + state + '.png'))));
    assert.ok(base.length > 0 && themed.length > 0 && !base.equals(themed) && base.equals(reset),
      name + ' missing original, theme or reset pixels ' + state);
    retain('player', name, state, themed);
  }
  console.log(name + ' | native player at 01:30 | ' + colors + ' | hover and reset verified');
}

// The native reader validates the original archive digest before loading
// settings. No desktop or user-owned window is captured.
async function checkSettings(build, folder, name, css, archive, expected, motion) {
  const frames = await mkdtemp(path.join(folder, 'settings-'));
  await writeFile(path.join(frames, 'panel.css'), css, { flag: 'wx' });
  await copyFile(archive, path.join(frames, 'Vencord.zip'));
  const result = spawnSync(path.join(build, 'bd-package-tests.exe'), ['--test-themed-settings'],
    { cwd: frames, encoding: 'utf8', windowsHide: true, timeout: 30000 });
  if (result.error) throw result.error;
  assert.equal(result.status, 0, name + '\n' + result.stderr + result.stdout);
  assert.match(result.stdout, /PASS original repository settings switch toggled with both theme resets/);
  assert.match(result.stdout, /PASS original switch intermediate uploads, idle retirement and reduced motion/);
  const slides = result.stdout.split(/\r?\n/).filter(s => s.startsWith('slide '));
  assert.equal(slides.length, 4, name + ' missing native switch frames');
  for (const [i, ms] of [0,50,100,200].entries()) {
    const [track,thumb] = (motion?.[i] ?? expected[1]).split(' ');
    // Five positions across the moving disc and one glyph interior point.
    const sample = i===0 ? [track,thumb,thumb,track,track] :
      i===1 ? [track,track,thumb,thumb,track] : [track,track,track,thumb,thumb];
    assert.equal(slides[i], ['slide',ms,...sample,'mark',track].join(' '),
      name + ' changed the original switch at ' + ms + ' ms');
  }
  for (const [index, state] of ['unchecked', 'checked'].entries()) {
    const line = result.stdout.split(/\r?\n/).find(s => s.startsWith('switch ' + state + ' '));
    const sample = line?.match(/track=([a-f0-9]{6}) thumb=([a-f0-9]{6}) mark=([a-f0-9]{6}) corner=([a-f0-9]{6})$/);
    assert.ok(sample, name + ' missing switch samples for ' + state);
    assert.equal(sample.slice(1).join(' '), expected[index], name + ' changed switch pixels for ' + state);
    const [base, themed, reset] = await Promise.all(['plain', 'theme', 'reset'].map(part =>
      readFile(path.join(frames, 'vencord-views', state + '-' + part + '.png'))));
    assert.ok(base.length && themed.length && !themed.equals(base) && base.equals(reset), name + ' failed to restore the ' + state + ' frame');
    retain('settings', name, '-' + state, themed);
  }
  console.log(name + ' | original settings | switch movement, color, glyph, idle, reduced motion, click and both resets verified');
}

const args = process.argv.slice(2);
const compiler = compilerOptions(args);
const wallpapers = args[0] === '--wallpapers';
if (wallpapers) args.shift();
const linked = args[0] === '--linked-palettes';
if (linked) args.shift();
const measure = args[0] === '--benchmark';
if (measure) {
  if (!linked) throw Error('--benchmark requires --linked-palettes.');
  args.shift();
}
const preview = args[0] === '--zip-preview';
if (preview) args.shift();
const liveUrls = preview && args[0] === '--live-urls';
if (liveUrls) args.shift();
const player = args[0] === '--plugin-preview';
if (player) {
  if (!linked) throw Error('--plugin-preview requires --linked-palettes.');
  args.shift();
}
const settings = args[0] === '--settings-preview';
let repository;
if (settings) {
  if (!linked || !args[1] || args[1].startsWith('-'))
    throw Error('--settings-preview requires --linked-palettes and a pinned Vencord.zip path.');
  args.shift();
  repository = await realpath(args.shift());
}
const save = args[0] === '--save-previews';
if (save) {
  if (!player && !settings) throw Error('--save-previews requires --plugin-preview or --settings-preview.');
  args.shift();
}
const captures = new Map();
function retain(kind, name, state, image) {
  if (!save) return;
  const slug = name.toLowerCase().replaceAll(' ', '-');
  assert.match(slug, /^[a-z0-9-]+$/);
  const file = kind + '-' + slug + state + '.png';
  assert.ok(!captures.has(file), 'Duplicate preview ' + file);
  captures.set(file, image);
}
if (args.length !== 1 || (args[0].startsWith('-') && args[0] !== '--download'))
  throw Error('Usage: node scripts/check-theme-sources.mjs [--build-dir DIR] [--wallpapers] [--linked-palettes [--benchmark]] [--zip-preview [--live-urls]] [--plugin-preview] [--settings-preview Vencord.zip] [--save-previews] (--download | SOURCE_DIR)');
const build = await realpath(path.dirname(compiler));
const folder = await mkdtemp(path.join(build, 'pinned-themes-'));
try {
  for (const { name, hover, hint, typography, ink, switches, motion, url, hash, accent, text, muted, wallpaper, filterList, sheets, standalone, expectedPalette, overWallpaper } of sources) {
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
      assert.match(result.stdout, /PASS original theme preserved in the library with independent Quick CSS after restart/);
      assert.deepEqual(await readFile(path.join(sandbox, 'Original.zip')), archive);
      console.log(name + ' | native ZIP preview, original library bytes and separate Quick CSS survived restart');
      if (liveUrls) {
        const hosts = new Set([url, ...sheets.map(sheet => sheet[1])].map(value => new URL(value).hostname));
        await writeFile(path.join(sandbox, 'Entry.url.txt'), url, { flag: 'wx' });
        await writeFile(path.join(sandbox, 'Hosts.txt'), [...hosts].join('\n'), { flag: 'wx' });
        const live = spawnSync(path.join(build, 'desktop-ui-tests.exe'),
          [path.join(build, 'dist', 'betterphoenix.exe'), '--theme-url'],
          { cwd: sandbox, encoding: 'utf8', windowsHide: true, timeout: 40000 });
        if (live.error) throw live.error;
        assert.equal(live.status, 0, live.stderr + live.stdout);
        assert.match(live.stdout, /PASS native URL import exact entry/);
        assert.ok(live.stdout.includes("Approved palette " + expectedPalette), name + " live palette differs from pinned CSS");
        console.log(name + ' | ' + live.stdout.trim());
      }
    }
    if (linked || (wallpapers && (wallpaper || filterList))) {
      const pairs = [];
      for (const [filename, address, expectedHash] of sheets) {
        const snapshot = args[0] === '--download' ? await download(address, 512 * 1024) : await readFile(path.join(args[0], filename));
        assert.equal(createHash('sha256').update(snapshot).digest('hex'), expectedHash, filename + ' snapshot mismatch');
        const local = path.join(folder, filename);
        await writeFile(local, snapshot, { flag: 'wx' });
        pairs.push(address, local);
      }
      const inspect = (option, files = [input, ...pairs]) => {
        const result = spawnSync(compiler, [option, ...files], { encoding: 'utf8', windowsHide: true, timeout: option === '--benchmark-linked' ? 120000 : 10000 });
        if (result.error) throw result.error;
        assert.equal(result.status, 0, result.stderr);
        return result.stdout.trim().replaceAll('\r\n', '\n');
      };
      if (wallpapers && filterList) {
        assert.equal(inspect('--wallpaper-filters'), filterList);
        console.log(name + ' | original wallpaper filters | ' + filterList);
      }
      if (wallpapers && wallpaper) {
        assert.equal(inspect('--wallpaper'), wallpaper);
        console.log(name + ' | wallpaper URL, framing and blur verified from pinned CSS | no image downloaded');
      }
      if (linked) {
        if (player || settings) {
          const sheet = inspect('--linked-panel');
          assert.ok(sheet.includes(ink), name + ' dropped a vector paint rule');
          for (const declaration of typography)
            assert.ok(sheet.includes(declaration), name + ' lost a font declaration ' + declaration);
          if (player) await checkPlayer(build, folder, name, sheet, hover, hint);
          if (settings) await checkSettings(build, folder, name, sheet, repository, switches, motion);
        }
        if (standalone) {
          const local = path.join(folder, standalone);
          assert.ok(pairs.includes(local), 'Check the standalone file hash before compiling');
          const defaults = inspect('--linked-palette', [local]);
          assert.equal(defaults, expectedPalette, standalone + ' lost its registered defaults');
          console.log(name + ' | standalone CSS defaults ' + defaults[0] + '/8 roles without entry overrides');
        }
        const palette = inspect('--linked-palette');
        assert.equal(palette, expectedPalette, name + ' linked palette or alpha changed');
        if (measure) console.log(name + ' | compiler | ' + inspect('--benchmark-linked'));
        const withImage = inspect('--linked-wallpaper-palette');
        assert.equal(withImage, overWallpaper, name + ' palette over a wallpaper changed');
        console.log(name + ' | linked palette ' + palette[0] + '/8 roles | border ' + palette.split(' ')[6]
          + ' | with wallpaper ' + withImage.split(' ').slice(1, 5).join(' '));
      }
    }
    if (!accent) {
      assert.throws(() => compileFile(compiler, input), /No local styles found.*Remote and conditional imports are skipped/);
      console.log(name + ' | entry alone has no native palette | remote imports skipped');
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
    console.log(name + ' | entry alone | accent ' + accent + ' | ' + summary);
  }
  if (save) {
    // Only publish the probe's own bitmaps after every source, pixel and reset check.
    assert.equal(captures.size, sources.length * (Number(player) + Number(settings)) * 2);
    const output = await mkdtemp(path.join(build, 'theme-previews-'));
    for (const [file, image] of captures) await writeFile(path.join(output, file), image, { flag: 'wx' });
    console.log('Verified previews in ' + output);
  }
} finally {
  await rm(folder, { recursive: true, force: true });
}
