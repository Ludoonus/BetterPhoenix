// SPDX-License-Identifier: Apache-2.0
// Called only on explicit request, after verifying the repository digest.
// Entry evaluation and start/stop have separate outcomes. A successful
// lifecycle alone says nothing about a plugin's effect on a real client.
import { cp, mkdir, mkdtemp, readFile, writeFile } from 'node:fs/promises';
import path from 'node:path';

const conditional = new Set(['draft', 'registered', 'shortcut', 'voice', 'toolbar']);

export function userpluginReport(entries, standalone, framework, folders) {
  function parse(output) {
    const seen = new Set(), compiled = new Set();
    for (const line of output.trimEnd().split(/\r?\n/)) {
      const [id, status, reason, ...extra] = line.split('\t');
      if (!entries.has(id) || seen.has(id) || extra.length ||
          !(status === 'compiled' && reason === undefined || status === 'blocked' && reason))
        throw Error('Invalid local import result for ' + id);
      seen.add(id);
      if (status === 'compiled') compiled.add(id);
    }
    if (seen.size !== entries.size) throw Error('Incomplete local import report.');
    return compiled;
  }
  const plain = parse(standalone), cached = parse(framework), matched = parse(folders);
  const rows = ['folder\tstandalone\twith_modules\tpackage_vs_repository'];
  for (const id of entries) {
    if (plain.has(id) && !cached.has(id)) throw Error('Verified modules broke ' + id);
    if (!matched.has(id)) throw Error('Package differs from repository for ' + id);
    rows.push([id, plain.has(id) ? 'compiled' : 'blocked',
      cached.has(id) ? 'compiled' : 'blocked', 'identical'].join('\t'));
  }
  return { table: rows.join('\n') + '\n', standalone: plain.size, cached: cached.size, matched: matched.size };
}

// This runs inside the disposable portable check, after both the archive
// hash and original source folder names have been verified.
export async function checkUserplugins({ project, execute, audit, temporary, environment, entries, checkout, repository }) {
  const root = await mkdtemp(path.join(temporary, 'local-import-'));
  const source = path.join(root, '.local');
  await mkdir(source);
  await writeFile(path.join(root, 'Vencord.zip'), repository, { flag: 'wx' });
  const run = async kind => (await execute(audit, ['--audit-vencord-' + kind],
    { cwd: root, env: environment, windowsHide: true, timeout: 180000, maxBuffer: 256 * 1024 })).stdout;
  const bare = await run('files');
  await writeFile(path.join(source, 'vencord-source.zip'), repository, { flag: 'wx' });
  const cached = await run('library');
  const target = path.join(root, 'userplugins');
  await mkdir(target);
  for (const id of entries) {
    if (!/^[\w-][\w.-]*$/.test(id) || id.endsWith('.')) throw Error('Invalid source folder name.');
    await cp(path.join(checkout, 'src', 'plugins', id), path.join(target, id),
      { recursive: true, force: false, errorOnExist: true });
  }
  const result = userpluginReport(entries, bare, cached, await run('folders'));
  const expected = await readFile(path.join(project, 'docs/research/VENCORD_LOCAL.tsv'), 'utf8');
  if (expected.replaceAll('\r\n', '\n') !== result.table)
    throw Error('Review the changed local compilation results in VENCORD_LOCAL.tsv.');
  console.log('PASS Vencord local imports %d standalone, %d with shared files, %d identical folders',
    result.standalone, result.cached, result.matched);
}

