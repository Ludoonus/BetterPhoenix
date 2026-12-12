// SPDX-License-Identifier: Apache-2.0
import { mkdir, writeFile } from 'node:fs/promises';
import path from 'node:path';

// Called only in a disposable portable extraction after the source ZIP
// digest has been checked. No upstream component is stored in the product.
export async function checkComponents(temporary, tar, audit, execute, environment) {
  const options = { cwd: temporary, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 256 * 1024 };
  const write = async (file, data) => {
    const dest = path.join(temporary, file);
    await mkdir(path.dirname(dest), { recursive: true });
    await writeFile(dest, data, { flag: 'wx' });
  };
  const upstream = [
    ...['Button.tsx', 'Button.css', 'Link.tsx', 'Icons.tsx', 'iconStyles.css'].map(name => 'src/components/' + name),
    ...['types', 'text', 'constants', 'guards', 'css', 'misc'].map(name => 'src/utils/' + name + '.ts'),
    'src/shared/debounce.ts',
    ...['index', 'activity', 'application', 'channel', 'commands', 'guild', 'messages', 'misc', 'settings', 'user', 'voice']
      .map(name => 'packages/discord-types/enums/' + name + '.ts'),
  ];
  for (const file of upstream) {
    const key = 'Vencord-d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/' + file;
    const source = await execute(tar, ['-xOf', 'Vencord.zip', key], { ...options, encoding: 'buffer' });
    await write(file, source.stdout);
  }
  await write('src/plugins/probe/index.tsx', `
    import "./local.css";
    import definePlugin from "@utils/types";
    import { useState } from "@webpack/common";
    import { Button } from "@components/Button";
    import { Link } from "@components/Link";
    import "./Link";
    import { formatDuration } from "@utils/text";
    import { Devs, IS_WINDOWS, IS_MOBILE } from "@utils/constants";
    import { Devs as same } from "@utils/constants.js";
    import { debounce } from "@shared/debounce";
    import { isNonNullish } from "@utils/guards";
    import { PermissionOverwriteType } from "@vencord/discord-types/enums";
    if (same !== Devs || !IS_WINDOWS || IS_MOBILE || !isNonNullish(0) || isNonNullish(null) ||
        formatDuration(125999) !== "02:05" || PermissionOverwriteType.MEMBER !== 1 ||
        typeof debounce(() => {}) !== "function") throw Error("Repository helper behavior");
    globalThis.disabledClick = false;
    export default definePlugin({
      name: "SharedComponents",
      patches: [{ find: "#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}",
        replacement: { match: /(Account)/, replace: "$self.Controls,{Base:$1," } }],
      Controls() {
        const [count, setCount] = useState(0);
        if (typeof Link !== "function" || !globalThis.localLink) throw Error("Component name collision");
        return <div style={{"--control-primary-background-default":"#123456","--control-primary-background-hover":"#4455cc"}}>
          <Button className="custom" onClick={() => setCount(count + 1)}>{"Count " + count}</Button>
          <Button disabled onClick={() => globalThis.disabledClick = true}>Disabled</Button>
        </div>;
      }
    });
  `);
  // The plugin imports its CSS first. Its own rules still follow the shared base styles.
  await write('src/plugins/probe/local.css', '.custom { background-color: #123478; }');
  await write('src/plugins/probe/Link.ts', 'globalThis.localLink = true;');
  await write('src/components/Unread.ts', 'throw Error("unrelated-source");');
  await write('src/components/Escape.ts', 'import "../plugins/probe/Link";');
  const plugin = 'import definePlugin from "@utils/types"; export default definePlugin({name:"Invalid"});';
  await write('src/plugins/direct/index.ts', 'import "@components/../plugins/probe/Link";' + plugin);
  await write('src/plugins/transitive/index.ts', 'import "@components/Escape";' + plugin);
  await execute(tar, ['-acf', 'components.zip', 'src', 'packages'], options);
  const probe = await execute(audit, ['--test-components'], options);
  if (!probe.stdout.includes('PASS original repository components TSX CSS nested hover mouse keyboard disabled isolation teardown'))
    throw Error('Incomplete component import checks.');
  console.log(probe.stdout.trim());
}
