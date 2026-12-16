import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import path from 'node:path';
import os from 'node:os';
import { cacheName, communityHeader, repositoryStyles, digest, hasTranslation, importsFor, pluginRow, snapshot, table, themeRow, runtimeResult, runtimeTable, pluginFilename,
  totals, verifyManifest, switchTable, switchModes, modeRow, modeTable, modeTotals } from '../scripts/lib/community-coverage.mjs';

const research = url => readFile(new URL('../docs/research/' + url, import.meta.url), 'utf8');
const manifest = JSON.parse(await research('community-sources.json'));
const example = manifest.sources.find(s => s.type === 'theme');
const addon = manifest.sources.find(s => s.type === 'plugin');

test('each pinned original has a unique baseline row, including unavailable themes', async () => {
  verifyManifest(manifest);
  const rows = (await research('COMMUNITY_COVERAGE.tsv')).trimEnd().split(/\r?\n/).slice(1);
  assert.deepEqual(rows.map(r => r.split('\t').slice(0, 3)),
    manifest.sources.map(s => [String(s.id), s.type, s.name]));
  assert.equal(manifest.sources.filter(s => s.type === 'plugin').length, 221);
  assert.equal(manifest.sources.filter(s => s.type === 'theme').length, 112);
  assert.equal(manifest.stylesheets.filter(s => !s.unavailable).length, 315);
});

test('community downloads require fixed, bounded pins on approved public hosts', () => {
  const verify = patch => verifyManifest({ sources: [{ ...addon, ...patch }], stylesheets: [] });
  verify({});
  for (const patch of [
    { id: '../unsafe' }, { name: '=expression' }, { bytes: 1e9 }, { sha256: 'a'.repeat(63) },
    { url: addon.url.replace(/[a-f0-9]{40}/, 'main') }, { url: addon.url.replace('https:', 'http:') },
    { url: addon.url.replace('raw.', 'account@raw.') }, { url: addon.url.replace('.com/', '.com.invalid/') },
    { url: addon.url + '?extra' }, { url: addon.url + '#ignored' },
  ]) assert.throws(() => verify(patch));
  assert.throws(() => verifyManifest({ sources: [addon, addon], stylesheets: [] }));
  assert.throws(() => verifyManifest({ sources: [{ ...example, imports: [-1] }], stylesheets: [] }));
});

test('linked CSS inventory separates reviewed missing files from empty sheets and transport errors', () => {
  const links = [
    { url: 'https://example.github.io/a.css', unavailable: 'missing' },
    { url: 'https://example.github.io/b.css', unavailable: 'http' },
    { url: 'https://example.github.io/c.css', bytes: 0, sha256: digest(''), imports: [0] },
  ];
  const root = { ...example, imports: [2, 1, 0] };
  verifyManifest({ sources: [root], stylesheets: links });
  assert.deepEqual(importsFor(root, links), { sheets: [links[2]], unavailable: 2, missing: [links[0]] });
  assert.throws(() => verifyManifest({ sources: [{ ...addon, bytes: 0 }], stylesheets: [] }));
  assert.throws(() => verifyManifest({ sources: [], stylesheets: [{ ...links[2], sha256: digest('x') }] }));
  for (const host of ['rawgit.com', 'raw.githack.com.example.com', 'other.pages.dev'])
    assert.throws(() => verifyManifest({ sources: [], stylesheets: [{ ...links[2], imports: [], url: 'https://' + host + '/x.css' }] }));
});

test('cached bytes are checked before inspection and never overwritten', async t => {
  const dir = await mkdtemp(path.join(os.tmpdir(), 'source-pins-'));
  t.after(() => rm(dir, { recursive: true, force: true }));
  const pin = { ...addon, bytes: 3, sha256: digest('abc') };
  await assert.rejects(snapshot(dir, pin), /Missing/);
  const filename = path.join(dir, cacheName(pin));
  await writeFile(filename, 'abc');
  assert.equal(String(await snapshot(dir, pin)), 'abc');
  await writeFile(filename, 'bad');
  await assert.rejects(snapshot(dir, pin, true), /differs/);
  assert.equal(await readFile(filename, 'utf8'), 'bad');
});

test('nested CSS snapshots preserve order, cap cycles and count missing sources once', () => {
  const pins = [{ imports: [1, 2] }, { imports: [0, 2] }, { unavailable: 'size' }];
  assert.deepEqual(importsFor({ imports: [0, 1, 2] }, pins), { sheets: pins.slice(0, 2), unavailable: 1, missing: [] });
});

