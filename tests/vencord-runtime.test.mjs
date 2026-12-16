// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { readFile } from 'node:fs/promises';
import { registerHostAliases } from '../scripts/vencord-aliases.mjs';
import { catalogHeader, inventory, userpluginReport, verifyInventory } from '../scripts/lib/vencord-runtime-probe.mjs';
import { draftMenuPlan, referenceIn, referenceProps, referenceHint, referenceAction } from '../native/plugins/compat/vencord/selection-context.js';
import { formatDuration } from '../native/plugins/compat/vencord/utils-text.js';

test('original local imports need complete results and identical compiled packages', () => {
  const entries = new Set(['plain', 'shared', 'folder']);
  const a = 'plain\tcompiled\n', b = 'shared\tcompiled\n', c = 'folder\tcompiled\n';
  const bare = 'folder\tblocked\tlocal\nshared\tblocked\talias\n' + a;
  const library = a + b + 'folder\tblocked\tlocal\n';
  const all = c + b + a;
  const result = userpluginReport(entries, bare, library, all);
  assert.deepEqual([result.standalone, result.cached, result.matched], [1, 2, 3]);
  assert.match(result.table, /shared\tblocked\tcompiled\tidentical/);
  for (const malformed of [a + b, all + a, all + 'unknown\tcompiled', a + b + 'folder\tblocked\n'])
    assert.throws(() => userpluginReport(entries, malformed, library, all));
  assert.throws(() => userpluginReport(entries, library, bare, all), /broke shared/);
  assert.throws(() => userpluginReport(entries, bare, library, library), /differs.*folder/);
});

test('standalone @utils/text uses the same clock boundaries as the full repository', () => {
  for (const [milliseconds, clock, human] of [
    [0, '00:00', '0s'],
    [999, '00:00', '0s'],
    [59_999, '00:59', '59s'],
    [60_205, '01:00', '1m 0s'],
    [125_999, '02:05', '2m 5s'],
    [3_599_999, '59:59', '59m 59s'],
    [3_605_020, '01:00:05', '1h 0m 5s'],
    [86_400_000, '1d 00:00:00', '1d 0h 0m 0s'],
    [90_061_500, '1d 01:01:01', '1d 1h 1m 1s'],
  ]) {
    assert.equal(formatDuration(milliseconds), clock, String(milliseconds));
    assert.equal(formatDuration(milliseconds, true), human, String(milliseconds));
  }
});

test('host aliases preserve esbuild package metadata and leave other imports alone', () => {
  const directory = path.resolve('native/plugins/compat/vencord');
  let resolveAlias;
  const canonical = { path: path.join(directory, 'components-ErrorBoundary.jsx'), sideEffects: false };
  const calls = [];
  registerHostAliases({
    onResolve({ filter }, callback) {
      resolveAlias = request => filter.test(request.path) ? callback(request) : undefined;
    },
    resolve(filename, options) {
      calls.push({ filename, ...options });
      return canonical;
    }
  }, directory);
  assert.equal(resolveAlias({ path: '@components/ErrorBoundary', kind: 'import-statement' }), canonical);
  assert.equal(resolveAlias({ path: '@webpack', kind: 'require-call' }), canonical);
  assert.equal(resolveAlias({ path: '@unknown/Module' }), undefined);
  assert.equal(resolveAlias({ path: './components-ErrorBoundary.jsx' }), undefined);
  assert.deepEqual(calls, [
    { filename: canonical.path, resolveDir: directory, kind: 'import-statement' },
    { filename: path.join(directory, 'webpack.js'), resolveDir: directory, kind: 'require-call' }
  ]);
});

