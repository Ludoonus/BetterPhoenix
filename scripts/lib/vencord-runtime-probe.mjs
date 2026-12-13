// SPDX-License-Identifier: Apache-2.0
// Called only on explicit request, after verifying the repository digest.
// Entry evaluation and start/stop have separate outcomes. A successful
// lifecycle alone says nothing about a plugin's effect on a real client.
import { readFile } from 'node:fs/promises';
import path from 'node:path';

export function inventory(output, entries) {
  const rows = new Map();
  let loaded = 0, started = 0, completed = 0, editors = 0;
  for (const line of output.split(/\r?\n/)) {
    if (!line) continue;
    const [folder, result, settings, reason, ...rest] = line.split('\t');
    if (!entries.has(folder) || rows.has(folder) || rest.length || reason === undefined ||
        !['entry', 'start', 'stop', 'completed'].includes(result) ||
        !['none', 'available', 'no-visible-fields', 'error'].includes(settings) ||
        (result === 'completed') !== (reason === '') ||
        (['entry', 'start'].includes(result) && settings !== 'none'))
      throw Error('Invalid runtime result for ' + folder);
    const entry = result !== 'entry';
    const start = result === 'completed' || result === 'stop';
    const stop = result === 'completed';
    if (entry) loaded++;
    if (start) started++;
    if (stop) completed++;
    if (settings === 'available') editors++;
    const outcome = ok => ok ? 'pass' : 'failed';
    rows.set(folder, [folder, outcome(entry), entry ? outcome(start) : '-', start ? outcome(stop) : '-',
      start ? settings : '-', reason.trim() || '-'].join('\t'));
  }
  if (rows.size !== entries.size) throw Error('Missing runtime rows.');
  const table = ['folder\tentry\tstart\tstop\tsettings\tfirst_error', ...Array.from(entries, id => rows.get(id))].join('\n') + '\n';
  return { table, loaded, started, completed, editors };
}

export async function checkRuntime({ project, execute, audit, temporary, environment, entries }) {
  const options = { cwd: temporary, env: environment, windowsHide: true, timeout: 180000, maxBuffer: 256 * 1024 };
  const result = await execute(audit, ['--inspect-vencord-runtime'], options);
  const { table, loaded, started, completed, editors } = inventory(result.stdout, entries);
  const file = path.join(project, 'docs', 'research', 'VENCORD_RUNTIME.tsv');
  const previous = (await readFile(file, 'utf8')).replaceAll('\r\n', '\n');
  if (table !== previous) {
    const old = previous.split('\n');
    const changed = table.split('\n').filter((line, i) => line !== old[i]);
    throw Error('Review the changed isolated worker results before updating VENCORD_RUNTIME.tsv.\n' + changed.join('\n'));
  }
  console.log('PASS isolated runtime %d entries loaded, %d started, %d stopped, %d settings available, %d total',
    loaded, started, completed, editors, entries.size);
  const stress = await execute(audit, ['--stress-vencord-settings'], options);
  if (!stress.stdout.includes('PASS original player 100 fresh worker lifetimes settings open dismiss resource bounds'))
    throw Error('Incomplete worker resource test.');
  console.log(stress.stdout.trim());
}