test('the report distinguishes syntactic validity, fallback, truncation and partial output', () => {
  const js = pluginRow(addon, { metadata: true, syntax: false }, 'BDFDB_Global');
  const local = { roles: 65, panelSelectors: 1 };
  const limited = { panelSelectors: 42, panelLimited: 1 };
  assert.equal(hasTranslation(limited), false);
  const retained = themeRow(example, { ...limited, extensionSelectors: 7 }, null, 0);
  assert.equal(retained.panels, 'limited:7');
  assert.equal(totals([retained]).retained, 1);
  assert.equal(retained.local, 'partial');
  const shared = themeRow(example, { ...limited, controlSelectors: 4 }, null, 0);
  assert.equal(shared.panels, 'limited:4');
  assert.equal(shared.local, 'partial');
  assert.equal(themeRow(example, { ...limited, extensionSelectors: 2, controlSelectors: 3 }, null, 0).panels, 'limited:5');
  const fallback = themeRow(example, local, { error: 'missing-import' }, 1);
  assert.equal(fallback.linked, 'missing-import');
  assert.equal(fallback.colors, 'rail,text');
  const over = themeRow(example, local, { error: 'size-limit' }, 0);
  assert.equal(over.linked, 'size-limit');
  assert.equal(over.local, 'partial');
  assert.equal(over.colors, fallback.colors);
  const linked = themeRow(example, local, { ...limited, image: 1, imports: 3 }, 0);
  assert.equal(linked.colors, '-');
  const summary = totals([js, fallback, linked]);
  assert.deepEqual(summary, { plugins: 1, metadata: 1, syntax: 0, themes: 2, local: 2,
    linked: 1, partial: 2, colors: 1, roles: 2, panels: 1, limited: 1, retained: 0, images: 1 });
  assert.match(table([js]), /pass\tfail\tBDFDB_Global/);
});

test('the isolated lifecycle table covers all plugins without confusing missing dependencies for support', async () => {
  const rows = (await research('BETTERDISCORD_RUNTIME.tsv')).trimEnd().split(/\r?\n/).slice(1);
  const plugins = manifest.sources.filter(source => source.type === 'plugin');
  assert.deepEqual(rows.map(r => r.split('\t').slice(0, 2)), plugins.map(s => [String(s.id), s.name]));
  for (const line of rows) {
    const [, , stage, cause, pending, , , panel] = line.split('\t');
    assert.match(panel, /^(?:evaluate|absent|rejected|layout|close|controls|library-controls|switch-controls|text|empty)$/);
    assert.match(stage, /^(?:evaluate|start|stop|waiting|contract|completed|draft|registered)$/);
    if (['completed', 'draft', 'registered'].includes(stage)) assert.equal(cause + pending, 'none0');
    if (stage === 'waiting') assert.ok(Number(pending) > 0);
  }
  const sample = { stage: 'completed', cause: 'none', pending: 0, settings: true, panel: 'controls' };
  const row = runtimeResult(addon, sample, 'window.BDFDB_Global');
  assert.equal(row.mentions, 'BDFDB_Global');
  assert.equal(row.settings, 'declared');
  assert.equal(row.panel, 'controls');
  assert.throws(() => runtimeResult(addon, { ...sample, panel: 'shell-only' }, ''));
  assert.throws(() => runtimeResult(addon, { ...sample, stage: 'compatible' }, ''));
  const action = { ...sample, stage: 'draft', panel: 'library-controls' };
  assert.deepEqual(switchModes(runtimeResult(addon, action, 'BDFDB_Global')), ['disabled', 'running']);
  assert.throws(() => runtimeResult(addon, { ...action, pending: 1 }, ''));
  assert.throws(() => runtimeResult(addon, { ...action, cause: 'menu' }, ''));
  assert.throws(() => runtimeResult(addon, { ...sample, cause: 'plugin\noutput' }, ''));
  assert.equal(runtimeTable([row]).split('\n').length, 3);
});

test('the runtime probe only stages plain plugin filenames, with a safe fallback', () => {
  const path = leaf => pluginFilename({ id: 42, url: 'https://example.org/' + leaf });
  assert.equal(path('A%20Plugin.plugin.js'), 'A Plugin.plugin.js');
  for (const invalid of ['con.plugin.js','dir%2ffile.plugin.js','%2e%2e%5cfile.plugin.js','X.js','-switch.plugin.js'])
    assert.equal(path(invalid), '42.plugin.js');
});