test('worker inventory separates entry, activation, shutdown, active settings, commands and configuration', () => {
  const entries = new Set(['one', 'two', 'three', 'four']);
  const output = [
    'two\tstart\tnone\t0\tcontrols\tMissing provider',
    'one\tentry\tnone\t0\tnone\tImport failed',
    'four\tcompleted\tavailable\t2\tcontrols\t',
    'three\tstop\tno-visible-fields\t0\tpartial\tCleanup failed'
  ].join('\r\n');
  const {table, ...counts} = inventory(output, entries);
  assert.deepEqual(counts, {loaded:3, started:2, completed:1, editors:1, commandPlugins:1, configurable:2, partial:1});
  assert.deepEqual(table.trimEnd().split('\n').slice(1), [
    'one\tfailed\t-\t-\t-\t-\t-\tImport failed',
    'two\tpass\tfailed\t-\t-\t-\tcontrols\tMissing provider',
    'three\tpass\tpass\tfailed\tno-visible-fields\t0\tpartial\tCleanup failed',
    'four\tpass\tpass\tpass\tavailable\t2\tcontrols\t-'
  ]);
});

test('worker drift retains the native setup stage for only the changed editors', () => {
  const previous = 'folder\tconfiguration\nfirst\tcontrols\nsecond\tcontrols\n';
  const actual = previous.replace('second\tcontrols', 'second\terror');
  const diagnostics = 'Configuration first failed at evaluation.\r\nConfiguration second failed at accessibility.\r\n';
  assert.doesNotThrow(() => verifyInventory(previous, previous, diagnostics));
  assert.throws(() => verifyInventory(actual, previous, diagnostics), error => {
    assert.match(error.message, /second\terror\nConfiguration second failed at accessibility\./);
    assert.doesNotMatch(error.message, /first/);
    return true;
  });
  assert.throws(() => verifyInventory(actual, previous), /second\terror/);
});

test('worker inventory rejects missing, repeated, unknown and inconsistent observations', () => {
  const entries = new Set(['one']);
  const ok = 'one\tcompleted\tavailable\t2\tcontrols\t';
  for (const row of ['', ok + '\n' + ok, 'unknown\tcompleted\tnone\t0\tnone\t',
    'one\tstart\tnone\t0\tnone\t', 'one\tentry\tavailable\t2\tcontrols\tProblem', 'one\tcompleted\tunknown\t0\tnone\t',
    'one\tcompleted\tavailable\t2\tcontrols\tfailed', ok + '\tunexpected',
    'one\tstart\tnone\t1\tnone\tmissing', 'one\tcompleted\tnone\t-1\tnone\t',
    'one\tentry\tnone\t0\tcontrols\tProblem', 'one\tstart\tnone\t0\tbogus\tProblem',
    'one\tcompleted\tnone\t0f\tnone\t', 'one\tcompleted\tnone\t257\tnone\t'])
    assert.throws(() => inventory(row, entries), /runtime/);
});

