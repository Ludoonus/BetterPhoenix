// SPDX-License-Identifier: Apache-2.0
// Advance the first entry after verifying the public ZIP. Pin every source
// by size and digest, even if the user supplies a previously downloaded copy.
const zipSources = [
  ['0.1.55', 3258006, '5c4f42cdfe5ee8d5125f48be13735df898f8f6f3df43c1196938dfd462adb317'],
  ['0.1.54', 3228726, 'f44fea4ff15d47fcac79f781d259e1dbd9b214a96e30dfc7062cb08739b46f94'],
  ['0.1.53', 3205544, '49fcd35b4d26cc91ad1d160feb3bba2f74d62bfc3467654b1661c7cdaf14df36'],
  ['0.1.52', 3198555, 'a3ababc3523988663f3abbd8022b342c9396933395489f4b472fa8d657cc0618'],
  ['0.1.51', 3182425, '0b6eae0194c377328afbc95297729c456c91eaa270a4531ca17b07e102825256'],
  ['0.1.49', 3124742, '8bd1c3c6c631274f35ff2f0b759842b6316a1e4705b9b05611cc79d9f9db907b'],
  ['0.1.48', 3102507, '9e6ec3771eb43a220aaa04a80473bcc58c837851ff64198f1a92ca607f7c2732'],
  ['0.1.47', 3073299, '750227e3e2a07700d7810972af5b45ef2cdf6291107354171b58dbfa3f9f61f1'],
  ['0.1.46', 3054527, 'a5f9535c576866b7459485f007eb63404438e678812d44405a83c4ffad7f5faf'],
  ['0.1.45', 3039045, 'c129cb35591f69ec97b809f21e27b09fc2b2f450fc0e686404dc0895d1e4883d'],
  ['0.1.44', 3005545, '3a5a01c6817b82bcda575a02510db43785b8e255c5edbc2760c4af18f444fb76'],
  ['0.1.41', 2790537, '1088105669a493bf86e6b1ba2ca6a05380e3ecd8675e15782b208e95177f3e7c'],
  ['0.1.31', 2611354, '6213532b9f940fcf2ef09936c66b4e58a98c20b8d7298101b889b801a87f2c54'],
  ['0.1.20', 2448403, '36b271b1a573b2566b3b401fc77173fe1fc689e3f5dcb597818d84c0909f6813']
];
const legacy = ['0.1.4', 1616444, 'c495122805831d66c550bebc23528d1ca710916459779812f7b3f8bf760e8c2c'];

export function upgradeSource({ zip = false, live = false, from } = {}) {
  const sources = zip || live ? zipSources : [legacy];
  const selected = from === undefined ? sources[0] : sources.find(([version]) => version === from);
  if (!selected) {
    const allowed = sources.map(([version]) => version).join(', ');
    throw Error('Use --from-version with an exact pinned version for this mode (' + allowed + '). ' +
      'For a ZIP upgrade add --zip or --published-dist.');
  }
  const [previous, archiveSize, archiveDigest] = selected;
  const prefix = live ? 'published-' : zip ? 'zip-' : '';
  // Keep the usual filenames for automation. Extra rehearsals must never
  // overwrite the evidence required for the previous public release.
  const suffix = from === undefined ? '' : '-from-' + previous;
  return { previous, archiveSize, archiveDigest, receipt: prefix + 'upgrade-receipt' + suffix + '.json' };
}