export function inventory(output, entries) {
  const rows = new Map();
  let loaded = 0, started = 0, completed = 0, editors = 0, commandPlugins = 0;
  let configurable = 0, partial = 0;
  for (const line of output.split(/\r?\n/)) {
    if (!line) continue;
    const [folder, result, settings, commands, configuration, reason, ...rest] = line.split('\t');
    const setup = conditional.has(result);
    const stop = result === 'completed' || setup;
    if (!entries.has(folder) || rows.has(folder) || rest.length || reason === undefined ||
        (!stop && !['entry', 'start', 'stop'].includes(result)) ||
        !['none', 'available', 'no-visible-fields', 'error'].includes(settings) ||
        !['none', 'controls', 'partial', 'no-controls', 'no-visible-fields', 'needs-source', 'error'].includes(configuration) ||
        (result === 'entry' && configuration !== 'none') ||
        !/^(?:0|[1-9]\d{0,2})$/.test(commands) || Number(commands) > 256 ||
        stop !== (reason === '') ||
        (['entry', 'start'].includes(result) && (settings !== 'none' || commands !== '0')))
      throw Error('Invalid runtime result for ' + folder);
    const entry = result !== 'entry';
    const start = stop || result === 'stop';
    if (entry) loaded++;
    if (start) started++;
    if (stop) completed++;
    if (settings === 'available') editors++;
    if (stop && commands !== '0') commandPlugins++;
    if (configuration === 'controls') configurable++;
    if (configuration === 'partial') partial++;
    const outcome = ok => ok ? 'pass' : 'failed';
    rows.set(folder, [folder, outcome(entry), setup ? result : entry ? outcome(start) : '-', start ? outcome(stop) : '-',
      start ? settings : '-', start ? commands : '-', entry ? configuration : '-', reason.trim() || '-'].join('\t'));
  }
  if (rows.size !== entries.size) throw Error('Missing runtime rows.');
  const table = ['folder\tentry\tstart\tstop\tsettings\tcommands\tconfiguration\tfirst_error', ...Array.from(entries, id => rows.get(id))].join('\n') + '\n';
  return { table, loaded, started, completed, editors, commandPlugins, configurable, partial };
}

// The packaged browser only has an assessment for the exact archive tested.
// Local ZIPs and folders use the normal importer and get no inferred status.
export const runtimeSource = 'f04142a418795d221c2bd267bf6c703a1dcb6c6fd6d7cbf8816de9b392f6ed8f';

function blockedAt(result, reason) {
  if (result === 'entry') return 'importFailed';
  if (result === 'stop') return 'shutdown';
  for (const [pattern, area] of [
    [/No supported native mount/, 'layout'],
    [/No Phoenix user settings connection/, 'account'],
    [/composer connection|connected Phoenix composer/, 'composer'],
    [/Phoenix menu unavailable/, 'menu'],
    [/No Phoenix keyboard connection/, 'keyboard'],
    [/No Phoenix server list connection/, 'servers'],
    [/No Phoenix message connection/, 'messages'],
    [/is unavailable offline|WebSocket is not defined/, 'network'],
    [/Enable .* first or import/, 'dependency']
  ]) if (pattern.test(reason)) return area;
  return 'startup';
}

export function catalogHeader(compiler, runtime) {
  const folders = new Set();
  const [header, ...lines] = compiler.trimEnd().split(/\r?\n/);
  if (header !== 'folder\tcompiler\tfirst_error') throw Error('Expected the source import report.');
  for (const line of lines) {
    const [folder, outcome, ...extra] = line.split('\t');
    if (extra.length || outcome !== 'compiled' || !/^[\w.-]{1,128}$/.test(folder) || folders.has(folder))
      throw Error('Invalid source report row.');
    folders.add(folder);
  }
  if (!folders.size) throw Error('Empty source report.');
  const rows = [];
  const probe = [];
  for (const line of runtime.trimEnd().split(/\r?\n/).slice(1)) {
    const [folder, entry, start, stop, settings, commands, configuration, reason] = line.split('\t');
    const setup = conditional.has(start);
    const result = entry === 'failed' ? 'entry' : start === 'failed' ? 'start' : stop === 'failed' ? 'stop' : setup ? start : 'completed';
    probe.push([folder, result, settings === '-' ? 'none' : settings,
      commands === '-' ? '0' : commands, configuration === '-' ? 'none' : configuration, reason === '-' ? '' : reason].join('\t'));
    const status = result === 'completed' ? 'passed' : setup ? result : blockedAt(result, reason);
    const editor = configuration === 'controls' ? 'controls' : configuration === 'partial' ? 'partial' : 'none';
    rows.push('    {"' + folder + '", Status::' + status + ', ' + (settings === 'available') + ', ' +
      (commands === '-' ? '0' : commands) + ', Editor::' + editor + '},');
  }
  // Enforce the exact test format, including order and lifecycle transitions.
  if (inventory(probe.join('\n'), folders).table !== runtime.replaceAll('\r\n', '\n'))
    throw Error('Review the isolated runtime report before packaging the plugin browser.');
  return [
    '// Generated from the reviewed isolated worker report. No plugin code is evaluated.',
    'static_assert(digest == "' + runtimeSource + '", "Verify the runtime report against the new source archive.");',
    'inline constexpr Assessment assessments[] = {', ...rows, '};', ''
  ].join('\n');
}