test('recovery maps only exact original entry hashes to styles from the same GitHub revision', async () => {
  const pins = JSON.parse(await research('repository-styles.json'));
  const files = repositoryStyles(manifest, pins);
  assert.equal(files.length, pins.flatMap(pin => pin.styles).length);
  assert.ok(files.length > 0);
  for (const file of files) {
    const entry = manifest.sources.find(source => source.sha256 === file.source);
    const prefix = new URL(entry.url).pathname.split('/').slice(0, 4).join('/') + '/';
    assert.ok(file.path.startsWith(prefix));
    assert.equal(file.path.split('/').at(-1), new URL(file.url).pathname.split('/').at(-1));
    assert.match(file.sha256, /^[a-f0-9]{64}$/);
  }
  const pin = pins[0];
  assert.throws(() => repositoryStyles(manifest, [pin, pin]));
  assert.throws(() => repositoryStyles(manifest, [{ ...pin, source: '0'.repeat(64) }]));
  const [style] = pin.styles;
  const attempt = patch => repositoryStyles(manifest, [{ ...pin, styles: [{ ...style, ...patch }] }]);
  for (const url of ['https://other.example/theme.css', style.url + '?x', style.url + '#link',
    style.url.replace(/[^/]*$/, '../file.css'), style.url.replace(/[^/]*$/, '"x.css'),
    style.url.replace(/[^/]*$/, '%2Ffile.css'), style.url.replace(/\.css$/, '.js')])
    assert.throws(() => attempt({ url }));
  for (const bytes of [0, -1, 0.5, 3 * 1024 * 1024]) assert.throws(() => attempt({ bytes }));
  assert.throws(() => attempt({ sha256: 'bad' }));
  assert.throws(() => repositoryStyles(manifest, [{ ...pin, styles: [style, style] }]));
  assert.throws(() => attempt({ url: style.url.replace(/[^/]*$/, 'unlisted.css') }));
});

test('store labels are tied to pinned paths, validated results and exact source identities', async () => {
  const coverage = await research('COMMUNITY_COVERAGE.tsv');
  const runtime = await research('BETTERDISCORD_RUNTIME.tsv');
  const switches = await research('BETTERDISCORD_SETTINGS.tsv');
  const header = communityHeader(manifest, coverage, runtime, switches);
  assert.throws(() => communityHeader(manifest, coverage, runtime, switches.replace(/\t[a-f0-9]{64}\t/, '\twrong-hash\t')));
  assert.throws(() => communityHeader(manifest, coverage, runtime, switches.replace('persisted', 'constructor')));
  assert.throws(() => communityHeader(manifest, coverage, runtime, switches.slice(0, -55)));
  const lines = header.trim().split('\n').slice(1, -1);
  assert.equal(lines.length, manifest.sources.length);
  const sorted = manifest.sources.slice().sort((a, b) => a.id - b.id);
  for (const [i, line] of lines.entries()) {
    assert.ok(line.startsWith('    {' + sorted[i].id + ', "' + new URL(sorted[i].url).pathname + '", ' +
      (sorted[i].type === 'theme') + ', Result::'));
    assert.match(line, /Result::(local|linked|empty|library|started|draft|registered|failed|waiting|cleanup), Panel::(controls|libraryControls|unavailable|textOnly|untested)(?:, Trial::(?:untested|noSwitch|saved|reset|unconfirmed)){2}, L"(?:\\x[0-9a-f]{4})+"\},$/);
    const label = line.match(/L"([^"]+)"/)[1].replace(/\\x([0-9a-f]{4})/g,
      (_, unit) => String.fromCharCode(parseInt(unit, 16)));
    assert.equal(label, sorted[i].name);
  }
  assert.throws(() => communityHeader(manifest, coverage, runtime.replace(/\tcompleted\t/, '\tconstructor\t')));
  assert.throws(() => communityHeader(manifest, coverage.replace('\n', '\n77'), runtime));
  assert.throws(() => communityHeader(manifest, coverage, runtime.slice(0, -30)));
  assert.throws(() => communityHeader(manifest, coverage, runtime.replace(/\tcontrols\r?\n/, '\tconstructor\n')));
  const unsafe = structuredClone(manifest);
  unsafe.sources[0].url += '"';
  assert.throws(() => communityHeader(unsafe, coverage, runtime));
});

test('a library reference or linked-only theme is distinct from a local result', () => {
  const subset = { sources: [addon, { ...example, imports: [] }], stylesheets: [] };
  for (const [text, expected] of [['', 'started'], ['BDFDB_Global', 'library']]) {
    const results = table([pluginRow(addon, { metadata: true, syntax: true }, text),
      themeRow(example, {}, { roles: 1, imports: 1 }, 0)]);
    const tests = runtimeTable([runtimeResult(addon,
      { stage: 'completed', cause: 'none', pending: 0, settings: false, panel: 'controls' }, text)]);
    const header = communityHeader(subset, results, tests);
    const panel = expected === 'library' ? 'untested' : 'controls';
    assert.ok(header.includes('false, Result::' + expected + ', Panel::' + panel + ', Trial::untested, Trial::untested, L"'));
    assert.ok(header.includes('true, Result::linked, Panel::untested, Trial::untested, Trial::untested, L"'));
    if (expected === 'library') {
      const editor = communityHeader(subset, results, tests.replace('\tcontrols\n', '\tlibrary-controls\n'));
      assert.ok(editor.includes('false, Result::library, Panel::libraryControls, Trial::untested, Trial::untested, L"'));
    }
  }
});

