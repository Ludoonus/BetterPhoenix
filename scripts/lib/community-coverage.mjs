import { createHash } from 'node:crypto';
import { readFile, lstat, writeFile } from 'node:fs/promises';
import path from 'node:path';

export const digest = value => createHash('sha256').update(value).digest('hex');
const raw = 'raw.githubusercontent.com';
const maxSheet = 3 * 1024 * 1024;

function validatePin(pin, source) {
  const { url, bytes, sha256 } = pin;
  const link = new URL(url);
  // Only the reviewed CSS snapshot can name these additional public hosts.
  // Missing references are offline fixtures and are never fetched.
  const themeSite = !source && link.pathname.toLowerCase().endsWith('.css') &&
    (['raw.githack.com', 'lukasvh.codeberg.page', 'discord-mica.pages.dev',
      'bd-aw-theme-pages.arch-box.net'].includes(link.hostname) ||
      (link.hostname === 'rawgit.com' && pin.unavailable === 'missing'));
  const allowed = themeSite || link.hostname === raw || link.hostname === 'cdn.jsdelivr.net' ||
    /^[a-z0-9-]+\.github\.io$/.test(link.hostname);
  if (link.protocol !== 'https:' || !allowed || link.port || link.username || link.password ||
      link.search || link.hash || /[\s\\]/.test(url)) throw Error('Unexpected community source URL.');
  if (source) {
    if (!Number.isSafeInteger(pin.id) || pin.id < 1 || !['theme', 'plugin'].includes(pin.type) ||
        typeof pin.name !== 'string' || !pin.name || /[\r\n\t]|^[=+@-]/.test(pin.name) ||
        link.hostname !== raw || !/^\/[^/]+\/[^/]+\/[0-9a-f]{40}\/.+/.test(link.pathname))
      throw Error('Expected a commit-pinned store entry.');
  } else if (pin.unavailable) {
    if (!['http', 'content', 'size', 'missing'].includes(pin.unavailable) || sha256 || pin.imports)
      throw Error('Invalid unavailable stylesheet.');
    return;
  }
  if (!Number.isInteger(bytes) || bytes < (source ? 1 : 0) || (bytes === 0 && sha256 !== digest('')) ||
      bytes > (source ? 8 * 1024 * 1024 : maxSheet) ||
      !/^[a-f0-9]{64}$/.test(sha256)) throw Error('Invalid community source size or SHA-256.');
}

export function verifyManifest({ sources, stylesheets }) {
  const ids = new Set(), urls = new Set();
  for (const entry of sources) {
    validatePin(entry, true);
    if (ids.has(entry.id) || entry.unavailable || (entry.type === 'plugin' && entry.imports))
      throw Error('Invalid or duplicate store ID.');
    ids.add(entry.id);
  }
  for (const sheet of stylesheets) {
    validatePin(sheet, false);
    if (urls.has(sheet.url)) throw Error('Duplicate stylesheet.');
    urls.add(sheet.url);
  }
  for (const entry of [...sources, ...stylesheets]) {
    if (entry.type === 'plugin' || entry.unavailable) continue;
    if (!Array.isArray(entry.imports) || entry.imports.some(i => !Number.isInteger(i) || !stylesheets[i]))
      throw Error('Invalid stylesheet reference.');
  }
}

export function importsFor(entry, stylesheets) {
  const seen = new Set(), sheets = [], missing = [];
  let unavailable = 0;
  function visit(i) {
    if (seen.has(i)) return;
    seen.add(i);
    const sheet = stylesheets[i];
    if (sheet.unavailable) {
      unavailable++;
      if (sheet.unavailable === 'missing') missing.push(sheet);
      return;
    }
    sheets.push(sheet);
    sheet.imports.forEach(visit);
  }
  entry.imports.forEach(visit);
  return { sheets, unavailable, missing };
}

export const cacheName = pin => pin.id ? pin.id + '.source' : digest(pin.url) + '.sheet';

function verifyBytes(bytes, pin) {
  if (bytes.length !== pin.bytes || digest(bytes) !== pin.sha256)
    throw Error('Snapshot differs from pin for ' + cacheName(pin));
  return bytes;
}

