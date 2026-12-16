// SPDX-License-Identifier: Apache-2.0
// Rehearse with local candidate responses or verify a published release
// through the previous manager's automatic startup check.
import assert from 'node:assert/strict';
import { waitForUpgrade } from './lib/upgrade-progress.mjs';
import { upgradeSource } from './lib/upgrade-sources.mjs';
import { bundledPlugins } from './lib/bundled-plugins.mjs';
import { execFile, spawn } from 'node:child_process';
import { mkdir, mkdtemp, readFile, readdir, realpath, rm, stat, statfs, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { parseArgs, promisify } from 'node:util';
import { distribution, outputDirectory, portableReadme, portableZip, root, sha256, verifyDistribution, writeOwned } from './lib/release.mjs';

if (process.platform !== 'win32') throw Error('The upgrade rehearsal needs a Windows desktop.');
const { values } = parseArgs({ options: {
  'test-dir': { type: 'string', default: 'build/desktop' },
  'previous-zip': { type: 'string' },
  'from-version': { type: 'string' },
  'published-dist': { type: 'string' },
  zip: { type: 'boolean' }
} });
const releases = 'https://github.com/Ludoonus/BetterPhoenix/releases';
const archiveName = 'BetterPhoenix-windows-x64.zip';
const builtins = await bundledPlugins(root);
const build = await outputDirectory(values['test-dir']);
const probe = path.join(build, 'upgrade-probe.exe');
assert.equal(await realpath(probe), probe, 'Build the desktop tests first.');
// Live mode compares the publisher's binaries with an independent download
// by the old app. A local rebuild may differ from the release runner.
const live = values['published-dist'] !== undefined;
const zipMode = live || values.zip;
const { previous, archiveSize, archiveDigest, receipt: receiptName } = upgradeSource({
  zip: values.zip, live, from: values['from-version']
});
if (live && !values['published-dist'].trim()) throw Error('Pass the extracted official ZIP folder.');
const candidate = await verifyDistribution(values['published-dist'] ?? path.join(build, 'dist'));
const base = await outputDirectory(path.join(build, 'verification'));
const space = await statfs(base);
assert.ok(space.bavail * space.bsize > candidate.total * 5 + 40 * 1024 * 1024, 'Insufficient space for upgrade test');
const work = await mkdtemp(path.join(base, 'upgrade-雪 '));
const app = path.join(work, 'BetterPhoenix');
const data = path.join(app, 'data');
const local = path.join(data, '.local');
const updates = path.join(local, 'updates');
const system = path.join(process.env.SystemRoot || 'C:\\Windows', 'System32');
const env = { ...process.env, TEMP: work, TMP: work };
const execute = promisify(execFile);
const run = (exe, args, cwd = app, timeout = 30000) =>
  execute(exe, args, { cwd, env, windowsHide: true, timeout, maxBuffer: 65536 });
const json = async file => JSON.parse(await readFile(file, 'utf8'));
const digest = async file => sha256(await readFile(file));
const write = (file, value) => writeFile(file, value, { flag: 'wx' });
const absent = async file => assert.rejects(stat(file), { code: 'ENOENT' });

async function extractPublished() {
  const zip = path.join(work, archiveName);
  if (values['previous-zip']) {
    const source = path.resolve(values['previous-zip']);
    assert.equal((await stat(source)).size, archiveSize);
    await write(zip, await readFile(source));
  } else {
    await run(path.join(system, 'curl.exe'), ['--proto', '=https', '--proto-redir', '=https', '--fail',
      '--location', '--silent', '--show-error', '--max-time', '60', '--max-filesize', String(archiveSize),
      '--output', archiveName, releases + '/download/v' + previous + '/' + archiveName], work, 65000);
  }
  assert.equal((await stat(zip)).size, archiveSize);
  assert.equal(await digest(zip), archiveDigest, 'Published archive checksum mismatch');
  const tar = path.join(system, 'tar.exe');
  // Windows tar can lose non-ASCII characters in command-line paths.
  const list = await run(tar, ['-tf', archiveName], work);
  const extras = ['betterphoenix-update.json', 'portable.flag', 'README-PORTABLE.txt'];
  assert.deepEqual(list.stdout.trim().split(/\r?\n/).sort(), [...distribution, ...extras].sort());
  await mkdir(app);
  await run(tar, ['-xf', archiveName, '-C', 'BetterPhoenix'], work);
  const manifest = await json(path.join(app, extras[0]));
  assert.equal(manifest.version, previous);
  assert.deepEqual(manifest.files.map(f => f.path).sort(), [...distribution].sort());
  for (const file of manifest.files) assert.equal(await digest(path.join(app, file.path)), file.sha256);
  await mkdir(data);
  return extras.map(name => path.join(app, name));
}

async function drivePublished(action, args) {
  const startup = live && action === 'save';
  const child = spawn(path.join(app, 'betterphoenix.exe'),
    [...(startup ? [] : ['--no-update-check']), '--quit-after-ms', startup ? '180000' : '45000', ...args],
    { cwd: app, env, stdio: 'ignore', windowsHide: false });
  const exit = new Promise((resolve, reject) => {
    child.once('error', reject);
    child.once('exit', resolve);
  });
  if (!child.pid) throw Error('Could not launch published manager: ' + await exit);
  try {
    if (startup) {
      // Do not click Check now or inject a response. No staging files
      // exist in this fresh portable profile before the manager starts.
      const pending = path.join(updates, 'pending.json');
      for (let i = 0; ; i++) {
        assert.equal(child.exitCode, null, 'Published app closed before automatic staging');
        const ready = await stat(pending).catch(error => { if (error.code !== 'ENOENT') throw error; });
        if (ready && !(await json(path.join(updates, 'settings.json'))).lastCheckFailed) break;
        if (i >= 600) {
          const report = await run(probe, ['update-status', String(child.pid)]).catch(() => null);
          throw Error('Automatic GitHub download did not stage within 150 seconds. ' +
            (report?.stdout.trim() || 'Updater status unavailable.'));
        }
        await delay(250);
      }
      const prefs = await json(path.join(updates, 'settings.json'));
      assert.ok(prefs.automatic && prefs.lastCheckUnixMs > 0 && !prefs.lastCheckFailed, 'Startup check did not complete');
      const report = await run(probe, ['update-status', String(child.pid)]);
      console.log('Published updater reported ' + report.stdout.trim());
    }
    await run(probe, [action, String(child.pid), ...(action === 'save' ? [previous] : [])]);
    const controller = new AbortController();
    try {
      const code = await Promise.race([exit, delay(15000, 'timeout', { signal: controller.signal })]);
      assert.equal(code, 0, 'Published manager failed to exit after ' + action);
    } finally { controller.abort(); }
    return child.pid;
  } finally {
    if (child.exitCode === null) await run(probe, ['close', String(child.pid)]).catch(() => {});
  }
}

// Let the previous manager compile the upstream source. Never rebuild it
// with the candidate, even when checking a published automatic upgrade.
const isolatedPlugins = ['--page', 'plugins', '--no-plugin-windows'];
async function prepareAddons() {
  const plugins = path.join(data, 'plugins');
  const script = path.join(plugins, 'WelcomeBack.plugin.js');
  const player = path.join(plugins, 'vc-SpotifyControls.vencord.js');
  await mkdir(plugins);
  await write(script, await readFile(path.join(root, 'examples/WelcomeBack.plugin.js')));
  await run(path.join(app, 'betterphoenix.exe'), [...isolatedPlugins, '--no-update-check',
    '--install-plugin', path.join(root, 'plugins/spotify-controls-js/upstream'), '--quit-after-ms', '1800']);
  const installed = await readFile(player, 'utf8');
  assert.ok(installed.includes('@betterphoenix-host 1') && installed.includes('PlayerComponent.tsx'),
    'Previous manager did not import the original Vencord plugin');
  const originals = new Map([[script, await digest(script)], [player, await digest(player)]]);
  await drivePublished('addons-before', isolatedPlugins);
  for (const [file, hash] of originals) assert.equal(await digest(file), hash, 'Plugin changed at first launch');
  return originals;
}

async function saveProfile() {
  const image = path.join(work, 'photo with spaces.bmp');
  const bmp = Buffer.alloc(54 + 8 * 4 * 3);
  bmp.write('BM');
  for (const [offset, value] of [[2, bmp.length], [10, 54], [14, 40], [18, 8], [22, 4]])
    bmp.writeUInt32LE(value, offset);
  bmp.writeUInt16LE(1, 26);
  bmp.writeUInt16LE(24, 28);
  bmp.fill(80, 54);
  await write(image, bmp);
  await drivePublished('save', ['--page', 'appearance', '--import-image', image]);
  const themeFile = path.join(local, 'theme.json');
  const theme = await json(themeFile);
  assert.equal(theme.name, 'Upgrade rehearsal');
  assert.match(theme.wallpaper.path, /^assets\/[0-9a-f]{64}\.png$/i);
  const wallpaper = path.join(local, theme.wallpaper.path);
  assert.equal(await digest(wallpaper), path.basename(wallpaper, '.png').toLowerCase());
  const config = path.join(local, 'native/config.json');
  assert.equal((await json(config)).wallpaper_file, wallpaper);
  const preferences = path.join(updates, 'settings.json');
  assert.equal((await json(preferences)).automatic, false);

  // These formats postdate the legacy v0.1.4 app. Seed them separately, including
  // a user plugin with the same ID as the incoming embedded package.
  const custom = path.join(data, 'plugins', builtins.folders[0]);
  await mkdir(custom, { recursive: true });
  const files = [
    [path.join(local, 'quick.css'), ':root { --accent: #aabbcc; }'],
    [path.join(local, 'themes.json'), JSON.stringify({ version: 1, themes: [
      { file: 'Ocean.theme.css', enabled: true, original: '/** @name Ocean */\r\n:root{--background-primary:#183449}' },
      { file: 'Ember.theme.css', enabled: false, original: "@import 'https://styles.example.org/layer.css';",
        offline: ':root{--accent:#ce925a}' }
    ] })],
    [path.join(custom, 'plugin.json'), JSON.stringify({ id: builtins.folders[0], name: 'Rehearsal plugin',
      runtime: 'js', api: 1, version: '1.0.0', entry: 'index.js', capabilities: 0 })],
    [path.join(custom, 'index.js'), `module.exports = {
      start() {
        if (localStorage.getItem("upgrade-fixture") !== "preserve me") throw Error("Settings lost");
        localStorage.setItem("upgrade-readback", "recovered");
      },
      stop() {}
    };`],
    [path.join(custom, 'state.json'), '{"enabled":false}']
  ];
  for (const [file, value] of files) {
    if (file === path.join(local, 'themes.json') && (await readdir(local)).includes('themes.json')) {
      assert.equal(await realpath(file), file);
      assert.deepEqual(await json(file), { version: 1, themes: [] });
      await writeFile(file, value);
    } else if (zipMode && file === path.join(local, 'quick.css')) {
      // Managers with the single-ZIP updater also save a blank sheet.
      assert.equal(await realpath(file), file);
      assert.equal(await readFile(file, 'utf8'), '');
      await writeFile(file, value);
    } else await write(file, value);
  }
  return [themeFile, config, wallpaper, wallpaper + '.meta.json', path.join(local, 'native/themes/betterphoenix.theme.css'),
    ...files.map(([file]) => file)];
}

async function stageLocalCandidate() {
  const tag = 'v' + candidate.version;
  await write(path.join(work, 'release.json'), JSON.stringify({
    tag_name: tag, html_url: releases + '/tag/' + tag, draft: false, prerelease: false,
    assets: candidate.files.map(({ name, bytes }) => ({
      name, size: bytes.length, browser_download_url: releases + '/download/' + tag + '/' + name
    }))
  }));
  await run(probe, ['stage', previous]);
}

async function stageZipCandidate() {
  const tag = 'v' + candidate.version;
  const file = path.join(work, 'candidate.zip');
  const zip = await readFile(path.join(build, 'releases', archiveName));
  const stage = async (bytes, hash = sha256(bytes)) => {
    const asset = { name: archiveName, size: bytes.length, digest: 'sha256:' + hash,
      browser_download_url: releases + '/download/' + tag + '/' + archiveName };
    await writeFile(file, bytes);
    await writeFile(path.join(work, 'release.json'), JSON.stringify({
      tag_name: tag, html_url: releases + '/tag/' + tag, draft: false, prerelease: false, assets: [asset]
    }));
    await run(probe, ['stage', previous]);
  };
  const reject = async (request, reason) => {
    await assert.rejects(request, error => error.code === 1 && reason.test(error.stderr));
    await absent(path.join(updates, 'pending.json'));
  };
  await reject(stage(zip, ''), /SHA-256/);
  await reject(stage(zip, '0'.repeat(64)), /SHA-256/);
  await reject(stage(portableZip(candidate.files)), /ZIP layout/);
  const corrupt = candidate.files.map(({ name, bytes }) => ({ name, bytes: Buffer.from(bytes) }));
  corrupt[0].bytes[0] ^= 1;
  await reject(stage(portableZip([...corrupt, { name: 'portable.flag', bytes: Buffer.from('test') },
    { name: 'README-PORTABLE.txt', bytes: Buffer.from('test') }])), /SHA-256/);
  await stage(zip);
  console.log('PASS ZIP staging rejected missing digest, incorrect digest, incomplete inventory and altered payload');
}

async function verifyStagedCandidate() {
  const pending = await json(path.join(updates, 'pending.json'));
  assert.equal(pending.version, candidate.version);
  assert.equal(pending.installRoot, app);
  assert.equal(path.dirname(pending.stageDirectory), updates);
  assert.equal(await realpath(pending.stageDirectory), pending.stageDirectory);
  for (const item of candidate.manifest.files)
    assert.equal(await digest(path.join(pending.stageDirectory, item.path)), item.sha256, item.path);
  const verify = () => run(path.join(app, 'betterphoenix-update.exe'),
    ['--verify-only', '--workspace', data, '--install-root', app]);
  const notice = 'NOTICE-BetterPhoenix.txt';
  const staged = path.join(pending.stageDirectory, notice);
  const original = await readFile(staged);
  const altered = Buffer.from(original);
  altered[0] ^= 1;
  const installed = await digest(path.join(app, notice));
  try {
    await writeFile(staged, altered);
    await assert.rejects(verify(), error => error.code === 1 && /SHA-256/.test(error.stderr));
    assert.equal(await digest(path.join(app, notice)), installed);
  } finally { await writeFile(staged, original); }
  const verified = await verify();
  assert.match(verified.stdout, /all eight files/);
  return pending;
}

let success = false;
try {
  const extras = await extractPublished();
  if (live) await absent(path.join(updates, 'pending.json'));
  const preserved = zipMode ? await prepareAddons() : new Map();
  const profile = await saveProfile();
  const documents = new Map();
  if (zipMode) {
    const name = 'betterphoenix-update.json';
    documents.set(path.join(app, name), sha256(candidate.files.find(file => file.name === name).bytes));
    documents.set(path.join(app, 'README-PORTABLE.txt'), sha256(portableReadme(candidate.version)));
  }
  const startingDocs = new Map();
  for (const file of [...extras, ...profile]) {
    const target = documents.has(file) ? startingDocs : preserved;
    target.set(file, await digest(file));
  }
  assert.equal(startingDocs.size, documents.size);
  const unrelated = 'runner-01234567-89AB-CDEF-0123-456789ABCDEF.exe';
  const sentinel = path.join(updates, unrelated);
  await write(sentinel, 'Unrelated fixture. Never execute or remove.');
  preserved.set(sentinel, await digest(sentinel));
  if (live) await run(probe, ['seed']);
  else if (zipMode) await stageZipCandidate();
  else await stageLocalCandidate();
  const pending = await verifyStagedCandidate();
  const settings = path.join(updates, 'settings.json');
  preserved.set(settings, await digest(settings));
  for (const [file, hash] of startingDocs)
    assert.equal(await digest(file), hash, 'A staged update touched the current ZIP documentation');
  const parent = await drivePublished('restart', ['--page', 'updates']);
  const { receipt, observedPhases, transitions } = await waitForUpgrade(updates, parent, app);
  const pid = receipt.guiPid;
  assert.ok(Number.isSafeInteger(pid) && pid > 0 && pid !== parent);
  try {
    assert.equal(receipt.version, candidate.version);
    assert.equal(receipt.stageDirectory, pending.stageDirectory);
    assert.equal(receipt.installedHashesVerified, true);
    assert.ok(['visible-desktop-window', 'running-child-process'].includes(receipt.startupProof));
    for (const item of candidate.manifest.files)
      assert.equal(await digest(path.join(app, item.path)), item.sha256, item.path);
    // A successful helper receipt allows the restarted manager to refresh
    // generated documents. Keep it alive until the background check finishes.
    for (const [file, hash] of documents) {
      for (let i = 0; i < 100 && await digest(file) !== hash; ++i) await delay(50);
      assert.equal(await digest(file), hash, 'Stale portable document ' + path.basename(file));
    }
    // A legacy profile has no installed channel. Verify the real restart
    // presents setup, then run all the original state checks explicitly.
    await run(probe, ['migration', String(pid)]);
    await absent(path.join(local, 'installed-channel.txt'));
    await drivePublished('inspect', ['--page', 'appearance', '--no-plugin-windows']);
  } catch (error) {
    await run(probe, ['close-setup', String(pid)]).catch(() => {});
    throw error;
  }
  if (zipMode) {
    for (const [file, hash] of preserved) assert.equal(await digest(file), hash, 'Changed before plugin restart: ' + path.relative(app, file));
    await drivePublished('addons-after', isolatedPlugins);
    console.log('PASS retained Vencord setting and BetterDiscord second start after ZIP upgrade');
  }
  for (const file of [path.join(updates, 'pending.json'), receipt.stageDirectory,
    receipt.backupDirectory, receipt.installTemporary]) await absent(file);
  assert.deepEqual((await readdir(updates)).filter(name => /^runner-.*\.exe$/i.test(name)), [unrelated],
    'The detached helper must retire only its own executable');
  for (const [file, hash] of preserved) assert.equal(await digest(file), hash, 'Modified ' + path.relative(app, file));
  for (const [file, hash] of documents)
    assert.equal(await digest(file), hash, 'Document changed after plugin restart');
  const resources = builtins.files.map(file => file.relative);
  for (const { relative, sha256 } of builtins.files)
    assert.equal(await digest(path.join(local, 'bundled', relative)), sha256, relative);
  const evidence = {
    from: previous, archiveDigest, to: candidate.version, observedPhases, transitions, transport: live ? 'automatic startup via GitHub Releases' : zipMode ? 'local ZIP responses' : 'local candidate responses',
    appliedBy: 'published updater', startupProof: receipt.startupProof, inspectedVisibleWindow: true,
    installed: candidate.manifest.files.map(({ path, sha256 }) => ({ path, sha256 })),
    generated: [...documents].map(([file, sha256]) => ({ path: path.basename(file), sha256 })),
    preserved: [...preserved.keys()].map(file => path.relative(app, file).replaceAll('\\', '/')),
    pluginDataVerified: true, pluginStartedAndDisabled: true, bundledResources: resources, rejectedTampering: true,
    ...(zipMode ? { originalVencordImportReused: true, originalSettingVerified: true, betterDiscordStartCount: 2 } : {}),
    cleanupVerified: true, runnerRetired: true, unrelatedFilePreserved: true
  };
  await writeOwned(await outputDirectory(path.join(build, 'releases')), receiptName,
    JSON.stringify(evidence, null, 2) + '\n');
  success = true;
  if (live) console.log('PASS automatic GitHub staging and verified restart from the published desktop');
  console.log('PASS published v' + previous + ' to v' + candidate.version +
    ' desktop restart, eight installed hashes, profile, wallpaper, Quick CSS, plugin data and cleanup');
} catch (error) {
  if (process.env.GITHUB_ACTIONS === 'true') {
    const reason = String(error.message).slice(-1200).replaceAll('%','%25').replaceAll('\r','%0D').replaceAll('\n','%0A');
    console.error('::error title=Windows upgrade rehearsal::' + reason);
  }
  throw error;
} finally {
  if (success && path.dirname(work) === base && await realpath(work) === work)
    await rm(work, { recursive: true, maxRetries: 12, retryDelay: 250 });
  else console.error('Upgrade diagnostics retained in ' + work);
}