export async function desktopCatalog(project) {
  const reports = path.join(project, 'docs', 'research');
  return catalogHeader(
    await readFile(path.join(reports, 'VENCORD_IMPORT.tsv'), 'utf8'),
    await readFile(path.join(reports, 'VENCORD_RUNTIME.tsv'), 'utf8')
  );
}

export function verifyInventory(table, previous, diagnostics = '') {
  if (table === previous) return;
  const old = previous.split('\n');
  const changed = table.split('\n').filter((line, i) => line !== old[i]);
  const names = new Set(changed.map(line => line.split('\t', 1)[0]));
  const details = String(diagnostics).split(/\r?\n/).filter(line => {
    const match = /^Configuration (\S+) failed at /.exec(line);
    return match && names.has(match[1]);
  }).map(line => line.slice(0, 480));
  throw Error(['Review the changed isolated worker results before updating VENCORD_RUNTIME.tsv.',
    ...changed, ...details].join('\n'));
}

export async function checkRuntime({ project, execute, audit, temporary, environment, entries, soakRuntime = false }) {
  const options = { cwd: temporary, env: environment, windowsHide: true, timeout: 180000, maxBuffer: 256 * 1024 };
  const result = await execute(audit, ['--inspect-vencord-runtime'], options);
  const { table, loaded, started, completed, editors, commandPlugins, configurable, partial } = inventory(result.stdout, entries);
  const file = path.join(project, 'docs', 'research', 'VENCORD_RUNTIME.tsv');
  const previous = (await readFile(file, 'utf8')).replaceAll('\r\n', '\n');
  verifyInventory(table, previous, result.stderr);
  console.log('PASS isolated runtime %d entries loaded, %d started, %d stopped, %d settings available, %d command plugins, %d total',
    loaded, started, completed, editors, commandPlugins, entries.size);
  console.log('PASS original settings before activation %d with controls, %d partial', configurable, partial);
  const stress = await execute(audit, [soakRuntime ? '--soak-vencord-settings' : '--stress-vencord-settings'],
    { ...options, timeout: (soakRuntime ? 3_600_000 : 0) + 240_000 });
  if (soakRuntime) {
    const proof = /PASS paced 3600 seconds, 100 hidden and restored settings sessions, no hidden frames, elapsed_ms=(\d+)/.exec(stress.stdout);
    if (!proof || Number(proof[1]) < 3_600_000) throw Error('Incomplete one-hour visibility and resource test.');
  }
  const access = /^accessibility_cleanup created=(\d+) released=(\d+)$/m.exec(stress.stdout);
  if (!access || Number(access[1]) < 4 || access[1] !== access[2])
    throw Error('The external reader did not exercise and release the native accessibility providers.');
  if (!stress.stdout.includes('accessibility_initialization open_before/open_after handles=') ||
      !stress.stdout.includes('runtime_ms median=') ||
      !stress.stdout.includes('windows_idle ms=') ||
      !stress.stdout.includes('accessibility_shutdown stable identity, retired references and worker disconnect') ||
      !stress.stdout.includes('PASS 100 immediate dialog backdrop and timer window retirements') ||
      !stress.stdout.includes('PASS original player 100 fresh JS runtimes settings open dismiss resource bounds'))
    throw Error('Incomplete settings, accessibility or runtime resource test.');
  console.log(stress.stdout.trim());
}