// The manifest is validated before any reads. Never follow a URL found in an
// addon, import a script, or pass unverified source to a compiler.
export async function snapshot(dir, pin, download = false) {
  const file = path.join(dir, cacheName(pin));
  let stat;
  try { stat = await lstat(file); } catch (e) { if (e.code !== 'ENOENT') throw e; }
  if (stat) {
    if (!stat.isFile() || stat.size !== pin.bytes) throw Error('Invalid cached file ' + cacheName(pin));
    return verifyBytes(await readFile(file), pin);
  }
  if (!download) throw Error('Missing snapshot ' + cacheName(pin) + '. Run again with --fetch.');
  const res = await fetch(pin.url, { redirect: 'error', credentials: 'omit', signal: AbortSignal.timeout(20000) });
  if (!res.ok) {
    await res.body?.cancel();
    throw Error('HTTP ' + res.status + ' for ' + cacheName(pin));
  }
  let bytes = 0;
  const pieces = [];
  for await (const chunk of res.body) {
    bytes += chunk.length;
    if (bytes > pin.bytes) throw Error('Snapshot exceeds pin for ' + cacheName(pin));
    pieces.push(chunk);
  }
  const content = verifyBytes(Buffer.concat(pieces), pin);
  await writeFile(file, content, { flag: 'wx' });
  return content;
}

export const roles = ['rail', 'sidebar', 'chat', 'cards', 'accent', 'border', 'text', 'muted'];

export function hasTranslation(result) {
  return !!(result && !result.error && (result.roles || result.image || result.link ||
    result.field || result.extensionSelectors || result.controlSelectors || (result.panelSelectors && !result.panelLimited)));
}

const cssModes = ['dark', 'light', 'darker', 'midnight'];

