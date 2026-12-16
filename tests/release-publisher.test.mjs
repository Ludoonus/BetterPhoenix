// SPDX-License-Identifier: Apache-2.0
import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { publish } from '../scripts/publish-release.mjs';
import { portableReadme, verifyPortableGuide } from '../scripts/lib/release.mjs';

test('portable setup, recovery, tray and update instructions match the Windows release', () => {
  const guide = portableReadme('1.2.3').toString('utf8');
  verifyPortableGuide(guide, '1.2.3');
  assert.throws(() => verifyPortableGuide(guide, '1.2.4'), /GETTING_STARTED/);
  for (const text of ['Windows notification area', 'User Settings > BetterPhoenix', 'Restart to update']) {
    assert.throws(() => verifyPortableGuide(guide.replaceAll(text, ''), '1.2.3'), /Missing portable guide/);
  }
});

const zip = Buffer.from('checked ZIP');
const sha256 = createHash('sha256').update(zip).digest('hex');
const commit = '7'.repeat(40), archive = 'BetterPhoenix-windows-x64.zip';
const args = { tag: 'v1.2.3', commit, notes: 'Install guide\n', zip,
  receipt: { archive, platform: 'windows-x64', version: '1.2.3', sourceCommit: commit, bytes: zip.length, sha256 } };
const bot = { login: 'github-actions[bot]' };
const asset = { name: archive, state: 'uploaded', digest: 'sha256:' + sha256, uploader: bot, size: zip.length };
const draft = { id: 41, name: 'BetterPhoenix v1.2.3 · Windows x64', tag_name: args.tag, draft: true, author: bot,
  body: 'Install guide\n\r\n## SHA-256\r\n\r\n    ' + sha256 + '\r\n', assets: [asset] };

function github(existing, mutate = () => {}) {
  const writes = [];
  let release = structuredClone(existing);
  const api = async (path, method = 'GET', data) => {
    mutate(release, path, method);
    if (method !== 'GET') writes.push(method + ' ' + path);
    if (path === '/commits/v1.2.3') return { sha: commit };
    if (path === '/releases?per_page=100') return release ? [structuredClone(release)] : [];
    if (path === '/releases') {
      assert.equal(release, undefined);
      assert.equal(data.target_commitish, commit);
      assert.equal(data.draft, true);
      release = { ...data, id: 41, author: bot, assets: [] };
    } else if (path === '/releases/41/assets?name=' + archive) {
      assert.deepEqual(data, zip);
      assert.equal(release.assets.length, 0);
      release.assets.push(structuredClone(asset));
    } else {
      assert.equal(path, '/releases/41');
      if (method === 'PATCH') {
        assert.equal(release.draft, true);
        if (data.draft === false) assert.equal(data.make_latest, 'true');
        Object.assign(release, data);
      }
    }
    return structuredClone(release);
  };
  return { api, writes };
}

test('release creates one draft, verifies the ZIP and publishes it once', async () => {
  const { api, writes } = github();
  assert.equal(await publish(args, api), sha256);
  assert.equal(await publish(args, api), sha256);
  assert.deepEqual(writes, ['POST /releases', 'POST /releases/41/assets?name=' + archive, 'PATCH /releases/41']);
});

test('release retries resume empty drafts and keep a previously checked build intact', async () => {
  const old = '3'.repeat(64);
  const empty = github({ ...draft, body: draft.body.replace(sha256, old), assets: [] });
  assert.equal(await publish(args, empty.api), sha256);
  assert.equal(empty.writes.filter(item => item.startsWith('POST')).length, 1);
  const ready = github({ ...draft, body: draft.body.replace(sha256, old), assets: [{ ...asset, digest: 'sha256:' + old }] });
  assert.equal(await publish(args, ready.api), old);
  assert.deepEqual(ready.writes, ['PATCH /releases/41']);
});

test('release refuses other authors, unrelated drafts, version rollback and mismatched uploads', async () => {
  for (const invalid of [{ author: { login: 'somebody' } }, { name: 'Other build' }, { body: 'Other notes' },
    { tag_name: 'v1.10.0', draft: false }, { assets: [asset, asset] }, { assets: [{ ...asset, digest: 'sha256:invalid' }] },
    { assets: [{ ...asset, state: 'starter' }] }, { assets: [{ ...asset, name: 'other.zip' }] },
    { assets: [{ ...asset, uploader: { login: 'other' } }] }]) {
    const { api, writes } = github({ ...draft, ...invalid });
    await assert.rejects(publish(args, api));
    assert.deepEqual(writes, []);
  }
  const { api, writes } = github(draft);
  await assert.rejects(publish({ ...args, zip: Buffer.from('different') }, api), /differs/);
  await assert.rejects(publish({ ...args, commit: '1'.repeat(40) }, api), /differs/);
  assert.deepEqual(writes, []);
});

test('release checks the draft again immediately before publishing', async () => {
  let checks = 0;
  const { api, writes } = github(draft, (release, path) => {
    if (path.startsWith('/commits/') && ++checks === 2) release.assets.push(asset);
  });
  await assert.rejects(publish(args, api), /one uploaded/);
  assert.deepEqual(writes, []);
});
