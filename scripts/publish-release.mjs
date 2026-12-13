// SPDX-License-Identifier: Apache-2.0
// Runs only after the Windows job verifies the tag, native gates, first
// launch and upgrade. Keep this file standalone so a retry can check out
// the original tag before invoking the current version of the publisher.
import { createHash } from 'node:crypto';
import { readFile } from 'node:fs/promises';
import { pathToFileURL } from 'node:url';

const archive = 'BetterPhoenix-windows-x64.zip';
const bot = 'github-actions[bot]';
const normalize = text => text.replaceAll('\r\n', '\n').trim();
const digest = bytes => createHash('sha256').update(bytes).digest('hex');
const version = /^v(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)$/;
const ensure = (value, reason) => { if (!value) throw Error(reason); };

function newer(a, b) {
  const parts = version.exec(a)?.slice(1).map(Number);
  if (!parts) return false;
  const other = b.slice(1).split('.').map(Number);
  const first = parts.findIndex((n, i) => n !== other[i]);
  return first !== -1 && parts[first] > other[first];
}

export async function publish({ tag, commit, notes, receipt, zip }, api) {
  ensure(version.test(tag) && /^[a-f0-9]{40}$/.test(commit), 'Invalid release identity.');
  const sha = digest(zip);
  ensure(receipt.archive === archive && receipt.version === tag.slice(1) &&
    receipt.platform === 'windows-x64' && receipt.sourceCommit === commit &&
    receipt.sha256 === sha && receipt.bytes === zip.length, 'The ZIP differs from the checked build.');
  const name = 'BetterPhoenix ' + tag + ' · Windows x64';
  const prefix = normalize(notes) + '\n\n## SHA-256\n\n    ';
  const body = prefix + sha;
  const boundTag = async () => {
    ensure((await api('/commits/' + tag)).sha === commit, 'The tag no longer identifies the checked source.');
  };
  const find = async () => {
    const all = await api('/releases?per_page=100');
    ensure(!all.some(r => !r.draft && !r.prerelease && newer(r.tag_name, tag)), 'A newer build is already public.');
    const matches = all.filter(r => r.tag_name === tag);
    ensure(matches.length < 2, 'Multiple releases match this tag.');
    return matches[0];
  };
  const verify = release => {
    ensure(release?.tag_name === tag && release.author?.login === bot &&
      release.name === name && !release.prerelease && Number.isSafeInteger(release.id),
      'This release was not created by the desktop publisher.');
    const text = normalize(release.body || '').replace(/\n+## SHA-256\n+    /, '\n\n## SHA-256\n\n    ');
    ensure(text.startsWith(prefix) && /^[0-9a-f]{64}$/.test(text.slice(prefix.length)),
      'The release notes differ from the tagged version.');
    const expected = text.slice(prefix.length);
    if (release.assets.length === 0 && release.draft) return null;
    const [asset] = release.assets;
    ensure(release.assets.length === 1 && asset?.name === archive && asset.state === 'uploaded' &&
      asset.size > 0 && asset.uploader?.login === bot && asset.digest === 'sha256:' + expected,
      'Expected one uploaded Windows ZIP matching the release notes.');
    return expected;
  };

  await boundTag();
  let release = await find();
  if (!release) {
    release = await api('/releases', 'POST', {
      tag_name: tag, target_commitish: commit, name, body, draft: true, prerelease: false
    });
  }
  let expected = verify(release);
  if (!release.draft) return expected;
  const endpoint = '/releases/' + release.id;
  if (!expected) {
    // A rebuild may have different timestamps. Only update an empty draft
    // owned by this job. Never replace existing assets or edit published notes.
    if (normalize(release.body) !== body) {
      release = await api(endpoint, 'PATCH', { body });
      ensure(release.draft && !verify(release), 'Draft changed before upload.');
    }
    await api(endpoint + '/assets?name=' + archive, 'POST', zip);
    release = await api(endpoint);
    expected = verify(release);
    ensure(expected === sha && release.assets[0].size === zip.length, 'The uploaded ZIP differs from the local build.');
  }
  await boundTag();
  const current = await find();
  ensure(current?.id === release.id && verify(current) === expected, 'Release changed during validation.');
  if (current.draft) {
    const published = await api(endpoint, 'PATCH', { draft: false, make_latest: 'true' });
    ensure(!published.draft && verify(published) === expected, 'Could not confirm publication.');
  }
  return expected;
}

async function main() {
  const { GITHUB_REPOSITORY: repository, GH_TOKEN: token, RELEASE_TAG: tag, RELEASE_COMMIT: commit } = process.env;
  ensure(repository === 'Ludoonus/BetterPhoenix' && token && version.test(tag), 'Expected the official release job.');
  const folder = 'build/desktop/releases/';
  const args = { tag, commit, notes: await readFile('docs/releases/' + tag + '.md', 'utf8'),
    receipt: JSON.parse(await readFile(folder + 'package-receipt.json', 'utf8')), zip: await readFile(folder + archive) };
  const result = await publish(args, async (path, method = 'GET', data) => {
    const upload = Buffer.isBuffer(data);
    const origin = upload ? 'https://uploads.github.com' : 'https://api.github.com';
    const res = await fetch(origin + '/repos/' + repository + path, {
      method, signal: AbortSignal.timeout(60000), redirect: 'error',
      headers: { authorization: 'Bearer ' + token, accept: 'application/vnd.github+json',
        'content-type': upload ? 'application/zip' : 'application/json', 'user-agent': 'BetterPhoenix-release' },
      body: upload ? data : JSON.stringify(data)
    });
    if (!res.ok) {
      const error = await res.json().catch(() => ({}));
      throw Error(method + ' ' + path + ' returned ' + res.status + ' ' + (error.message ?? res.statusText));
    }
    return res.json();
  });
  console.log('Verified ' + tag + ' · ' + archive + ' · ' + result);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  main().catch(error => { console.error('::error::' + error.message); process.exitCode = 1; });
}