// Compare role assignments and rendered color values. An unavailable
// compilation has no count. A valid panel-only theme has a count of zero.
export function modeRow(entry, source, result) {
  const row = { id: entry.id, name: entry.name, source };
  const signatures = new Set();
  for (const mode of cssModes) {
    const data = result?.[mode];
    if (data === null) { row[mode] = '-'; continue; }
    if (!Number.isInteger(data?.roles) || data.roles < 0 || data.roles > 255 ||
        !Array.isArray(data.colors) || data.colors.length !== roles.length ||
        data.colors.some(value => !/^#[0-9a-f]{6}(?:[0-9a-f]{2})?$/i.test(value)))
      throw Error('Invalid theme mode result for ' + entry.id + ' ' + mode);
    const mapped = data.colors.map((color, i) => data.roles & (1 << i) ? color.toLowerCase() : '-');
    signatures.add(mapped.join(','));
    row[mode] = mapped.filter(color => color !== '-').length;
  }
  row.variants = signatures.size;
  return row;
}

export function modeTable(rows) {
  const columns = ['id', 'name', 'source', ...cssModes, 'variants'];
  return [columns.join('\t'), ...rows.map(row => columns.map(k => row[k]).join('\t'))].join('\n') + '\n';
}

export function modeTotals(rows) {
  const valid = (row, mode) => row[mode] !== '-';
  return {
    themes: rows.length,
    compared: rows.filter(row => cssModes.filter(mode => valid(row, mode)).length >= 2).length,
    multiplePalettes: rows.filter(row => row.variants > 1).length,
    extraColors: rows.filter(row => valid(row, 'dark') && cssModes.some(mode => valid(row, mode) && row[mode] > row.dark)).length,
    anyPalette: rows.filter(row => cssModes.some(mode => row[mode] > 0)).length,
    ...Object.fromEntries(cssModes.map(mode => [mode, rows.filter(row => valid(row, mode)).length])),
  };
}

export function themeRow(entry, local, linked, missing) {
  const useLinked = hasTranslation(linked);
  const best = useLinked ? linked : local;
  const colors = roles.filter((_, i) => best.roles & (1 << i)).join(',');
  const retained = (best.extensionSelectors || 0) + (best.controlSelectors || 0);
  const status = result => !result ? '-' : result.error || (hasTranslation(result) ? 'partial' : 'empty');
  return {
    id: entry.id, type: entry.type, name: entry.name,
    local: status(local), linked: status(linked), missing,
    colors: colors || '-', panels: retained ? 'limited:' + retained
      : best.panelLimited ? 'limited' : best.panelSelectors ?? 0,
    image: best.gradient ? 'gradient' : best.image ? 'image' : '-',
    edges: ['link', 'field'].filter(key => best[key]).join(',') || '-',
    loaded: linked?.imports ?? 0, skipped: best.skipped ?? '-',
  };
}

export function pluginRow(entry, result, text) {
  // Text matches help prioritize shared dependencies. They never count as API support.
  const libraries = ['BDFDB_Global', 'ZeresPluginLibrary'].filter(name => text.includes(name));
  return {
    id: entry.id, type: entry.type, name: entry.name,
    metadata: result.metadata ? 'pass' : 'fail', syntax: result.syntax ? 'pass' : 'fail',
    mentions: libraries.join(',') || '-',
  };
}

export function table(rows) {
  const columns = ['id', 'type', 'name', 'metadata', 'syntax', 'mentions', 'local', 'linked',
    'missing', 'loaded', 'colors', 'panels', 'image', 'edges', 'skipped'];
  return [columns.join('\t'), ...rows.map(row => columns.map(k => row[k] ?? '-').join('\t'))].join('\n') + '\n';
}

export function totals(rows) {
  const plugins = rows.filter(row => row.type === 'plugin');
  const themes = rows.filter(row => row.type === 'theme');
  return {
    plugins: plugins.length,
    metadata: plugins.filter(row => row.metadata === 'pass').length,
    syntax: plugins.filter(row => row.syntax === 'pass').length,
    themes: themes.length,
    local: themes.filter(row => row.local === 'partial').length,
    linked: themes.filter(row => row.linked === 'partial').length,
    partial: themes.filter(row => row.local === 'partial' || row.linked === 'partial').length,
    colors: themes.filter(row => row.colors !== '-').length,
    roles: themes.reduce((n, row) => n + (row.colors === '-' ? 0 : row.colors.split(',').length), 0),
    panels: themes.filter(row => row.panels > 0).length,
    limited: themes.filter(row => String(row.panels).startsWith('limited')).length,
    retained: themes.filter(row => String(row.panels).startsWith('limited:')).length,
    images: themes.filter(row => row.image !== '-').length,
  };
}

export function pluginFilename(entry) {
  const name = decodeURIComponent(new URL(entry.url).pathname.split('/').at(-1));
  // Native test arguments must be single filenames on every Windows code page.
  if (/^[A-Za-z0-9_][A-Za-z0-9_. (+)-]{0,139}\.plugin\.js$/.test(name) &&
      !/^(con|prn|aux|nul|(?:com|lpt)[0-9])\./i.test(name)) return name;
  return entry.id + '.plugin.js';
}

const panelResults = ['evaluate', 'absent', 'rejected', 'layout', 'close', 'controls', 'library-controls', 'switch-controls', 'text', 'empty'];

export function runtimeResult(entry, result, text) {
  const { stage, cause, pending, settings, panel } = result;
  if (!panelResults.includes(panel)) throw Error('Invalid settings panel result.');
  if (!['evaluate', 'contract', 'start', 'waiting', 'completed', 'draft', 'registered', 'stop'].includes(stage) ||
      !/^[a-z-]{1,24}$/.test(cause) || !Number.isInteger(pending) || pending < 0 || pending > 128 ||
      typeof settings !== 'boolean' || (['draft', 'registered'].includes(stage) && (pending !== 0 || cause !== 'none')))
    throw Error('Invalid lifecycle result.');
  // A working library installer or error dialog is not the add-on's functionality.
  const mentions = pluginRow(entry, {}, text).mentions;
  return { id: entry.id, name: entry.name, stage, cause, pending,
    settings: settings ? 'declared' : '-', mentions, panel };
}

export function runtimeTable(rows) {
  const fields = ['id', 'name', 'stage', 'cause', 'pending', 'settings', 'mentions', 'panel'];
  return [fields.join('\t'), ...rows.map(row => fields.map(key => row[key]).join('\t'))].join('\n') + '\n';
}

// The manager bundles only a source identity and a test outcome. No add-on
// code, remote description or report text belongs in a generated C++ file.
function reportRows(text, header, entries) {
  const [first, ...lines] = text.trimEnd().split(/\r?\n/);
  if (first !== header.trimEnd() || lines.length !== entries.length)
    throw Error('Community report needs to be regenerated.');
  const keys = first.split('\t');
  return entries.map((entry, i) => {
    const fields = lines[i].split('\t');
    const row = Object.fromEntries(keys.map((k, n) => [k, fields[n]]));
    if (fields.length !== keys.length || row.id !== String(entry.id) || row.name !== entry.name ||
        ('type' in row && row.type !== entry.type)) throw Error('Outdated community report row.');
    return row;
  });
}

// Keep installer dialogs out of the settings tests. A draft worker must
// register and release a real command before its live editor is eligible.
export function switchModes(row) {
  const draft = row.stage === 'draft' || row.stage === 'registered';
  const library = row.panel === 'library-controls';
  const field = row.panel === 'switch-controls';
  // Source mentions can come from release notes. Only an observed settings
  // switch, an initialized editor provider or a registered action can supply
  // independent evidence when a library is mentioned.
  if (row.mentions !== '-' && !library && !field && !draft) return [];
  const modes = library || field || row.panel === 'controls' ? ['disabled'] : [];
  // Some live plugins set up their controls inside start().
  if ((draft || (!library && row.stage === 'completed')) && row.settings === 'declared') modes.push('running');
  return modes;
}

const outcomes = new Set(['persisted', 'no-switch', 'rejected', 'unavailable', 'layout', 'state', 'focus',
  'changed-layout', 'change', 'reset', 'close', 'storage', 'start', 'stop', 'startup-dialog']);

export const isSwitchOutcome = value => outcomes.has(value);

export function switchTable(rows) {
  const lines = ['id\tname\tsha256\tdisabled\trunning'];
  for (const { id, name, sha256, disabled = '-', running = '-' } of rows) {
    if ((disabled === '-' && running === '-') || (disabled !== '-' && !outcomes.has(disabled)) ||
        (running !== '-' && !outcomes.has(running)))
      throw Error('Unknown switch result.');
    lines.push([id, name, sha256, disabled, running].join('\t'));
  }
  return lines.join('\n') + '\n';
}

function switchResults(text, plugins, tests) {
  const eligible = plugins.filter((_, index) => switchModes(tests[index]).length);
  const rows = reportRows(text, switchTable([]), eligible);
  const tested = new Map();
  let i = 0;
  for (const test of tests) {
    const modes = switchModes(test);
    if (!modes.length) continue;
    const { id, sha256, disabled, running } = rows[i++];
    if (sha256 !== eligible[i-1].sha256 ||
        (modes.includes('disabled') ? !outcomes.has(disabled) : disabled !== '-') ||
        (modes.includes('running') ? !outcomes.has(running) : running !== '-'))
      throw Error('Outdated switch trial.');
    tested.set(id, [disabled, running]);
  }
  return tested;
}

function trial(value) {
  if (!value || value === '-') return 'untested';
  if (value === 'persisted') return 'saved';
  if (value === 'no-switch') return 'noSwitch';
  if (value === 'reset') return 'reset';
  return 'unconfirmed';
}

export function communityHeader(manifest, coverage, runtime, switches, recovered = new Set()) {
  verifyManifest(manifest);
  const { sources } = manifest;
  const results = reportRows(coverage, table([]), sources);
  const plugins = sources.filter(s => s.type === 'plugin');
  const tests = reportRows(runtime, runtimeTable([]), plugins);
  const trials = switches === undefined ? new Map() : switchResults(switches, plugins, tests);
  const stages = { evaluate: 'failed', contract: 'failed', start: 'failed',
    waiting: 'waiting', draft: 'draft', registered: 'registered', completed: 'started', stop: 'cleanup' };
  let next = 0;
  // Names are display data. Emit fixed-width UTF-16 escapes only so a
  // quote, backslash or non-ASCII name cannot change the generated header.
  const wideName = name => {
    if (typeof name !== 'string' || name.length > 128 || !name.trim() || /[\u0000-\u001f\u007f]/.test(name))
      throw Error('Invalid catalog display name.');
    return 'L"' + name.split('').map(ch => '\\x' + ch.charCodeAt(0).toString(16).padStart(4, '0')).join('') + '"';
  };
  const entries = sources.map(({ id, type, url, name }, i) => {
    const row = results[i];
    const link = new URL(url);
    if (url !== link.href || !/^\/(?:[a-z0-9._()+/-]|%20)+$/i.test(link.pathname))
      throw Error('Unsupported catalog path.');
    const theme = type === 'theme';
    let state, panel = 'untested';
    if (theme) {
      state = recovered.has(sources[i].sha256) ? 'repository' :
        row.local === 'partial' ? 'local' : row.linked === 'partial' ? 'linked' : 'empty';
    } else {
      const test = tests[next++];
      if (!Object.hasOwn(stages, test.stage) || test.mentions !== row.mentions || !panelResults.includes(test.panel))
        throw Error('Invalid plugin test outcome.');
      state = test.stage === 'completed' && test.mentions !== '-' ? 'library' : stages[test.stage];
      // An external library prompt can expose its own buttons. Do not promote it as a plugin editor.
      // The disabled loader attests this only for an original editor whose
      // instance was initialized by its library provider.
      if (test.panel === 'library-controls') panel = 'libraryControls';
      else if (test.panel === 'switch-controls') panel = 'controls';
      else if (test.mentions === '-') panel = test.panel === 'controls' ? 'controls' : test.panel === 'text' ? 'textOnly' : 'unavailable';
    }
    const [disabled, running] = trials.get(String(id)) ?? [];
    return { id, line: '    {' + id + ', "' + link.pathname + '", ' + theme + ', Result::' + state +
      ', Panel::' + panel + ', Trial::' + trial(disabled) + ', Trial::' + trial(running) + ', ' + wideName(name) + '},' };
  });
  entries.sort((a, b) => a.id - b.id);
  return ['inline constexpr Assessment assessments[] = {', ...entries.map(e => e.line), '};', ''].join('\n');
}

// Recover only from the same repository and immutable revision as the
// selected theme. The inventory names source imports and expected bytes.
// It cannot nominate a different download service or a floating branch.
export function repositoryStyles(manifest, snapshots) {
  verifyManifest(manifest);
  const entries = new Map(manifest.sources.filter(source => source.type === 'theme').map(source => [source.id, source]));
  const bySource = new Set();
  const items = [];
  for (const { id, source, styles } of snapshots) {
    const entry = entries.get(id);
    if (!entry || entry.sha256 !== source || bySource.has(source) ||
        !Array.isArray(styles) || !styles.length || styles.length > 64)
      throw Error('Invalid theme revision for repository CSS.');
    bySource.add(source);
    const [, owner, repo, revision] = new URL(entry.url).pathname.split('/');
    if (!/^[a-z0-9-]+$/i.test(owner) || !/^[a-z0-9_.-]+$/i.test(repo) || !/^[a-f0-9]{40}$/.test(revision))
      throw Error('Invalid repository path for CSS.');
    const roots = [
      'https://' + owner.toLowerCase() + '.github.io/' + repo + '/',
      'https://rawgit.com/' + owner + '/' + repo + '/master/'
    ];
    const seen = new Set();
    let linked = false;
    let total = entry.bytes;
    for (const { url, bytes, sha256 } of styles) {
      const prefix = roots.find(value => typeof url === 'string' && url.startsWith(value));
      const file = prefix && url.slice(prefix.length);
      if (!file || url.length > 1024 || !/^[a-z0-9_.+/-]+\.css$/i.test(file) ||
          file.split('/').some(part => !part || part === '.' || part === '..') ||
          new URL(url).href !== url || seen.has(url))
        throw Error('Repository CSS must match a unique path in the theme repository.');
      if (!Number.isSafeInteger(bytes) || bytes < 1 || (total += bytes) > maxSheet ||
          typeof sha256 !== 'string' || !/^[a-f0-9]{64}$/.test(sha256))
        throw Error('Invalid repository stylesheet size or digest.');
      seen.add(url);
      const root = entry.imports.map(index => manifest.stylesheets[index]).find(item => item.url === url);
      if (root && !['missing', 'http'].includes(root.unavailable))
        throw Error('A working theme import must keep its original source.');
      if (root) linked = true;
      items.push({ source, url, bytes, sha256, path: '/' + [owner, repo, revision, file].join('/') });
    }
    if (!linked) throw Error('Repository CSS requires an unavailable entry import.');
  }
  return items;
}

function repositoryHeader(items) {
  if (!items.length) throw Error('Expected recovered theme stylesheets.');
  return ['inline constexpr RepositoryStyle repositoryStyles[] = {', ...items.map(item =>
    '    {L"' + item.source + '", "' + item.url + '", "' + item.path + '", ' +
      item.bytes + ', L"' + item.sha256 + '"},'), '};', ''].join('\n');
}

export async function desktopCommunityCatalog(project) {
  const load = filename => readFile(path.join(project, 'docs/research', filename), 'utf8');
  const manifest = JSON.parse(await load('community-sources.json'));
  const styles = repositoryStyles(manifest, JSON.parse(await load('repository-styles.json')));
  return communityHeader(manifest,
    await load('COMMUNITY_COVERAGE.tsv'), await load('BETTERDISCORD_RUNTIME.tsv'),
    await load('BETTERDISCORD_SETTINGS.tsv'), new Set(styles.map(item => item.source))) + repositoryHeader(styles);
}
