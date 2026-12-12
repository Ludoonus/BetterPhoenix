// SPDX-License-Identifier: Apache-2.0
// Small deterministic ZIPs for the native Windows installer tests.
import { readFile, writeFile } from 'node:fs/promises';
import path from 'node:path';
import { crc32, deflateRawSync } from 'node:zlib';

function zip(entries) {
  const parts = [], index = [];
  let offset = 0;
  for (const [file, data, store = false] of entries) {
    const name = Buffer.from(file), bytes = Buffer.from(data);
    const packed = store ? bytes : deflateRawSync(bytes);
    const local = Buffer.alloc(30), central = Buffer.alloc(46);
    local.writeUInt32LE(0x04034b50);
    local.writeUInt16LE(20, 4);
    local.writeUInt16LE(store ? 0 : 8, 8);
    local.writeUInt32LE(crc32(bytes), 14);
    local.writeUInt32LE(packed.length, 18);
    local.writeUInt32LE(bytes.length, 22);
    local.writeUInt16LE(name.length, 26);
    central.writeUInt32LE(0x02014b50);
    central.writeUInt16LE(20, 4);
    local.copy(central, 6, 4, 30);
    central.writeUInt32LE(offset, 42);
    parts.push(local, name, packed);
    index.push(central, name);
    offset += local.length + name.length + packed.length;
  }
  const directory = Buffer.concat(index), end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50);
  end.writeUInt16LE(entries.length, 8);
  end.writeUInt16LE(entries.length, 10);
  end.writeUInt32LE(directory.length, 12);
  end.writeUInt32LE(offset, 16);
  return Buffer.concat([...parts, directory, end]);
}

export async function pluginZipFixtures(folder) {
  const source = path.join(folder, 'original player');
  const player = await Promise.all(['index.tsx', 'spotifyStyles.css', 'hoverOnly.css', 'PlayerComponent.tsx', 'SpotifyStore.ts', 'SeekBar.ts']
    .map(async name => ['collection/spotifyControls/' + name, await readFile(path.join(source, name))]));
  const script = ['collection/WelcomeBack.plugin.js', await readFile(path.join(folder, 'WelcomeBack.plugin.js')), true];
  const huge = ['collection/tooLarge/index.ts', Buffer.alloc(1024 * 1024 + 1)];
  const missing = ['collection/missing/index.ts', 'import "./absent"; export default {};'];
  const save = (name, entries) => writeFile(path.join(folder, name + '.zip'), zip(entries), { flag: 'wx' });
  await save('plugins', [script, ...player, huge, missing]);
  await save('duplicate', [script, script]);
  await save('invalid', [['../WelcomeBack.plugin.js', script[1]]]);
}
