// SPDX-License-Identifier: Apache-2.0
import { mkdir, writeFile } from 'node:fs/promises';
import path from 'node:path';

// Called only in a disposable portable extraction after the source ZIP
// digest has been checked. No upstream component is stored in the product.
export async function checkComponents(temporary, tar, audit, execute, environment) {
  const options = { cwd: temporary, env: environment, windowsHide: true, timeout: 30000, maxBuffer: 256 * 1024 };
  const write = async (file, data) => {
    const dest = path.join(temporary, 'src', file);
    await mkdir(path.dirname(dest), { recursive: true });
    await writeFile(dest, data, { flag: 'wx' });
  };
  for (const file of ['Button.tsx', 'Button.css', 'Link.tsx', 'Icons.tsx', 'iconStyles.css']) {
    const key = 'Vencord-d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/components/' + file;
    const source = await execute(tar, ['-xOf', 'Vencord.zip', key], { ...options, encoding: 'buffer' });
    await write('components/' + file, source.stdout);
  }
  await write('plugins/probe/index.tsx', `
    import "./local.css";
    import definePlugin from "@utils/types";
    import { useState } from "@webpack/common";
    import { Button } from "@components/Button";
    import { Link } from "@components/Link";
    import "./Link";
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
  await write('plugins/probe/local.css', '.custom { background-color: #123478; }');
  await write('plugins/probe/Link.ts', 'globalThis.localLink = true;');
  await write('components/Unread.ts', 'throw Error("unrelated-source");');
  await write('components/Escape.ts', 'import "../plugins/probe/Link";');
  const plugin = 'import definePlugin from "@utils/types"; export default definePlugin({name:"Invalid"});';
  await write('plugins/direct/index.ts', 'import "@components/../plugins/probe/Link";' + plugin);
  await write('plugins/transitive/index.ts', 'import "@components/Escape";' + plugin);
  await execute(tar, ['-acf', 'components.zip', 'src'], options);
  const probe = await execute(audit, ['--test-components'], options);
  if (!probe.stdout.includes('PASS original repository components TSX CSS nested hover mouse keyboard disabled isolation teardown'))
    throw Error('Incomplete component import checks.');
  console.log(probe.stdout.trim());
}
