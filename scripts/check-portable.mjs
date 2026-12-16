// SPDX-License-Identifier: Apache-2.0
import { readFile, readdir, realpath, lstat, mkdir, mkdtemp, rm, statfs, writeFile } from 'node:fs/promises';
import { execFile } from 'node:child_process';
import { promisify } from 'node:util';
import path from 'node:path';
import { root, distribution, outputDirectory, sha256, verifyDistribution, verifyPortableGuide } from './lib/release.mjs';
import { bundledPlugins } from './lib/bundled-plugins.mjs';
import { compileFile } from './lib/theme-compiler.mjs';
import { checkComponents } from './lib/vencord-component-probe.mjs';
import { settingsProbe } from './lib/vencord-settings-probe.mjs';
import { checkRuntime, checkUserplugins, runtimeSource } from './lib/vencord-runtime-probe.mjs';
import { verifyPluginIds } from './vencord-tools/catalog.mjs';
const execute = promisify(execFile);
if (process.platform !== 'win32') throw new Error('Portable first-launch checks require Windows.');
const args = process.argv.slice(2);
function option(name, fallback) {
  const at = args.indexOf(name);
  if (at < 0) return fallback;
  if (!args[at + 1] || args[at + 1].startsWith('--')) throw new Error(name + ' requires a value.');
  return args[at + 1];
}
const fetchData = args.includes('--fetch-draft-data');
if (fetchData && !args.includes('--vencord-zip')) throw Error('Use --fetch-draft-data with the pinned --vencord-zip.');
const approvedData = option('--draft-data');
if (approvedData && !args.includes('--vencord-zip')) throw Error('Use --draft-data with the pinned --vencord-zip.');
const browseVencord = args.includes('--browse-vencord');
if (browseVencord && !args.includes('--vencord-zip')) throw Error('Use --browse-vencord with the pinned --vencord-zip.');
const soakRuntime = args.includes('--soak-runtime');
const inspectRuntime = args.includes('--inspect-runtime') || soakRuntime;
if (inspectRuntime && !args.includes('--vencord-zip')) throw Error('Use --inspect-runtime with the pinned --vencord-zip.');
const inspectUserplugins = args.includes('--inspect-userplugins');
if (inspectUserplugins && !args.includes('--vencord-zip')) throw Error('Use --inspect-userplugins with the pinned --vencord-zip.');
const verifyFileDialogs = args.includes('--vencord-files');
if (verifyFileDialogs && !args.includes('--vencord-zip')) throw Error('Use --vencord-files with --vencord-zip.');
if (args.includes('--live-toolbar') && !args.includes('--vencord-zip')) throw Error('Use --live-toolbar with the pinned --vencord-zip.');
const capturePanel = args.includes('--capture-panel');
if (capturePanel && !args.includes('--phoenix-panel')) throw Error('--capture-panel needs --phoenix-panel.');
const placementChecks = ['--phoenix-stack', '--phoenix-list', '--phoenix-menu'].filter(flag => args.includes(flag));
if ((placementChecks.length || args.includes('--phoenix-motion')) && !args.includes('--phoenix-panel')) throw Error('Use placement checks with --phoenix-panel.');
const notificationTheme = option('--notification-theme');
if (notificationTheme && !args.includes('--vencord-zip')) throw Error('A notification theme check needs --vencord-zip.');
const project = await realpath(root);
const archive = await realpath(path.resolve(project, option('--archive', 'build/desktop/releases/BetterPhoenix-windows-x64.zip')));
const relativeArchive = path.relative(project, archive);
if (!relativeArchive || relativeArchive.startsWith('..') || path.isAbsolute(relativeArchive)) throw new Error('Portable checks must read a project-owned archive.');
const receipt = JSON.parse(await readFile(path.resolve(project, option('--receipt', 'build/desktop/releases/package-receipt.json')), 'utf8'));
const bytes = await readFile(archive);
if (bytes.length !== receipt.bytes || sha256(bytes) !== receipt.sha256) throw new Error('Portable ZIP differs from its package receipt.');
const expected = new Set([...distribution, 'betterphoenix-update.json', 'portable.flag', 'README-PORTABLE.txt']);
if (!Array.isArray(receipt.files) || receipt.files.length !== expected.size || new Set(receipt.files.map(file => file.name)).size !== expected.size || receipt.files.some(file => !expected.has(file.name))) throw new Error('Portable receipt has an invalid file list.');
const base = await outputDirectory('build/desktop/verification');
const free = await statfs(base, { bigint: true });
const required = receipt.files.reduce((sum, file) => sum + file.bytes, bytes.length) + 8 * 1024 * 1024;
if (!Number.isSafeInteger(required) || required > 264 * 1024 * 1024 || free.bavail * free.bsize < BigInt(required)) throw new Error('Insufficient project-drive space for portable verification.');
const temporary = await mkdtemp(path.join(base, 'portable-雪 '));
const tar = path.join(process.env.SystemRoot || 'C:\\Windows', 'System32', 'tar.exe');
const environment = { ...process.env, TEMP: temporary, TMP: temporary };
let passed = false;
try {
  // Avoid lossy command-line paths in Windows tar and extract exactly the bytes checked above.
  const copy = path.join(temporary, 'verified.zip');
  await writeFile(copy, bytes, { flag: 'wx' });
  const listed = await execute(tar, ['-tf', 'verified.zip'], { cwd: temporary, env: environment, windowsHide: true, timeout: 15000, maxBuffer: 65536 });
  const names = listed.stdout.trim().split(/\r?\n/);
  if (names.length !== expected.size || new Set(names).size !== expected.size || names.some(name => !expected.has(name))) throw new Error('Portable ZIP entries differ from the fixed flat package.');
  await execute(tar, ['-xf', 'verified.zip'], { cwd: temporary, env: environment, windowsHide: true, timeout: 15000, maxBuffer: 65536 });
  await rm(copy);
  for (const file of receipt.files) {
    const filename = path.join(temporary, file.name), attributes = await lstat(filename), physical = await realpath(filename);
    if (!attributes.isFile() || attributes.isSymbolicLink() || path.dirname(physical) !== await realpath(temporary)) throw new Error('Portable payload escaped its extracted directory.');
    const content = await readFile(filename);
    if (content.length !== file.bytes || sha256(content) !== file.sha256) throw new Error('Extracted payload hash differs: ' + file.name);
  }
  await verifyDistribution(temporary);
  const guide = await readFile(path.join(temporary, 'README-PORTABLE.txt'), 'utf8');
  verifyPortableGuide(guide, receipt.version);
  // The default path of an extracted copy must stay in Setup until a user
  // opts in. No connection, worker or bundled add-on is needed for this.
  await execute(path.join(temporary, 'betterphoenix.exe'), ['--no-update-check', '--quit-after-ms', '650'],
    { cwd: base, env: environment, windowsHide: false, timeout: 15000, maxBuffer: 65536 });
  const setupData = path.join(temporary, 'data');
  const setupAttributes = await lstat(setupData);
  if (!setupAttributes.isDirectory() || setupAttributes.isSymbolicLink() ||
      path.dirname(await realpath(setupData)) !== await realpath(temporary) ||
      (await readdir(setupData)).length !== 0) throw Error('Cancelled Setup must leave an empty portable profile.');
  console.log('PASS extracted first run and setup cancellation');
  const originalPath = path.join(project, '.local', 'theme.json');
  const original = await readFile(originalPath).catch(error => { if (error.code === 'ENOENT') return null; throw error; });
  if (args.includes('--live-document-pointer')) {
    const probe = path.resolve(project, option('--test-dir', 'build/desktop'), 'bd-package-tests.exe');
    if (await realpath(probe) !== probe || !probe.startsWith(path.join(project, 'build') + path.sep))
      throw Error('Expected the native plugin probe in the project build directory.');
    const live = await execute(probe, ['--test-document-pointer'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 15000, maxBuffer: 65536 });
    if (!live.stdout.includes('PASS live document capture, pointer and mouse order, idle, covered, hidden and re-entry'))
      throw Error('Missing live document movement evidence.');
    console.log(live.stdout.trim());
  }
  if (args.includes('--live-watch-css')) {
    const probe = path.resolve(project, option('--test-dir', 'build/desktop'), 'desktop-ui-tests.exe');
    if (await realpath(probe) !== probe || !probe.startsWith(path.join(project, 'build') + path.sep))
      throw Error('Expected an unlinked desktop UI probe in the project build directory.');
    const live = await execute(probe, [path.join(temporary, 'betterphoenix.exe'), '--live-watch-css'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
    if (!live.stdout.includes('PASS watched CSS picker, refusal, atomic replace, invalid edit, stop, conflict and restart') ||
        !live.stdout.includes('PASS watched CSS retry after a file lock without a second save'))
      throw Error('Missing confirmation, recovery or restart evidence for watched CSS.');
    console.log(live.stdout.trim());
  }
  if (args.includes('--live-navigation') || args.includes('--live-text-fields')) {
    const probe = path.resolve(project, option('--test-dir', 'build/desktop'), 'desktop-ui-tests.exe');
    if (await realpath(probe) !== probe || !probe.startsWith(path.join(project, 'build') + path.sep))
      throw Error('Expected the navigation UI probe in the project build directory.');
    const fields = args.includes('--live-text-fields');
    const live = await execute(probe, [path.join(temporary, 'betterphoenix.exe'), fields ? '--live-text-fields' : '--live-navigation'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: fields ? 48000 : 35000, maxBuffer: 65536 });
    if (fields && !live.stdout.includes('PASS live textbox and page edges together, independent color, click-through and cleanup'))
      throw Error('Missing native text field evidence.');
    if (!live.stdout.includes('PASS live current link left and right edges, shorthand, independent reset and click-through') ||
        !live.stdout.includes('PASS current-page Quick CSS live edge interior peer click-through clear'))
      throw Error('Missing live navigation evidence.');
    if (!live.stdout.includes('PASS live theme order disabled removal undo Quick CSS peer isolation and file identity'))
      throw Error('Missing live theme library evidence.');
    console.log(live.stdout.trim());
  }
  if (args.includes('--live-plugins')) {
    const probe = path.resolve(project, option('--test-dir', 'build/desktop'), 'desktop-ui-tests.exe');
    if (await realpath(probe) !== probe || !probe.startsWith(path.join(project, 'build') + path.sep))
      throw Error('Expected an unlinked desktop UI probe in the project build directory.');
    const live = await execute(probe, [path.join(temporary, 'betterphoenix.exe'), '--live-plugins'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
    if (!live.stdout.includes('PASS live separate visual status, restart, disable, dismissal and idle recovery') ||
        !live.stdout.includes('PASS separate panel shortcut focuses Connect after quit without changing the running client') ||
        !live.stdout.includes('PASS live client wait button cancellation navigation and close without restarting Discord') ||
        !live.stdout.includes('PASS live tray reopen keyboard session and sprite continuity') ||
        !live.stdout.includes('PASS live Phoenix BetterDiscord toast after dismissal, placement, click-through and expiry') ||
        !live.stdout.includes('PASS live Phoenix separate toast workers, ten-pixel gap, reclaimed edge and cleanup') ||
        !live.stdout.includes('PASS live Phoenix BetterDiscord centered React dialog backdrop confirmation and teardown') ||
        !live.stdout.includes('PASS live Phoenix BetterDiscord notice width placement native action dismissal cleanup') ||
        !live.stdout.includes('PASS live Phoenix automatic plugin window Oneko bounds click-through rescan manual selection restart cleanup'))
      throw Error('Incomplete live plugin window checks.');
    console.log(live.stdout.trim());
  }
  await execute(path.join(temporary, 'betterphoenix.exe'), ['--no-update-check', '--no-plugin-windows', '--quit-after-ms', '1000'], { cwd: base, env: environment, windowsHide: false, timeout: 15000, maxBuffer: 65536 });
  const data = path.join(temporary, 'data'), dataAttributes = await lstat(data), physicalData = await realpath(data);
  if (!dataAttributes.isDirectory() || dataAttributes.isSymbolicLink() || path.dirname(physicalData) !== await realpath(temporary)) throw new Error('First launch did not create adjacent portable data.');
  const builtins = await bundledPlugins(project);
  for (const { relative, content } of builtins.files) {
    const installed = await readFile(path.join(data, '.local', 'bundled', relative));
    if (!installed.equals(content)) throw new Error('Packaged plugin differs from source: ' + relative);
  }
  const checkVisuals = args.includes('--check-visuals') || args.includes('--live-plugins');
  const restartWorkers = args.includes('--restart-workers');
  const restartControls = args.includes('--restart-controls');
  if (checkVisuals || restartWorkers || restartControls) {
    const probe = path.resolve(project, option('--test-dir', 'build/desktop'), 'composition-test.exe');
    if (await realpath(probe) !== probe || !probe.startsWith(path.join(project, 'build') + path.sep))
      throw Error('Expected the native composition test in the project build directory.');
    const check = async (flag, timeout, evidence) => {
      const result = await execute(probe, [flag],
        { cwd: temporary, env: environment, windowsHide: true, timeout, maxBuffer: 65536 });
      if (evidence.some(line => !result.stdout.includes(line)))
        throw Error('Incomplete packaged plugin results for ' + flag);
      console.log(result.stdout.trim());
    };
    if (checkVisuals) await check('--packaged-visuals', 60000, [
      'PASS packaged worker confirms client frames, 64 moves, hidden, restored, disconnected and reattached'
    ]);
    const restart = (flag, kind) => check(flag, 300000, [
      'plugin_type=' + kind + ' ready_ms median=', 'first_window_ms median=', 'retired 100 handles=',
      'process_first_frame_ms median=', 'status_ms median=',
      'manager idle_start/peak/idle_end handles=', 'renderer idle_start/peak/idle_end handles=',
      'PASS 100 packaged worker processes presented, exited normally and retired their windows and visuals'
    ]);
    if (checkVisuals || restartControls) {
      const plugins = path.join(data, 'plugins');
      await mkdir(plugins, { recursive: true });
      if (await realpath(plugins) !== plugins) throw Error('Unexpected plugin test directory.');
      const name = 'MotionControlFixture.plugin.js';
      const script = path.join(plugins, name);
      const fixture = await readFile(path.join(project, 'tests', 'fixtures', name));
      await writeFile(script, fixture, { flag: 'wx' });
      if (checkVisuals) await check('--packaged-controls', 60000, [
        'PASS packaged BetterDiscord input follows 64 moves and five clicks across hide, restore, fallback and reconnect'
      ]);
      if (restartControls) await restart('--restart-controls', 'button');
      if (!(await readFile(script)).equals(fixture)) throw Error('Input check changed the installed plugin.');
      await rm(script);
    }
    if (restartWorkers) await restart('--restart-workers', 'sprite');
  }
  // Each editor check gets the same verified binary and a new portable
  // profile. Earlier settings or a running plugin must not help it pass.
  const isolated = async (label, input, content) => {
    const folder = await mkdtemp(path.join(temporary, 'portable-' + label + '-'));
    const manager = path.join(folder, 'betterphoenix.exe');
    await writeFile(manager, await readFile(path.join(temporary, 'betterphoenix.exe')), { flag: 'wx' });
    await writeFile(path.join(folder, 'portable.flag'), '', { flag: 'wx' });
    if (input) await writeFile(path.join(folder, input), content, { flag: 'wx' });
    return { folder, manager };
  };
  const install = (source, manager = path.join(temporary, 'betterphoenix.exe')) => execute(manager,
    ['--install-plugin', source, '--no-update-check', '--no-plugin-windows', '--quit-after-ms', '1100'],
    { cwd: base, env: { ...environment, NODE_PATH: '', PATH: path.dirname(tar) }, windowsHide: true, timeout: 15000 });
  // Opt-in local source only. The caller reviews and supplies the add-on.
  // Preserve the original bytes and let the extracted manager import them.
  for (const kind of ['sprite','decoration']) {
    const flag='--bd-'+kind;
    if (!args.includes(flag)) continue;
    const input = path.resolve(project, option(flag));
    const info = await lstat(input);
    if (!info.isFile() || info.isSymbolicLink() || !input.toLowerCase().endsWith('.plugin.js') ||
        !info.size || info.size > 8 * 1024 * 1024)
      throw Error('Choose a reviewed local BetterDiscord visual plugin up to 8 MiB.');
    const original = await readFile(input);
    const { folder, manager } = await isolated('original-'+kind);
    const source = path.join(folder, path.basename(input));
    await writeFile(source, original, { flag: 'wx' });
    await install(source, manager);
    const copy = path.join(folder, 'data', 'plugins', path.basename(input));
    if (!(await readFile(copy)).equals(original)) throw Error('The visual plugin changed during import.');
    const probe = path.resolve(project, option('--test-dir', 'build/desktop'), 'oneko-js-live-tests.exe');
    if (await realpath(probe) !== probe) throw Error('Expected the native visual probe from this build.');
    const test = await execute(probe, ['--installed-'+kind],
      { cwd: folder, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
    const marker = kind === 'sprite'
      ? 'PASS installed BetterDiscord sprite, three starts, transparent pixels and cleanup'
      : 'PASS installed BetterDiscord decoration, visible pixels, native hide, resume and cleanup';
    if (!test.stdout.includes(marker) ||
        (kind === 'decoration' && ['800x360', '3840x2160'].some(size => !test.stdout.includes('decoration viewport=' + size + ' '))) ||
        !(await readFile(copy)).equals(original) || !(await readFile(input)).equals(original))
      throw Error('The installed visual check did not complete with the original source.');
    console.log('Original BetterDiscord '+kind+' SHA-256 ' + sha256(original));
    console.log(test.stdout.trim());
  }
  await install(path.join(project, 'plugins', 'spotify-controls-js', 'upstream'));
  const player = path.join(data, 'plugins', 'vc-SpotifyControls.vencord.js');
  let imported = await readFile(player, 'utf8');
  if (args.includes('--vencord-zip')) {
    const repository = await readFile(option('--vencord-zip'));
    if (sha256(repository) !== runtimeSource)
      throw Error('Expected the pinned Vencord source archive. See docs/VENCORD_COMPAT.md.');
    await writeFile(path.join(temporary, 'Vencord.zip'), repository, { flag: 'wx' });
    if (approvedData) {
      const source = path.resolve(approvedData), info = await lstat(source);
      if (!info.isFile() || info.nlink !== 1 || info.size > 1024 * 1024 || await realpath(source) !== source)
        throw Error('Supply an ordinary JSON data file under 1 MiB.');
      // The desktop verifies the exact reviewed size and digest before serving any bytes.
      await writeFile(path.join(temporary, 'approved.json'), await readFile(source), { flag: 'wx' });
    }
    const ui = path.resolve(project, option('--test-dir', 'build/desktop'), 'desktop-ui-tests.exe');
    if (await realpath(ui) !== ui || !ui.startsWith(path.join(project, 'build') + path.sep))
      throw Error('Expected the desktop UI probe from this build.');
    if (args.includes('--settings-picker')) {
      const { folder, manager } = await isolated('discover');
      const result = await execute(ui, [manager, '--discover-picker'],
        { cwd: folder, env: environment, windowsHide: true, timeout: 40000, maxBuffer: 65536 });
      if (!result.stdout.includes('PASS Discover file and folder dialogs, mixed review, cancel without installing or starting plugins'))
        throw Error('Discover could not review local add-ons from the extracted desktop.');
      if (!result.stdout.includes('PASS Discover reviewed disabled plugin settings, cancelled, preserved files and verified BdApi.Data after enable'))
        throw Error('The extracted app did not preserve the reviewed plugin settings.');
      console.log(result.stdout.trim());
    }
    {
      const { folder, manager } = await isolated('recovery');
      const result = await execute(ui, [manager, '--plugin-recovery'],
        { cwd: folder, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
      if (!result.stdout.includes('PASS plugin safe mode, two interrupted starts, disable while paused, resume, clean exit and stale-file protection'))
        throw Error('The extracted manager did not complete the plugin recovery check.');
      console.log(result.stdout.trim());
    }
    {
      const { folder, manager } = await isolated('palette', 'Vencord.zip', repository);
      const result = await execute(ui, [manager, '--vencord-palette'],
        { cwd: folder, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
      if (!result.stdout.includes('PASS BetterDiscord style updates, shared palette, swatch override and independent removal') ||
          !result.stdout.includes('PASS draft and applied palette isolation, saved mode and committed override') ||
          !result.stdout.includes('PASS native profile wakeup enable_ms=') ||
          !result.stdout.includes('PASS original relative time preference reached another worker and retired without restarting it') ||
          !result.stdout.includes('PASS original ClientTheme worker colors profile isolation Quick CSS priority restart and exact restore'))
        throw Error('The active plugin palette could not be verified in a fresh profile.');
      console.log(result.stdout.trim());
    }
    if (args.includes('--live-toolbar')) {
      const { folder, manager } = await isolated('toolbar', 'Vencord.zip', repository);
      const outcome = await execute(ui, [manager, '--live-toolbar'],
        { cwd: folder, env: environment, windowsHide: true, timeout: 60000, maxBuffer: 65536 });
      if (!outcome.stdout.includes('PASS original toolbar placement, menu search, Quick CSS, 32 themes, peer toggle, choice and slider, native pages, restart and removal'))
        throw Error('The verified toolbar and player did not complete the cross-worker test.');
      console.log(outcome.stdout.trim());
    }
    const audit = path.join(path.dirname(ui), 'bd-package-tests.exe');
    if (await realpath(audit) !== audit) throw Error('Expected the native package probe from this build.');
    {
      const { folder, manager } = await isolated('document-key', 'Vencord.zip', repository);
      const key = await execute(audit, ['--test-document-shortcut'],
        { cwd: folder, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
      if (!key.stdout.includes('PASS original WebKeybinds document keydown, Ctrl+Comma, wrong chord, local key, one-use settings request, disable and restart'))
        throw Error('The original document shortcut did not reach the isolated worker.');
      console.log(key.stdout.trim());
      const grant = await execute(ui, [manager, '--document-shortcut'],
        { cwd: folder, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
      if (!grant.stdout.includes('PASS original Vencord document shortcut permission decline, digest, restart, removal and worker retirement'))
        throw Error('The desktop could not bind a Vencord document shortcut to the imported file.');
      console.log(grant.stdout.trim());
    }
    if (fetchData) {
      const { folder, manager } = await isolated('online-data', 'Vencord.zip', repository);
      const result = await execute(ui, [manager, '--fetch-draft-data'], {
        cwd: folder, env: environment, windowsHide: true, timeout: 60000, maxBuffer: 65536
      });
      if (!result.stdout.includes('PASS approved public data download, verified cache, explicit activation and cleanup'))
        throw Error('Online data test did not complete.');
      console.log(result.stdout.trim());
    }
    if (browseVencord) {
      const { folder: browse, manager: executable } = await isolated('catalog', 'Vencord.zip', repository);
      const result = await execute(ui, [executable, '--browse-vencord'], {
        cwd: browse, env: environment, windowsHide: true, timeout: 60000, maxBuffer: 65536
      });
      if (!result.stdout.includes('PASS Vencord public download, search, back, restart, disabled install and byte-identical manual import'))
        throw Error('Catalog test did not complete.');
      console.log(result.stdout.trim());
    }
    {
      const { folder, manager } = await isolated('off-vencord', 'Vencord.zip', repository);
      const configured = await execute(ui, [manager, '--configure-plugins'],
        { cwd: folder, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
      if (!configured.stdout.includes('PASS disabled original Vencord editor consent, native input, saved rules, fresh process, worker exit and unchanged source'))
        throw Error('Vencord settings-only verification failed.');
      console.log(configured.stdout.trim());
      if (args.includes('--settings-picker')) {
        const imported = await isolated('vc-backup', 'Vencord.zip', repository);
        const migrated = await execute(ui, [imported.manager, '--migrate-settings'],
          { cwd: imported.folder, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
        if (!migrated.stdout.includes('PASS Vencord backup in original disabled editor after restart and separate Quick CSS preview and save'))
          throw Error('Vencord backup migration verification failed.');
        console.log(migrated.stdout.trim());
      }
    }
    if (notificationTheme) {
      const compiler = path.join(path.dirname(ui), 'theme-compiler.exe');
      if (await realpath(compiler) !== compiler) throw Error('Expected the local theme compiler.');
      const result = await execute(compiler, ['--panel', path.resolve(project, notificationTheme)],
        { cwd: temporary, env: environment, windowsHide: true, timeout: 15000 });
      await writeFile(path.join(temporary, 'notification-panel.css'), result.stdout.replaceAll('\r\n', '\n'), { flag: 'wx' });
      console.log('Notification stylesheet | ' + result.stderr.trim());
    }
    const components = await checkComponents(temporary, tar, audit, execute, environment);
    if (notificationTheme && !components.includes('PASS native notification premultiplied RGBA'))
      throw Error('Missing notification theme pixel comparison.');
    if (notificationTheme) {
      const evidence = await mkdtemp(path.join(path.dirname(ui), 'notification-'));
      for (const name of ['before.png', 'themed.png', 'restored.png']) {
        const frame = await readFile(path.join(temporary, name));
        await writeFile(path.join(evidence, name), frame, { flag: 'wx' });
      }
      console.log('Native notification frames saved to ' + evidence);
    }
    const report = await execute(audit, ['--audit-vencord-zip'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 120000, maxBuffer: 256 * 1024 });
    const lines = report.stdout.trimEnd().split(/\r?\n/);
    const entries = new Set(), compiled = new Set();
    const rows = lines.map(line => {
      const [folder, status, reason, ...extra] = line.split('\t');
      if (!folder || entries.has(folder) || extra.length ||
          !(status === 'compiled' && reason === undefined || status === 'blocked' && reason))
        throw Error('Invalid catalogue result for ' + folder);
      entries.add(folder);
      if (status === 'compiled') compiled.add(folder);
      return line;
    });
    if (entries.size !== 168 || compiled.size !== entries.size)
      throw Error('Expected all 168 pinned Vencord entries to compile. ' + rows.filter(line => line.includes('\tblocked\t')).join('\n'));
    const baseline = path.join(project, 'docs/research/VENCORD_IMPORT.tsv');
    const snapshot = ['folder\tcompiler\tfirst_error', ...rows].join('\n') + '\n';
    const previous = (await readFile(baseline, 'utf8')).replaceAll('\r\n', '\n');
    if (snapshot !== previous) {
      const old = previous.split('\n').slice(1);
      const changed = rows.filter((line, i) => line !== old[i]);
      throw Error('Vencord compiler results changed. Review docs/research/VENCORD_IMPORT.tsv.\n' + changed.join('\n'));
    }
    console.log('PASS compile-only catalogue %d compiled, %d blocked, %d checked', compiled.size, entries.size - compiled.size, entries.size);
    if (inspectRuntime) await checkRuntime({ project, execute, audit, temporary, environment, entries, soakRuntime });
    const access = await execute(audit, ['--test-control-retirement'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 20000 });
    if (!access.stdout.includes('PASS independent UIA and MSAA readers retire a replaced button and only activate the current control'))
      throw Error('The worker retained access to a replaced control.');
    console.log(access.stdout.trim());
    const voice = await execute(audit, ['--test-voice-status'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 30000 });
    if (!voice.stdout.includes('PASS standalone unmodified voice source folder and shared React timer') ||
        !voice.stdout.includes('PASS original CallTimer native voice presence, elapsed pixels, wrong controls, disconnect, rejoin and cleanup'))
      throw Error('The voice status component did not follow the independent test window.');
    console.log(voice.stdout.trim());
    const asyncStart = await execute(audit, ['--test-async-original'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 15000 });
    if (!asyncStart.stdout.includes('PASS original ShikiCodeblocks import and unavailable offline resource rollback'))
      throw Error('An unavailable original plugin was incorrectly activated.');
    console.log(asyncStart.stdout.trim());
    // The SHA-256 above pins the full inventory before extracting any source.
    // Never unpack an arbitrary user-supplied repository here.
    const checkout = path.join(temporary, 'Source checkout');
    await mkdir(checkout);
    const prefix = 'Vencord-d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/';
    // Windows tar can lose non-ASCII characters in an absolute -C argument.
    // Keep the Unicode parent as the native process working directory.
    await execute(tar, ['-xf', 'Vencord.zip', '-C', path.basename(checkout), '--strip-components', '1',
      prefix + 'src/', prefix + 'packages/discord-types/enums/', prefix + 'package.json'],
    { cwd: temporary, env: environment, windowsHide: true, timeout: 15000 });
    await verifyPluginIds(checkout, entries);
    if (inspectUserplugins) await checkUserplugins({ project, execute, audit, temporary, environment, entries, checkout, repository });
    const views = await execute(audit, [verifyFileDialogs ? '--test-vencord-files' : '--test-vencord-settings'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: verifyFileDialogs ? 90000 : 30000, maxBuffer: 65536 });
    for (const marker of [
      ...(verifyFileDialogs ? ['PASS original file buttons consent cancel image validation size rollback save and reload'] : []),
      'PASS original EditUsers settings render and dismissal without an active user menu',
      'PASS original EditUsers user menu action, native tab focus and avatar pane',
      ...(verifyFileDialogs ? ['PASS original profile file picker painted selected local image in native dialog'] : []),
      'PASS original code preview escaped text numbered rows native syntax colors and dismissal',
      'PASS original Vencord setting components lazy UI checkbox label keyboard persistent reload cleanup',
      'PASS original Vencord text selection and slider editors native keyboard live values cleanup',
      'PASS shared search filters pages and delivers original typed option values',
      'PASS original VcNarrator voice section uses the local list without speaking',
      'PASS original FakeProfileThemes labeled color inputs cancel save and local copy beside missing preview',
      'PASS original CustomRPC local settings remain visible without a Discord account connection',
      'PASS original ClientTheme generates dark and light overrides from the local host stylesheet',
      'PASS active ClientTheme edit publishes a new original stylesheet without restarting',
      'PASS original ClientTheme palette native picker cancel save callback CSS variables and restart',
      'PASS original ConsoleJanitor nested checkbox labels, native state and restart',
      'PASS original SendTimestamps native date input cancel leap day previews draft insertion and cleanup',
      'PASS original timestamp rounding changes mounted picker 8 to 7 to 8, fixed label and draft intact',
      'PASS original SendTimestamps time examples rendered without a chat connection',
      'PASS original rule editor without activating plugin or providing a composer',
      'PASS original TextReplace rule drag cancel, reorder, persistence and dispatch',
      'PASS original TextReplace multiline conditional exempt channel and invalid regex log',
      'PASS original Vencord custom component native rule edit preview local dispatch restart cleanup',
      'PASS original CustomCommands nested form validation local registration arguments multiline reload removal cleanup',
      'PASS verified controls cache missing changed mixed fields validation newline unchanged tab ranges bigint slider reload',
    ]) if (!views.stdout.includes(marker)) throw Error('Missing native settings result ' + marker);
    console.log(views.stdout.trim());
    const viewDir = path.join(temporary, 'vencord-views');
    {
      // Require the original settings callback to change native output.
      // An editor that saves its state without applying CSS is a failure.
      const compiler = path.join(path.dirname(ui), 'theme-compiler.exe');
      if (await realpath(compiler) !== compiler) throw Error('Expected the local theme compiler.');
      const readColors = file => compileFile(compiler, path.join(viewDir, file)).theme.colors;
      const before = readColors('original-theme.css'), after = readColors('updated-theme.css');
      if (before.sidebar !== '#172019' || after.sidebar !== '#1e1514' ||
          ['rail', 'chat', 'elevated', 'text', 'muted'].some(key => before[key] === after[key]) ||
          before.accent !== after.accent || before.border !== after.border)
        throw Error('The original picker did not produce the expected native color changes.');
      console.log('PASS original color picker applies six native colors and preserves the other two');
    }
    if (capturePanel) {
      const evidence = await mkdtemp(path.join(base, 'vencord-settings-'));
      for (const frame of ['player-settings', 'player-settings-enabled', 'search-settings', 'volume-settings',
        'filter-settings', 'filter-restored', 'time-examples', 'image-controls', 'code-preview',
        'theme-profile', 'theme-colors', 'rpc-account',
        'color-settings', 'color-picker', 'color-restored', 'voice-settings',
        'rule-settings', 'rule-inactive', 'rule-expanded', 'rule-preview', 'rule-dragging', 'rule-reordered',
        'tag-create', 'tag-invalid', 'tag-filled', 'tag-list',
        'profile-name', 'profile-avatar', 'profile-details', ...(verifyFileDialogs ? ['profile-preview'] : [])]) {
        const image = await readFile(path.join(viewDir, frame + '.png'));
        await writeFile(path.join(evidence, frame + '.png'), image, { flag: 'wx' });
      }
      console.log('Vencord settings images in ' + evidence);
    }
    const liveSettings = async (mode, source) => {
      const result = await execute(ui, [path.join(temporary, 'betterphoenix.exe'), mode],
        { cwd: temporary, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
      if (!result.stdout.includes('PASS live Phoenix original Vencord settings manager dialog checkbox synchronized restore cleanup ' + source))
        throw Error('Original plugin settings were not synchronized with the manager.');
      console.log(result.stdout.trim());
    };
    if (args.includes('--live-plugins')) {
      await writeFile(path.join(data, '.local', 'vencord-source.zip'), repository, { flag: 'wx' });
      await liveSettings('--live-cached-settings', 'cached');
      const launchProfile = await isolated('timing-page', 'Vencord.zip', repository);
      const clock = await execute(ui, [launchProfile.manager, '--live-timing-page'],
        { cwd: launchProfile.folder, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
      if (!clock.stdout.includes('PASS live Phoenix original StartupTimings registration measured manager events reopen and cleanup'))
        throw Error('Missing active manager settings page or incomplete shutdown.');
      console.log(clock.stdout.trim());
      const selection = await isolated('selection', 'Vencord.zip', repository);
      const reviewed = await execute(audit, ['--test-reviewed-selection'],
        { cwd: selection.folder, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
      if (!reviewed.stdout.includes('PASS native field reader delivers focus changes without a polling timer') ||
          !reviewed.stdout.includes('PASS native field discovery, cached bounds, focus, password, hidden and disabled exclusion') ||
          !reviewed.stdout.includes('PASS foreground text selection, password exclusion, full preview, cancel and consent') ||
          !reviewed.stdout.includes('PASS reviewed edit field identity, changed text, partial, control, input, cancel and explicit confirmation') ||
          !reviewed.stdout.includes('PASS original startup draft available before opening Plugins without a rescan') ||
          !reviewed.stdout.includes('PASS original plugin offers one explicitly edited selection to the native manager') ||
          !reviewed.stdout.includes('PASS reviewed selection reached an original packaged draft, rejected duplicates and retired'))
        throw Error('The reviewed text did not reach the packaged draft worker.');
      console.log(reviewed.stdout.trim());
      const { folder, manager } = await isolated('commands', 'Vencord.zip', repository);
      const commands = await execute(ui, [manager, '--live-commands'],
        { cwd: folder, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
      if (!commands.stdout.includes('PASS live original CustomCommands create modal, dynamic fields, local draft, delete and worker cleanup'))
        throw Error('Original command registration or local draft verification failed.');
      if (!commands.stdout.includes('PASS direct local draft open, original preview action, close, reopen and worker retirement'))
        throw Error('Draft button and original reply could not be verified.');
      if (!commands.stdout.includes('PASS selected text permission decline, exact source, consent and removal without reading Phoenix') ||
          !commands.stdout.includes('PASS live local selection keyboard pointer original submenu focus restore disable and unchanged source'))
        throw Error('Local selection actions did not retire with their worker.');
      console.log(commands.stdout.trim());
    }
    const input = path.join(temporary, 'settings-test');
    await mkdir(input);
    await writeFile(path.join(input, 'index.ts'), settingsProbe(), { flag: 'wx' });
    const result = await execute(ui, [path.join(temporary, 'betterphoenix.exe'), '--vencord-zip'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
    if (!result.stdout.includes('PASS standalone original Vencord import, invalid cache, verified retry, selection and frozen source') ||
        !result.stdout.includes('PASS Vencord source integrity, cancellation, cache recovery, offline reuse and 168 static descriptions') ||
        !result.stdout.includes('PASS offline catalog keyboard, ranked search, disabled install and byte-identical manual import') ||
        !result.stdout.includes('PASS original repository folder and ZIP produced identical player modules') ||
        !result.stdout.includes('PASS original cross-plugin ZIP imports, dependency isolation and unavailable client rollback') ||
        !result.stdout.includes('PASS original server list ZIP import and unavailable connection rollback') ||
        !result.stdout.includes('PASS original user settings ZIP import and unavailable connection rollback') ||
        !result.stdout.includes('PASS original ViewRaw ZIP disabled import') ||
        !result.stdout.includes('PASS original ReplaceGoogleSearch import, local draft and unchanged source') ||
          !result.stdout.includes('PASS original message action with no selection path stays disabled') ||
        !result.stdout.includes('PASS original TextReplace and SilentMessageToggle local draft access and independent removal') ||
        !result.stdout.includes('PASS optional data prompt defaults to No, rejects corruption and keeps activation off') ||
        (approvedData && !result.stdout.includes('PASS original ClearURLs reads reviewed JSON and registers a local draft offline')) ||
        !result.stdout.includes('PASS nested settings add delete push splice rerender reload') ||
        !result.stdout.includes('PASS Vencord repository ZIP 168 entries original SpotifyControls shared components disabled Oneko lifecycle'))
      throw Error('Unexpected plugin after the repository ZIP import.');
    // The repository contributes shared modules. Compare every emitted
    // plugin module byte for byte after removing only those extra records
    // and normalizing resolved dependency IDs in their maps.
    const repositoryPlayer = await readFile(player, 'utf8');
    // Each graph records its source directory for PluginMeta. Check both
    // actual directories before comparing the emitted modules byte for byte.
    const graphEnd = folder => '\n]),' + JSON.stringify(folder) + '];\n';
    const endGraph = graphEnd('spotifyControls');
    const standaloneEnd = graphEnd('upstream');
    if (repositoryPlayer !== await readFile(path.join(viewDir, 'SpotifyControls.vencord.js'), 'utf8'))
      throw Error('The manager installed a different script from the original plugin settings test.');
    const [mainGraph, settingsGraph, ...extra] = repositoryPlayer.split('globalThis.__bpSettingViews = ');
    const settingsDir = '@components/settings/tabs/plugins/';
    const settingsStart = '() => ["' + settingsDir + 'components/index.ts","' + settingsDir + 'styles.css",new Map([\n';
    if (extra.length || !settingsGraph?.startsWith(settingsStart) || !settingsGraph.endsWith('\n])];\n') ||
        !mainGraph.endsWith(endGraph) || !imported.endsWith(standaloneEnd))
      throw Error('Unexpected Vencord source folder or graph terminator.');
    const settingsKeys = [...settingsGraph.matchAll(/^\["([^"]+)",\[\{/gm)].map(match => match[1]).sort();
    const expectedViews = [
      '@components/Switch.css', '@components/Switch.tsx', settingsDir + 'styles.css',
      ...['index.ts', 'styles.css', 'BooleanSetting.tsx', 'Common.tsx', 'ComponentSetting.tsx', 'NumberSetting.tsx',
        'SelectSetting.tsx', 'SliderSetting.tsx', 'TextSetting.tsx'].map(name => settingsDir + 'components/' + name),
    ].sort();
    if (settingsKeys.join() !== expectedViews.join()) throw Error('Unexpected setting modules ' + settingsKeys.join());
    const graph = mainGraph.slice(0, -endGraph.length).split(',\n["');
    const keys = graph.filter(record => record.startsWith('@')).map(record => record.split('"', 1)[0]).sort();
    const expected = [
      '@components/Flex.tsx', '@components/Icons.tsx', '@components/Paragraph.tsx', '@components/Span.tsx',
      '@components/Text.css', '@components/Text.tsx', '@components/iconStyles.css', '@plugins/openInApp/index.ts', '@shared/debounce.ts',
      '@utils/constants.ts', '@utils/css.ts', '@utils/guards.ts', '@utils/lazy.ts', '@utils/lazyReact.tsx',
      '@utils/misc.ts', '@utils/react.tsx', '@utils/text.ts', '@utils/types.ts',
    ];
    if (keys.join() !== expected.join()) throw Error('Unexpected player source graph ' + keys.join());
    const local = graph.filter(record => !record.startsWith('@')).map(record => {
      const end = record.indexOf(',function(module,exports,require)');
      if (end < 0) throw Error('Missing module function');
      return record.slice(0, end)
        .replace(/"(@(?:components|utils|shared)\/[\w/]+)":"\1\.tsx?"/g, '"$1":"$1"')
        .replace(/"(@plugins\/[\w.-]+)":"\1\/index\.tsx?"/g, '"$1":"$1"') +
        record.slice(end);
    }).join(',\n["') + standaloneEnd;
    if (local !== imported) throw Error('ZIP import changed the original player modules.');
    imported = repositoryPlayer;
    if (args.includes('--live-plugins')) await liveSettings('--live-vencord-settings', 'installed');
    console.log(result.stdout.trim());
    const list = await execute(audit, ['--test-server-list'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
    if (!list.stdout.includes('PASS original server list indicators and read button native pixels settings local dispatch reconnect and teardown'))
      throw Error('Unverified server list integration.');
    console.log(list.stdout.trim());
    const settings = await execute(audit, ['--test-user-settings'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
    if (!settings.stdout.includes('PASS original AutoDNDWhilePlaying, settings API, React updates, manual override, invisible, restore and teardown'))
      throw Error('Unverified original user settings lifecycle.');
    console.log(settings.stdout.trim());
    const composer = await execute(audit, ['--test-composer'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 60000, maxBuffer: 65536 });
    if (!composer.stdout.includes('PASS original chat button native input keyboard multiline submit disabled cleanup reload'))
      throw Error('Unverified original composer lifecycle.');
    for (const name of ['silentMessageToggle', 'characterCounter', 'textReplace', 'sendTimestamps', 'previewMessage', 'unindent', 'replaceGoogleSearch', 'copyUserURLs', 'copyEmojiMarkdown', 'reverseImageSearch', 'imageZoom', 'editUsers', 'reviewDB', 'viewRaw', ...(approvedData ? ['clearURLs'] : [])]) {
      if (!composer.stdout.includes('PASS original local draft ' + name + ' input, discard, reopen and disable'))
        throw Error('Unverified local draft interaction for ' + name);
    }
    if (!composer.stdout.includes('PASS original selection menu native Unicode keyboard pointer and two captured links'))
      throw Error('Unverified original actions on a native text selection.');
    for (const name of ['copyUserURLs', 'copyEmojiMarkdown']) {
      if (!composer.stdout.includes('PASS original reference actions ' + name + ', native selection, keyboard, captured copy and return'))
        throw Error('Unverified menu output for ' + name);
    }
    for (const name of ['editUsers', 'reviewDB', 'viewRaw']) {
      if (!composer.stdout.includes('PASS original typed menus ' + name + ','))
        throw Error('Unverified menu or dialog behavior for ' + name);
    }
    for (const name of ['reverseImageSearch', 'imageZoom']) {
      if (!composer.stdout.includes('PASS original image actions ' + name + ', selection, link and dismissal'))
        throw Error('Unverified image menu output for ' + name);
    }
    console.log(composer.stdout.trim());
    const timingPage = await execute(audit, ['--test-timing-page'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
    if (!timingPage.stdout.includes('PASS original StartupTimings registered page four columns event deltas Escape and cleanup'))
      throw Error('Missing original timing page or incorrect native event intervals.');
    console.log(timingPage.stdout.trim());
    const editorComponent = await execute(audit, ['--test-editor-component'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
    if (!editorComponent.stdout.includes('PASS original CharacterCounter native draft UTF-16 selection pixels supplied limit disconnect and cleanup'))
      throw Error('Unverified original editor component lifecycle.');
    console.log(editorComponent.stdout.trim());
    const search = await execute(audit, ['--test-search-menu'],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
    if (!search.stdout.includes('PASS original ReplaceGoogleSearch default submenu keyboard mouse and captured URLs') ||
        !search.stdout.includes('PASS original ReplaceGoogleSearch unchanged native menu selection action URL capture restoration cleanup') ||
        !search.stdout.includes('PASS original ViewRaw native modal headings code and both copy actions local message dismiss teardown'))
      throw Error('Original menu and dialog probes did not complete.');
    console.log(search.stdout.trim());
    if (capturePanel) {
      const evidence = await mkdtemp(path.join(base, 'dialog-frames-'));
      for (const name of ['dialog.png', 'editor-selection.png', 'editor-caret.png', 'timing.png',
        'draft-characterCounter.png', 'draft-textReplace.png', 'draft-sendTimestamps.png', 'draft-silentMessageToggle.png',
        'draft-previewMessage.png', 'draft-replaceGoogleSearch.png', 'draft-unindent.png',
        ...(approvedData ? ['draft-clearURLs.png'] : [])]) {
        const frame = await readFile(path.join(temporary, name));
        await writeFile(path.join(evidence, name), frame, { flag: 'wx' });
      }
      console.log('Test dialog and editor images in ' + evidence);
    }
  }
  if (args.includes('--settings-picker') && !args.includes('--settings-demo'))
    throw Error('The file picker check needs --settings-demo.');
  for (const [flag, entry, digest, command, marker] of [
    ['--reply-factory', 'NoReplyMention.plugin.js',
      'de1e0e150271014fca31870043fc3d0200eb106f6bc85564e16cecb7c2edf448', '--test-reply-factory',
      'PASS original NoReplyMention factory metadata local action patch restore repeat and unavailable target'],
    ['--bd-selection', 'ADifferentSearch.plugin.js',
      '80665e525e3c6921b27b479174ac64f029a7ddd711f04c964aef53589d6ef2e8', '--test-bd-selection',
      'PASS original BetterDiscord text actions, 100 menus, pointer, keyboard, wildcard, regex, cleanup'],
    ['--bd-voice', 'CallTimeCounter.plugin.js',
      'e168ad36d72bca544a49134d0e224ebe00dcc6b32d602bc4c6716a2c976c34ee', '--test-bd-voice',
      'PASS installed BetterDiscord CallTimeCounter link patch, elapsed pixels, selection, leave, rejoin and teardown'],
    ['--theme-shortcut', 'toggleYourStuff.plugin.js',
      '4e9c281ac4e5592ff90a171aae4a8fcdf7f00e38fa8b3c4e67e7b54471a1e555', '--test-theme-shortcut',
      'PASS original Toggle Your Stuff native form, theme shortcut, modifiers, restart and cleanup'],
    ['--settings-demo', 'DemoPlugin.plugin.js',
      '60643ad0a76297afecd36177183eadb3c54f2fe0dee874467373d82398d24c6e',
      args.includes('--settings-picker') ? '--test-settings-picker' : '--test-settings-demo',
      'PASS original BetterDiscord changelog once, lazy settings, typed callback, drawer, restart and shutdown']
  ]) {
    if (!args.includes(flag)) continue;
    const bytes = await readFile(option(flag));
    if (sha256(bytes) !== digest) throw Error('Expected the pinned ' + entry + '. See docs/LOCAL_PLUGINS.md.');
    const source = path.join(temporary, entry);
    await writeFile(source, bytes, { flag: 'wx' });
    await install(source);
    const installed = path.join(data, 'plugins', entry);
    if (!(await readFile(installed)).equals(bytes)) throw Error('Changed BetterDiscord source during install.');
    const probe = path.resolve(project, option('--test-dir', 'build/desktop'), 'bd-package-tests.exe');
    if (await realpath(probe) !== probe || !probe.startsWith(path.join(project, 'build') + path.sep))
      throw Error('Expected the native package probe from this build.');
    const result = await execute(probe, [command],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
    if (!result.stdout.includes(marker) || !(await readFile(installed)).equals(bytes))
      throw Error('Original lifecycle or source identity failed for ' + entry);
    if (command === '--test-settings-picker' &&
        !result.stdout.includes('PASS original BetterDiscord file dialog cancel and selection of test-owned PNG'))
      throw Error('Unverified file selection.');
    console.log(result.stdout.trim());
    if (flag === '--bd-selection') {
      if (!result.stdout.includes('PASS original BetterDiscord component factory, native text fields, persisted and restored settings'))
        throw Error('The original text settings did not survive reloading.');
      if (capturePanel) {
        const evidence = await mkdtemp(path.join(base, 'text-action-frames-'));
        await writeFile(path.join(evidence, 'settings.png'), await readFile(path.join(temporary, 'bd-text-settings.png')), { flag: 'wx' });
        console.log('Text action settings in ' + evidence);
      }
      if (args.includes('--live-plugins')) {
        const ui = path.join(path.dirname(probe), 'desktop-ui-tests.exe');
        const { folder, manager } = await isolated('text-actions', entry, bytes);
        await install(path.join(folder, entry), manager);
        const live = await execute(ui, [manager, '--live-bd-selection'],
          { cwd: folder, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
        if (!live.stdout.includes('PASS selected text permission decline, exact source, consent and removal without reading Phoenix') ||
            !live.stdout.includes('PASS live BetterDiscord text selection, direct draft, focus return and disable with menu open') ||
            !(await readFile(path.join(folder, 'data', 'plugins', entry))).equals(bytes))
          throw Error('Live text menu verification failed.');
        console.log(live.stdout.trim());
      }
    }
    if (flag === '--bd-voice' && args.includes('--vencord-zip')) {
      const layers = await execute(probe, ['--test-voice-stack'],
        { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
      if (!layers.stdout.includes('PASS original player and two independent voice plugins reflow after arrival, movement, resize, removal and leave') ||
          !(await readFile(installed)).equals(bytes)) throw Error('The account panels did not share space correctly.');
      console.log(layers.stdout.trim());
      const shot = await readFile(path.join(temporary, 'voice-stack.png'));
      if (shot.toString('ascii', 1, 4) !== 'PNG' || shot.readUInt32BE(16) < 100 ||
          shot.readUInt32BE(20) < 100 || shot.length > 2 * 1024 * 1024)
        throw Error('Expected the submitted player and voice rows.');
      if (capturePanel) {
        const evidence = await mkdtemp(path.join(base, 'voice-frames-'));
        await writeFile(path.join(evidence, 'voice-stack.png'), shot, { flag: 'wx' });
        console.log('Test voice panels in ' + evidence);
      }
    }
    if (flag === '--theme-shortcut' && args.includes('--live-plugins')) {
      const ui = path.join(path.dirname(probe), 'desktop-ui-tests.exe');
      if (await realpath(ui) !== ui) throw Error('Expected the native shortcut probe from this build.');
      const live = await execute(ui, [path.join(temporary, 'betterphoenix.exe'), '--live-theme-shortcut'],
        { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
      if (!live.stdout.includes('PASS approved key reserved while Phoenix was foreground and released on removal') ||
          !live.stdout.includes('PASS original plugin shortcut permission, decline, source binding, restart and removal') ||
          !live.stdout.includes('PASS paired theme changes keep final state') ||
          !live.stdout.includes('PASS original plugin preview before save, rollback, focus and unchanged theme file') ||
          !live.stdout.includes('PASS original plugin shortcut decline enable disable and worker isolation') ||
          !live.stdout.includes('PASS focused shortcut waits for plugin commit and is cancelled on rollback') ||
          !live.stdout.includes('PASS live original theme shortcut native form, save, restart, outline, peer isolation and file identity') ||
          !(await readFile(installed)).equals(bytes)) throw Error('Live theme shortcut failed.');
      console.log(live.stdout.trim());
      const focus = await execute(ui, [path.join(temporary, 'betterphoenix.exe'), '--foreground-shortcuts'],
        { cwd: temporary, env: environment, windowsHide: true, timeout: 20000, maxBuffer: 65536 });
      if (!focus.stdout.includes('PASS native settings shortcut foreground, PID, expiry, single invocation, cancellation, disabled, hidden, missing pattern, duplicate and recovery') ||
          !focus.stdout.includes('PASS foreground shortcut registration, ownership, conflicts, stale messages, inactive release and cleanup'))
        throw Error('Foreground shortcut ownership failed.');
      console.log(focus.stdout.trim());
    }
    if (capturePanel && flag === '--theme-shortcut') {
      const evidence = await mkdtemp(path.join(base, 'theme-frames-'));
      await writeFile(path.join(evidence, 'shortcut.png'), await readFile(path.join(temporary, 'shortcut.png')), { flag: 'wx' });
      console.log('Theme shortcut image in ' + evidence);
    }
    if (flag === '--settings-demo') {
      const ui = path.join(path.dirname(probe), 'desktop-ui-tests.exe');
      if (await realpath(ui) !== ui) throw Error('Expected the native desktop UI probe in this build.');
      const { folder, manager } = await isolated('off-bd', entry, bytes);
      await install(path.join(folder, entry), manager);
      const configured = await execute(ui, [manager, '--configure-bd'],
        { cwd: folder, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
      if (!configured.stdout.includes('PASS disabled original BetterDiscord settings switch, no startup changelog, worker exit and unchanged source'))
        throw Error('BetterDiscord settings-only verification failed.');
      console.log(configured.stdout.trim());
    }
    if (flag === '--settings-demo' && args.includes('--live-plugins')) {
      const ui = path.join(path.dirname(probe), 'desktop-ui-tests.exe');
      const live = await execute(ui, [path.join(temporary, 'betterphoenix.exe'), '--live-settings'],
        { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
      if (!live.stdout.includes('PASS live Phoenix original BetterDiscord settings startup switch callback reload cleanup') ||
          !(await readFile(installed)).equals(bytes)) throw Error('Live original settings failed.');
      console.log(live.stdout.trim());
    }
    if (capturePanel && flag === '--settings-demo') {
      const evidence = await mkdtemp(path.join(base, 'settings-frames-'));
      for (const name of ['changelog.png', 'settings.png', 'expanded.png'])
        await writeFile(path.join(evidence, name), await readFile(path.join(temporary, name)), { flag: 'wx' });
      console.log('Test settings images in ' + evidence);
    }
  }
  const fixtures = path.join(project, 'tests', 'fixtures', 'flux');
  await install(path.join(fixtures, 'vencord'));
  await install(path.join(fixtures, 'betterdiscord'));
  const observer = path.join(data, 'plugins', 'vc-FluxObserver.vencord.js');
  const listener = path.join(data, 'plugins', 'betterdiscord', 'index.js');
  const access = text => text.split('*/', 1)[0].match(/^ \* @media (\w+)$/m)?.[1];
  if (access(imported) !== 'playback' || access(await readFile(observer, 'utf8')) !== 'read')
    throw Error('The importer must distinguish media events from playback controls.');
  for (const file of ['plugin.json', 'index.js']) {
    const original = await readFile(path.join(fixtures, 'betterdiscord', file));
    if (!(await readFile(path.join(path.dirname(listener), file))).equals(original))
      throw Error('The portable importer changed the BetterDiscord event fixture.');
  }
  if (args.includes('--share-commands')) {
    // Keep the optional upstream input separate from the distributed ZIP.
    const entry = await readFile(option('--share-commands'));
    if (sha256(entry) !== '766bdea64f52c87b66e593e66e5670fd5d4d14b9c48d277210c65189d9e1e572')
      throw Error('Expected the pinned SpotifyShareCommands index.ts. See docs/VENCORD_COMPAT.md.');
    const input = await mkdtemp(path.join(temporary, 'commands-'));
    await writeFile(path.join(input, 'index.ts'), entry, { flag: 'wx' });
    await install(input);
    const script = path.join(data, 'plugins', 'vc-SpotifyShareCommands.vencord.js');
    if (access(await readFile(script, 'utf8')) !== 'read')
      throw Error('Share commands need read-only metadata.');
    const probe = path.resolve(project, option('--test-dir', 'build/desktop'), 'music-tests.exe');
    if (await realpath(probe) !== probe || !probe.startsWith(path.join(project, 'build') + path.sep))
      throw Error('Expected an unlinked Windows media probe in the project build directory.');
    const result = await execute(probe, ['--share-commands', script],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 15000, maxBuffer: 65536 });
    if (!result.stdout.includes('PASS original SpotifyShareCommands offline track album artist optional message pending reply local no-track stop restart'))
      throw Error('Incomplete offline command checks.');
    console.log(result.stdout.trim());
  }
  if (args.includes('--managed-media')) {
    const testDir = path.resolve(project, option('--test-dir', 'build/desktop'));
    const probe = path.join(testDir, 'music-tests.exe'), ui = path.join(testDir, 'desktop-ui-tests.exe');
    for (const file of [probe, ui]) {
      if (await realpath(file) !== file || !file.startsWith(path.join(project, 'build') + path.sep))
        throw Error('Expected unlinked desktop test tools in the project build directory.');
    }
    const options = { cwd: temporary, env: environment, windowsHide: true, timeout: 60000, maxBuffer: 65536 };
    const other = execute(probe, ['--other-player'], options);
    const result = other.then(value => ({ value }), error => ({ error }));
    try {
      const managed = await execute(ui, [path.join(temporary, 'betterphoenix.exe'), '--managed-media=' + other.child.pid], options);
      if (!managed.stdout.includes('PASS live plugin selector counts match zero source line and CSS restoration same worker') ||
          !managed.stdout.includes('PASS managed music original plugin two players pause seek resume persisted source retirement explicit reconnect cleanup'))
        throw Error('Missing manager playback or session lifetime verification.');
      console.log(managed.stdout.trim());
    } finally {
      other.child.stdin?.end();
      await result;
    }
    const { value, error } = await result;
    if (error) throw error;
    if (!value.stdout.includes('PASS second player kept playing')) throw Error('Unselected player stopped.');
    console.log(value.stdout.trim());
    if (await readFile(player, 'utf8') !== imported) throw Error('Player selection changed the plugin source.');
  }
  if (args.includes('--live-media') || args.includes('--phoenix-panel')) {
    // The interactive Windows test uses only a muted player owned by this
    // process. The executable is a build artifact outside the release ZIP.
    const probe = path.resolve(project, option('--test-dir', 'build/desktop'), 'music-tests.exe');
    if (await realpath(probe) !== probe || !probe.startsWith(path.join(project, 'build') + path.sep))
      throw Error('Expected an unlinked Windows media probe in the project build directory.');
    if (args.includes('--phoenix-panel')) {
      // The probe saves only its own rendered pixels. No desktop capture.
      const frames = capturePanel ? await mkdtemp(path.join(base, 'player-frames-')) : null;
      const panel = await execute(probe, ['--phoenix-panel', player, ...(frames ? [frames] : [])],
        { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
      if (!panel.stdout.includes('PASS Phoenix account row aligned original player and retirement'))
        throw Error('Missing live Phoenix placement and retirement result.');
      if (frames) {
        if (!panel.stdout.includes('PASS original clock labels 01:00 elapsed and 02:00 total') ||
            !panel.stdout.includes('PASS Phoenix paused slider matched the Windows player and provider') ||
            !panel.stdout.includes('PASS Phoenix original player legacy and current colors match and clear to resting pixels') ||
            !panel.stdout.includes('PASS Phoenix button ring, pressed pixels, cancelled capture and unchanged playback') ||
            !panel.stdout.includes('PASS Phoenix original midpoint, hover track, thumb, pointer exit and unchanged account bounds'))
          throw Error('Missing native player seek, hover or pointer exit evidence.');
        const signature = Buffer.from('89504e470d0a1a0a', 'hex');
        const images = ['paused', 'hover', 'restored', 'legacy', 'current', 'cleared', 'ring', 'pressed', 'cancelled'];
        const frameset = await Promise.all(images.map(async state => {
          const name = 'phoenix-' + state + '.png';
          const png = await readFile(path.join(frames, name));
          if (png.length < 33 || !png.subarray(0, 8).equals(signature) ||
              !png.readUInt32BE(16) || !png.readUInt32BE(20)) throw Error('Invalid test panel image ' + name);
          return png;
        }));
        const [paused, hover, restored, legacy, current, cleared, ring, pressed, cancelled] = frameset;
        if (frameset.some(image => !paused.subarray(16, 24).equals(image.subarray(16, 24))))
          throw Error('The test panel changed size during hover or styling.');
        if (paused.equals(hover) || !paused.equals(restored))
          throw Error('Pointer exit must fully restore the paused image after hover.');
        if (paused.equals(legacy) || !legacy.equals(current) || !paused.equals(cleared))
          throw Error('Legacy and current colors must match and reset to the same image.');
        if (paused.equals(ring) || ring.equals(pressed) || !ring.equals(cancelled))
          throw Error('A cancelled press must restore the button ring and leave playback paused.');
        console.log('Test panel images in ' + frames);
      }
      console.log(panel.stdout.trim());
      if (args.includes('--phoenix-motion')) {
        // Only on an idle test desktop. Reuse the exact application payload
        // verified above, including the original script and sprite sheet.
        const folder = path.join(data, '.local', 'bundled', 'oneko-js', 'assets');
        const moving = await execute(probe, ['--phoenix-motion', player,
          path.join(folder, 'oneko-original.js'), path.join(folder, 'oneko.gif')],
          { cwd: temporary, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 65536 });
        if (!moving.stdout.includes('PASS live simultaneous player and click-through sprite movement and independent cleanup') ||
            !moving.stdout.includes('Phoenix motion observed=96 stable=96 client_ms') ||
            !moving.stdout.includes('Phoenix motion after_client_7ms=96 after_client_16ms=96') ||
            !moving.stdout.includes('Phoenix motion panel_7ms=96 panel_16ms=96 sprite_7ms=96 sprite_16ms=96') ||
            !moving.stdout.includes('Phoenix motion steps=96 aligned_7ms=96 aligned_16ms=96') ||
            !moving.stdout.includes('PASS Phoenix account row aligned original player and retirement'))
          throw Error('Incomplete paired movement or cleanup.');
        console.log(moving.stdout.trim());
      }
      for (const flag of placementChecks) {
        const menu = flag === '--phoenix-menu';
        if (flag === '--phoenix-list') console.log('Keep Phoenix in front and the pointer outside the player.');
        if (menu) console.log('When the test player appears, open a Phoenix device menu overlapping it, then close the menu.');
        const extra = await execute(probe, [flag, player],
          { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
        const required = menu
          ? ['PASS native menu region equals independently measured overlap', 'PASS native menu closed, original panel region restored',
             'PASS standalone popup observer matched native menu bounds and released them']
          : flag === '--phoenix-list'
            ? ['PASS Phoenix list access from player padding and center, same layer and focus restored']
            : ['PASS Phoenix original components reserve distinct space, expand, collapse and reclaim the vacant slot'];
        if (required.some(marker => !extra.stdout.includes(marker))) throw Error('Incomplete native placement check ' + flag);
        console.log(extra.stdout.trim());
      }
    }
    const live = await execute(probe, ['--live', player, observer, listener],
      { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
    if (!live.stdout.includes('PASS accepted paused seeks retire on fresh data, resume or track change') ||
        !live.stdout.includes('PASS Flux live Windows play pause retirement denied-control both formats') ||
        !live.stdout.includes('PASS SpotifyStore live metadata pause identity retirement listeners both formats') ||
        !live.stdout.includes('PASS confirmed native commands pause seek drag play') ||
        !live.stdout.includes('PASS original cover filter brightness hover and restoration') ||
        !live.stdout.includes('PASS original account panel DPI 120 144 192 96 physical pixels and clicks') ||
        !live.stdout.includes('PASS formatted range hover follows original component, no seek or panel uploads, CSS reset and leave') ||
        !live.stdout.includes('PASS captured seek drag readback 30000 to 90000') ||
        !live.stdout.includes('PASS music-live original-component owned-silent-session'))
      throw Error('Incomplete live media and listener results.');
    if (args.includes('--live-media')) {
      const play = await execute(probe, ['--playlist', player],
        { cwd: temporary, env: environment, windowsHide: true, timeout: 45000, maxBuffer: 65536 });
      for (const marker of [
        'PASS playing seeks advance from the accepted position until fresh player data',
        'PASS original next, previous restart and previous track with Windows queue readback',
        'PASS original shuffle on/off and repeat context/track/off, Windows readback and rendered control state',
        'PASS native playlist buttons change pixels and restore their initial appearance',
        'PASS previous preference off changes tracks mid-song and stale seek rejected',
        'PASS playlist session and original controls retired'
      ]) if (!play.stdout.includes(marker)) throw Error('Incomplete live playlist result ' + marker);
      console.log(play.stdout.trim());
    }
    if (!(await readFile(player)).equals(Buffer.from(imported)))
      throw Error('Panel interaction changed the installed plugin.');
    console.log(live.stdout.trim());
  }
  const sharedHost = (await readFile(path.join(project, 'scripts/vencord-tools/host.min.js'), 'utf8')).replaceAll("\r\n", "\n");
  if (!imported.includes('@betterphoenix-host 1') || imported.includes(sharedHost))
    throw Error('The portable importer must use the shared app runtime.');
  if (!imported.includes('@source Vencord') || !imported.includes('vc-spotify-player') ||
      !imported.includes('PlayerComponent.tsx')) throw Error('Portable source import failed.');
  const notice = (await readFile(path.join(temporary, 'NOTICE-BetterPhoenix.txt'), 'utf8')).replaceAll('\r\n', '\n');
  if (!notice.includes(builtins.notices.replaceAll('\r\n', '\n'))) throw Error('Missing bundled plugin license.');
  for (const license of ['vendor/quickjs-ng/LICENSE', 'scripts/vencord-tools/NOTICE.txt', 'vendor/miniz/LICENSE']) {
    const text = (await readFile(path.join(project, license), 'utf8')).replaceAll('\r\n', '\n');
    if (!text.trim() || !notice.includes(text)) throw new Error('Missing license: ' + license);
  }
  const after = await readFile(originalPath).catch(error => { if (error.code === 'ENOENT') return null; throw error; });
  if ((original === null) !== (after === null) || (original && !original.equals(after))) throw new Error('Portable first launch changed checkout appearance settings.');
  passed = true;
  console.log('PASS: portable ZIP extracted by Windows tar, all eleven files verified, bundled plugin and dependency notices verified, standalone EXE created adjacent data, imported original TSX offline, verified read-only event fixtures and preserved checkout settings.');
} finally {
  if (passed) {
    const physical = await realpath(temporary);
    if (path.dirname(physical) !== await realpath(base) || !path.basename(physical).startsWith('portable-')) throw new Error('Refusing verification cleanup outside its owned directory.');
    await rm(physical, { recursive: true, force: false });
  } else console.error('Portable verification evidence retained at ' + temporary);
}