test('desktop catalog is tied to the original archive, strictly typed and safe to embed', () => {
  const compiler = 'folder\tcompiler\tfirst_error\n' +
    'alpha\tcompiled\nbeta\tcompiled\ngamma.desktop\tcompiled\n';
  const { table } = inventory('alpha\tcompleted\tavailable\t2\tcontrols\t\n' +
    'beta\tstart\tnone\t0\tcontrols\tNo Phoenix composer connection. "ignored"\n' +
    'gamma.desktop\tentry\tnone\t0\tnone\tUnknown module', new Set(['alpha','beta','gamma.desktop']));
  const header = catalogHeader(compiler, table);
  assert.match(header, /static_assert\(digest == "[0-9a-f]{64}"/);
  assert.match(header, /"alpha", Status::passed, true, 2, Editor::controls/);
  assert.match(header, /"beta", Status::composer, false, 0, Editor::controls/);
  assert.match(header, /"gamma.desktop", Status::importFailed, false/);
  assert.doesNotMatch(header, /ignored|Unknown module/);
  assert.throws(() => catalogHeader(compiler.replace('beta', 'beta"'), table));
  assert.throws(() => catalogHeader(compiler, table.replace('beta','alpha')));
  assert.throws(() => catalogHeader(compiler, table.replace('\tpass\tfailed', '\tfailed\tfailed')));
  assert.throws(() => catalogHeader(compiler, table.replace('gamma.desktop', 'unexpected')));
  assert.throws(() => catalogHeader(compiler, table.replace('alpha', 'alpha"')));
  assert.throws(() => catalogHeader(compiler, table.replace('pass\tpass\tpass','pass\tpass\t-')));
});

test('local drafts keep their own status without claiming a command or a live composer', () => {
  const entries = new Set(['writer', 'other']);
  const log = 'writer\tdraft\tnone\t0\tcontrols\t\nother\tcompleted\tnone\t1\tnone\t\n';
  const report = inventory(log, entries);
  const compiler = "folder\tcompiler\tfirst_error\nwriter\tcompiled\nother\tcompiled\n";
  assert.match(catalogHeader(compiler, report.table), /"writer", Status::draft, false, 0, Editor::controls/);
  assert.equal(report.completed, 2);
  assert.equal(report.commandPlugins, 1);
  assert.match(report.table, /writer\tpass\tdraft\tpass\tnone\t0\tcontrols\t-/);
  assert.throws(() => inventory(log.replace('controls\t\n', 'controls\terror\n'), entries));
});

test('registering a menu is distinct from demonstrating a plugin action', () => {
  const entries = new Set(['subscriber']);
  const report = inventory('subscriber\tregistered\tnone\t0\tcontrols\t\n', entries);
  assert.equal(report.completed, 1);
  assert.equal(report.commandPlugins, 0);
  assert.match(report.table, /subscriber\tpass\tregistered\tpass\tnone\t0\tcontrols\t-/);
  const compiler = "folder\tcompiler\tfirst_error\nsubscriber\tcompiled\n";
  assert.match(catalogHeader(compiler, report.table), /"subscriber", Status::registered, false, 0, Editor::controls/);
});

test('document listeners require a shortcut and never count as an ordinary startup', () => {
  const entries = new Set(['listener', 'other']);
  const log = 'listener\tshortcut\tnone\t0\tcontrols\t\nother\tcompleted\tnone\t1\tnone\t\n';
  const report = inventory(log, entries);
  const compiler = "folder\tcompiler\tfirst_error\nlistener\tcompiled\nother\tcompiled\n";
  assert.match(catalogHeader(compiler, report.table), /"listener", Status::shortcut, false, 0, Editor::controls/);
  assert.equal(report.completed, 2);
  assert.equal(report.commandPlugins, 1);
  assert.match(report.table, /listener\tpass\tshortcut\tpass\tnone\t0\tcontrols\t-/);
  assert.throws(() => inventory(log.replace('controls\t\n', 'controls\terror\n'), entries));
});

test('a voice status surface is conditional even if the worker starts cleanly', () => {
  const compiler = 'folder\tcompiler\tfirst_error\nclock\tcompiled\n';
  const entries = new Set(['clock']);
  const log = 'clock\tvoice\tavailable\t0\tcontrols\t\n';
  const result = inventory(log, entries);
  assert.equal(result.completed, 1);
  assert.equal(result.commandPlugins, 0);
  assert.match(result.table, /clock\tpass\tvoice\tpass\tavailable\t0\tcontrols\t-/);
  assert.match(catalogHeader(compiler, result.table), /"clock", Status::voice, true, 0, Editor::controls/);
  assert.throws(() => inventory(log.replace('\t\n', '\terror\n'), entries));
  assert.throws(() => catalogHeader(compiler, result.table.replace('\tvoice\tpass', '\tvoice\tfailed')));
});

test('public compatibility tables agree with measured startup categories and settings', async () => {
  const load = name => readFile(new URL('../' + name, import.meta.url), 'utf8');
  const tsv = (await load('docs/research/VENCORD_RUNTIME.tsv')).trimEnd().split(/\r?\n/);
  const header = tsv.shift().split('\t');
  const rows = tsv.map(line => {
    const fields = line.split('\t');
    return Object.fromEntries(header.map((key, i) => [key, fields[i]]));
  });
  const count = test => rows.filter(test).length;
  const stopped = row => row.stop === 'pass';
  const category = start => count(row => stopped(row) && row.start === start);
  const readme = await load('README.md');
  const status = await load('docs/IMPLEMENTATION_STATUS.md');
  function verify(table, label, numerator) {
    const line = table.split(/\r?\n/).find(row => row.startsWith('| ' + label));
    assert.ok(line, 'Missing coverage row for ' + label);
    assert.equal(line.split('|')[2].trim(), numerator + ' / ' + rows.length, label);
  }
  for (const [label, key, summary] of [
    ['Ordinary start and stop', 'pass', 'Ordinary startup and shutdown'],
    ['Key listener', 'shortcut', 'Registered and removed'],
    ['Local draft', 'draft', 'Additional entries with'],
    ['Menu registration only', 'registered', 'Menu registration only'],
    ['Voice panel', 'voice', 'Starts when'],
    ['Title bar', 'toolbar', 'Title bar buttons'],
  ]) {
    verify(status, label, category(key));
    verify(readme, summary, category(key));
  }
  const loaded = count(row => row.entry === 'pass');
  const configurable = count(row => row.configuration === 'controls');
  verify(readme, 'Loaded', loaded);
  verify(status, 'Evaluate entry', loaded);
  verify(readme, 'Settings editors with controls', configurable);
  verify(status, 'Configure before activation', configurable);
  verify(status, 'Settings available', count(row => row.settings === 'available'));
  verify(status, 'Commands available', count(row => stopped(row) && Number(row.commands) > 0));
  assert.ok(readme.includes('The ' + count(stopped) + ' successful start and stop cycles'));
});

test('draft hints describe only registered reference types', () => {
  assert.equal(referenceHint([]),undefined);
  assert.equal(referenceHint(['unsupported-context']),undefined);
  const user = referenceHint(['user-context']);
  assert.match(user,/user mention or profile link/);
  assert.doesNotMatch(user,/channel|server|emoji/);
  const emoji = referenceHint(['expression-picker']);
  assert.match(emoji,/custom emoji code/);
  assert.doesNotMatch(emoji,/mention|link/);
  const combined = referenceHint(['channel-context','guild-context']);
  assert.match(combined,/server link or a channel mention or link/);
  assert.doesNotMatch(combined,/user|emoji/);
});

test('only exact reviewed mentions and Discord links become reference menu arguments', () => {
  const id = '123456789012345678', server = '234567890123456789';
  const user = {navId:'user-context',id};
  const channel = {navId:'channel-context',id};
  const guild = {navId:'guild-context',id:server};
  const target = {};
  assert.deepEqual(referenceIn(' <@' + id + '> '),user);
  assert.deepEqual(referenceIn('<@!' + id + '>'),user);
  assert.deepEqual(referenceIn('<https://canary.discord.com/users/' + id + '>'),user);
  assert.deepEqual(referenceProps(user,target),{target,user:{id}});
  const profile = 'https://discord.com/users/' + id;
  const named = referenceIn('[@ember_test](' + profile + ')');
  assert.deepEqual(named, {...user, username:'ember_test'});
  assert.deepEqual(referenceProps(named,target), {target,user:{id,username:'ember_test'}});
  for (const invalid of ['[ember](' + profile + ')', '[@test](https://discord.com.evil/users/' + id + ')',
    '[@test](https://discord.com/users/1)', '[@a b](' + profile + ')', '[@name](' + profile + ') extra'])
    assert.equal(referenceIn(invalid), undefined);
  const role = {navId:'guild-settings-role-context',id};
  assert.deepEqual(referenceIn('<@&' + id + '>'),role);
  assert.deepEqual(referenceProps(role,target),{target,role:{id}});
  assert.equal(referenceAction(role),'Role actions');
  assert.match(referenceHint([role.navId]), /a role mention/);
  assert.deepEqual(referenceIn('<#' + id + '>'),channel);
  assert.deepEqual(referenceIn('https://discord.com/channels/@me/' + id),channel);
  assert.deepEqual(referenceProps(channel,target),{target,channel:{id}});
  assert.deepEqual(referenceIn('https://ptb.discord.com/channels/' + server + '/'),guild);
  assert.deepEqual(referenceProps(guild,target),{target,guildId:server,guild:{id:server}});
  const messageLink = referenceIn('https://discord.com/channels/' + server + '/' + id + '/' + id);
  assert.deepEqual(referenceProps(messageLink,target),{target,guildId:server,channel:{id,guild_id:server}});
  for (const animated of [true,false]) {
    const text = '<' + (animated ? 'a' : '') + ':tiny_wave:' + id + '>';
    assert.deepEqual(referenceIn(text),{navId:'expression-picker',id,name:'tiny_wave',animated});
  }
  for (const value of [null, undefined, 21, {}, '', id, '@User', '<@123>', '<@&000000000000000000>', '<@&' + id + '> suffix',
    '<@0000000000000000000>', '<@18446744073709551616>', '<#2>', '<a::' + id + '>',
    'look <@' + id + '>', '<@' + id + '> <#' + id + '>', ' '.repeat(300) + '<#' + id + '>',
    'https://discord.com.other/users/' + id, 'https://user@discord.com/users/' + id,
    'https://discord.com/users/' + id + '/12', 'https://discord.com/users/' + id + '?query=1',
    'https://discord.com/users/@me', 'https://discord.com/channels/@me',
    'https://discord.com/channels/' + server + '/bad', 'https://discord.com/channels/' + server + '/' + id + '/oops'])
    assert.equal(referenceIn(value), undefined);
});

test('image actions accept one reviewed HTTPS image without contacting a server', () => {
  for (const file of ['album.png', 'PHOTO.JPG', 'wave.AVIF', 'clip.gif', 'a%20b.webp', 'picture.jpeg']) {
    const src = 'https://cdn.example.com/path/' + file + '?width=128&height=320#preview';
    const value = { navId: 'image-context', src };
    assert.deepEqual(referenceIn(src), value);
    assert.deepEqual(referenceIn('  <' + src + '>  '), value);
    assert.equal(referenceAction(value), 'Image actions');
  }
  assert.match(referenceHint(['image-context']), /HTTPS image link/);
  for (const text of ['photo.png', 'http://example.com/x.png', 'https:///image.png', 'file:///D:/file.png',
    'https://name@example.com/a.jpg', 'https://@example.com/file.png', 'https://cdn.invalid/file.png/next',
    'https://example.com/#file.png', 'https://example.com?a=.png', 'https://example.com/fake.png.txt',
    'https://example.com/file.png https://example.com/file.png', 'https://bad host/x.png',
    'https://example.com/' + 'a'.repeat(1999) + '.png', 'https://example.com/copy.jpg\nextra'])
    assert.equal(referenceIn(text), undefined, text);
});

test('independent draft actions remain scoped to their declared providers', () => {
  const action = () => {};
  const messages = { message: action }, images = { 'image-context': action };
  assert.equal(draftMenuPlan(messages, {}), undefined);
  assert.equal(draftMenuPlan(images, {usesMessageStore:true}), undefined);
  const mixed = Object.freeze({...images, 'stream-context':action});
  assert.deepEqual(draftMenuPlan(mixed, {}), {menus:images, partial:true});
  assert.equal(draftMenuPlan({'stream-context':action}, {}), undefined);
  assert.equal(draftMenuPlan({'stream-context':action, 'textarea-context':action}, {}), undefined);
  assert.equal(draftMenuPlan({'stream-context':null, ...images}, {}), undefined);
  assert.equal(draftMenuPlan({'':action, ...images}, {}), undefined);
  const role = { 'guild-settings-role-context':action };
  assert.deepEqual(draftMenuPlan({...mixed,...role}, {}, true), {menus:{...images,...role},partial:true});
  assert.equal(Object.keys(mixed).length,2);
  assert.equal(draftMenuPlan({...images, message:null}, {}), undefined);
  const both = Object.freeze({...messages, ...images});
  assert.deepEqual(draftMenuPlan(both, {}), {menus:images, partial:true});
  assert.deepEqual(draftMenuPlan(both, {}, true), {menus:images, partial:true});
  assert.equal(draftMenuPlan({'textarea-context':action}, {}, true), undefined);
  assert.equal(draftMenuPlan({'textarea-context':action, ...images}, {}, true), undefined);
  assert.deepEqual(draftMenuPlan(both, {readsSelection:true}), {menus:both, partial:false});
  assert.deepEqual(draftMenuPlan({'user-context':action, ...messages}, {}),
    {menus:{'user-context':action}, partial:true});
});