test('a switch trial belongs to one exact editor and startup mode', () => {
  const manifest = { sources: [addon], stylesheets: [] };
  const source = 'window.BDFDB_Global';
  const results = table([pluginRow(addon, { metadata: true, syntax: true }, source)]);
  const data = { stage: 'completed', cause: 'none', pending: 0, settings: true, panel: 'controls' };
  const prompt = runtimeResult(addon, data, source);
  assert.deepEqual(switchModes(prompt), []);
  const field = { ...prompt, panel: 'switch-controls' };
  assert.deepEqual(switchModes(field), ['disabled', 'running']);
  assert.deepEqual(switchModes({ ...field, stage: 'start' }), ['disabled']);
  assert.deepEqual(switchModes({ ...field, settings: '-' }), ['disabled']);
  assert.deepEqual(switchModes({ ...field, stage: 'draft' }), ['disabled', 'running']);
  const verified = { ...prompt, panel: 'library-controls' };
  assert.deepEqual(switchModes(verified), ['disabled']);
  assert.deepEqual(switchModes({ ...prompt, mentions: '-' }), ['disabled', 'running']);
  const active = { ...prompt, mentions: '-', panel: 'rejected' };
  assert.deepEqual(switchModes(active), ['running']);
  assert.deepEqual(switchModes({ ...active, stage: 'start' }), []);
  assert.deepEqual(switchModes({ ...active, settings: '-' }), []);
  assert.deepEqual(switchModes({ ...active, mentions: 'BDFDB_Global' }), []);
  const trial = switchTable([{ ...addon, disabled: 'persisted' }]);
  const render = (row, text) => communityHeader(manifest, results, runtimeTable([row]), text);
  assert.match(render(verified, trial), /Panel::libraryControls, Trial::saved, Trial::untested/);
  assert.throws(() => render(prompt, trial));
  const checked = switchTable([{ ...addon, disabled: 'persisted', running: 'reset' }]);
  assert.match(render(field, checked), /Result::library, Panel::controls, Trial::saved, Trial::reset/);
  assert.throws(() => render(field, trial));
  assert.throws(() => render(verified, switchTable([{ ...addon, disabled: 'reset', running: 'persisted' }])));
  assert.throws(() => switchTable([{ ...addon, disabled: 'not tested' }]));
  assert.throws(() => switchTable([{ ...addon }]));
  const plain = table([pluginRow(addon, { metadata: true, syntax: true }, '')]);
  const forActive = trials => communityHeader(manifest, plain, runtimeTable([active]), switchTable(trials));
  assert.match(forActive([{ ...addon, running: 'persisted' }]), /Panel::unavailable, Trial::untested, Trial::saved/);
  assert.throws(() => forActive([{ ...addon, disabled: 'persisted' }]));
  assert.throws(() => forActive([{ ...addon, disabled: 'persisted', running: 'reset' }]));
});

test('the mode report counts mapped roles, unavailable modes and unique palettes separately', () => {
  const color = (roles, first, second) => ({ roles, colors: [first, second, ...Array(6).fill('#eeeeee')] });
  const modes = {
    dark: color(1, '#abCDEF', '#112233'), light: color(1, '#ABCDEF', '#456789'),
    darker: null, midnight: color(3, '#abcdefff', '#01020304'),
  };
  const a = modeRow(example, 'linked', modes);
  const b = modeRow(example, 'local', { ...modes, dark: color(0, '#ff0000', '#ffff00'), light: null, midnight: null });
  assert.equal(a.variants, 2);
  assert.equal(b.dark, 0);
  assert.equal(b.darker, '-');
  assert.deepEqual(modeTotals([a, b]), {
    themes: 2, compared: 1, multiplePalettes: 1, extraColors: 1, anyPalette: 1,
    dark: 2, light: 1, darker: 0, midnight: 1,
  });
  assert.match(modeTable([a]), /\tlinked\t1\t1\t-\t2\t2\n$/);
  for (const invalid of [undefined, {}, color(256, '#111111', '#000000'), color(1, '#1', '#000000')])
    assert.throws(() => modeRow(example, 'linked', { ...modes, light: invalid }), /Invalid theme mode/);
});
