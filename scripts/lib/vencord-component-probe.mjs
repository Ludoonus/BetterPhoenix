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
    ...['Button.tsx', 'Button.css', 'Card.tsx', 'Card.css', 'Link.tsx', 'Icons.tsx', 'iconStyles.css'].map(name => 'src/components/' + name),
    ...['types', 'text', 'constants', 'guards', 'css', 'misc', 'intlHash'].map(name => 'src/utils/' + name + '.ts'),
    ...['index.ts', 'NotificationComponent.tsx', 'Notifications.tsx', 'notificationLog.tsx', 'styles.css']
      .map(name => 'src/api/Notifications/' + name),
    ...['CodeBlock.tsx', 'Paragraph.tsx', 'Text.tsx', 'Text.css', 'settings/tabs/vencord/NotificationSettings.tsx',
      'ErrorCard.tsx', 'ErrorCard.css', 'Flex.tsx', 'Heading.tsx', 'margins.ts'].map(name => 'src/components/' + name),
    'src/utils/Queue.ts', 'src/utils/modal.tsx', 'src/api/Notices.tsx', 'src/utils/react.tsx', 'src/utils/lazyReact.tsx', 'src/utils/lazy.ts', 'src/shared/debounce.ts', 'src/api/DataStore/index.ts',
    ...['index', 'activity', 'application', 'channel', 'commands', 'guild', 'messages', 'misc', 'settings', 'user', 'voice']
      .map(name => 'packages/discord-types/enums/' + name + '.ts'),
  ];
  for (const file of upstream) {
    const key = 'Vencord-d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/' + file;
    const source = await execute(tar, ['-xOf', 'Vencord.zip', key], { ...options, encoding: 'buffer' });
    await write(file, source.stdout);
  }
  // Keep original module paths and imports. Only the consumer is activated.
  for (const [folder, ext] of [['imageFilename', 'ts'], ['fixImagesQuality', 'tsx'], ['noBlockedMessages', 'ts']]) {
    const key = 'Vencord-d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/' + folder + '/index.' + ext;
    const original = await execute(tar, ['-xOf', 'Vencord.zip', key], { ...options, encoding: 'buffer' });
    await write('src/plugins/' + folder + '/index.' + ext, original.stdout);
  }
  // Preserve the original CSS. These test rows supply the class names and
  // theme variables a host normally provides, without loading either plugin.
  for (const name of ['plainFolderIcon', 'reviewDB']) {
    const key = 'Vencord-d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/' + name + '/style.css';
    const original = await execute(tar, ['-xOf', 'Vencord.zip', key], { ...options, encoding: 'buffer' });
    await write('src/plugins/probe/' + name + '.css', original.stdout);
  }
  await write('src/plugins/probe/seed.ts', `
    localStorage.setItem("vencord.settings.v1", JSON.stringify({ showFullUrl: true, ignoreBlockedMessages: false }));
    localStorage.setItem("vencord.import.noBlockedMessages.v1", JSON.stringify({ ignoreBlockedMessages: true }));
  `);
  await write('src/plugins/provider/index.ts', `
    import definePlugin from "@utils/types";
    import { marker } from "./nested";
    export default definePlugin({name:"Provider", marker, start(){ throw Error("unexpected sibling startup"); }});
  `);
  await write('src/plugins/provider/nested.ts', `
    import "@plugins/probe/Link";
    globalThis.helperRuns = (globalThis.helperRuns || 0) + 1;
    export const marker = {};
  `);
  await write('src/plugins/probe/index.tsx', `
    import "./local.css";
    import "./plainFolderIcon.css";
    import "./reviewDB.css";
    import definePlugin from "@utils/types";
    import { useState } from "@webpack/common";
    import { Button } from "@components/Button";
    import { Link } from "@components/Link";
    import "./Link";
    import "@plugins/probe/Link";
    import { runtimeHashMessageKey } from "@utils/intlHash";
    // Expected values from the pinned library with Node's native TextEncoder.
    if (runtimeHashMessageKey("ABC_TEST") !== "wZSHhn" ||
        runtimeHashMessageKey("español_😺") !== "CmOHxJ" ||
        runtimeHashMessageKey("12345678".repeat(7)) !== "k/9ULv") throw Error("Original message key hash");
    import { formatDuration } from "@utils/text";
    import { Devs, IS_WINDOWS, IS_MOBILE } from "@utils/constants";
    import { Devs as same } from "@utils/constants.js";
    import { debounce } from "@shared/debounce";
    import { isNonNullish } from "@utils/guards";
    import { PermissionOverwriteType } from "@vencord/discord-types/enums";
    if (same !== Devs || !IS_WINDOWS || IS_MOBILE || !isNonNullish(0) || isNonNullish(null) ||
        formatDuration(125999) !== "02:05" || PermissionOverwriteType.MEMBER !== 1 ||
        typeof debounce(() => {}) !== "function") throw Error("Repository helper behavior");
    import "./seed";
    import filename from "@plugins/imageFilename";
    import quality from "@plugins/fixImagesQuality";
    import blocked from "@plugins/noBlockedMessages";
    import provider from "@plugins/provider";
    import sameProvider from "@plugins/provider/index";
    import { marker } from "@plugins/provider/nested";
    if (provider !== sameProvider || provider.marker !== marker || globalThis.helperRuns !== 1 ||
        blocked.settings.store.ignoreMessages !== true || "ignoreBlockedMessages" in blocked.settings.store ||
        blocked.settings.pluginName !== blocked.name || filename.settings.store.showFullUrl !== false)
      throw Error("Sibling imports lost module or settings identity");
    const src = "https://media.example.org/attachments/123/456/snow.gif?x=1&animated=true";
    const image = { src, width: 4000, height: 2400, contentType: "image/gif" };
    if (filename.getTitle(src) !== "snow.gif" || filename.getTitle("invalid") !== undefined ||
        filename.getTitle("https://example.org/a.txt") !== undefined)
      throw Error("Original filename selection");
    const frozen = quality.getSrc(image, true);
    const original = quality.getSrc({ ...image, trigger: "modal" });
    if (frozen !== "https://media.example.org/attachments/123/456/snow.gif?x=1&animated=false&format=webp&width=2000&height=1200" ||
        original !== "https://cdn.discordapp.com/attachments/123/456/snow.gif?x=1&animated=true" ||
        quality.getSrc({ ...image, contentType: "video/webm" }) !== undefined)
      throw Error("Original image URL transformation: " + frozen + " / " + original);
    filename.settings.store.showFullUrl = true;
    const parent = JSON.parse(localStorage.getItem("vencord.settings.v1"));
    const migrated = JSON.parse(localStorage.getItem("vencord.import.noBlockedMessages.v1"));
    if (filename.getTitle(src) !== src || "showFullUrl" in quality.settings.store ||
        parent.ignoreBlockedMessages !== false || "ignoreMessages" in parent ||
        "ignoreBlockedMessages" in migrated || !migrated.ignoreMessages)
      throw Error("Imported settings crossed plugin boundaries");
    globalThis.imageUrlChecks = true;
    import * as store from "@api/DataStore";
    globalThis.databaseResult = "pending";
    (async () => {
      const check = (value, step) => { if (!value) throw Error(step); };
      await store.setMany([["b", new Set(["first"])], [2, "two"], ["a", 1]]);
      await Promise.all([store.update("a", n => n+1), store.update("a", n => n+2)]);
      const items = await store.getMany(["a", "b", "missing"]);
      check(items[0] === 4 && items[1].has("first") && items[2] === undefined, "read and update");
      items[1].clear();
      check((await store.get("b")).has("first"), "clone");
      check((await store.keys()).join() === "2,a,b" && (await store.values())[0] === "two", "order");
      check((await store.entries())[1][1] === 4, "entries");
      const other = store.createStore("private", "data");
      await store.set("a", 9, other);
      try {
        await store.setMany([["a", 0], ["big", "x".repeat(65536)]]);
        throw Error("quota not enforced");
      } catch (e) { check(e instanceof RangeError, "quota"); }
      check(await store.get("a") === 4, "rollback");
      await store.delMany([2, "a"]);
      await store.del("b");
      check((await store.keys()).length === 0 && await store.get("a", other) === 9, "deletion");
      await store.clear(other);
      check((await store.keys(other)).length === 0, "clear");
      globalThis.databaseResult = "ok";
    })().catch(err => globalThis.databaseResult = String(err));
    globalThis.disabledClick = false;
    export default definePlugin({
      name: "SharedComponents",
      patches: [{ find: "#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}",
        replacement: { match: /(Account)/, replace: "$self.Controls,{Base:$1," } }],
      Controls() {
        const [count, setCount] = useState(0);
        if (typeof Link !== "function" || globalThis.localLink !== 1) throw Error("Component name collision");
        return <div style={{"--control-primary-background-default":"#123456","--control-primary-background-hover":"#4455cc"}}>
          <Button className="custom" onClick={() => setCount(count + 1)}>{"Count " + count}</Button>
          <Button disabled onClick={() => globalThis.disabledClick = true}>Disabled</Button>
          <div className="vc-plainFolderIcon-plain" style={{height:16,"--badge-background-default":"#00f"}} />
          <div className="vc-rdb-vote-column-up-selected" style={{height:16,"--status-positive":"#0f0"}} />
          <div className="vc-rdb-vote-column-down-selected" style={{height:16,"--status-danger":"#f00"}} />
        </div>;
      }
    });
  `);
  // Exercise the real callback independently of its unsupported idle patch.
  // Keep the upstream file byte-for-byte and invoke it only in this worker.
  const idle = await execute(tar, ['-xOf', 'Vencord.zip',
    'Vencord-d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/customIdle/index.ts'],
  { ...options, encoding: 'buffer' });
  await write('src/plugins/notice/original.ts', idle.stdout);
  await write('src/plugins/dialogs/index.tsx', `
    import definePlugin from "@utils/types";
    import { Modal, openModalLazy, closeAllModals } from "@webpack/common";
    import { ModalAPI, ModalRoot, ModalHeader, ModalContent, ModalFooter, ModalCloseButton } from "@utils/modal";

    export default definePlugin({
      name: "DialogProbe",
      start() {
        const state = globalThis.dialogTest = {requests:0, closed:0, renders:0, actions:0};
        const legacy = props => {
          state.renders++;
          return <ModalRoot {...props} size="small">
            <ModalHeader><div>Title</div><ModalCloseButton onClick={props.onClose} /></ModalHeader>
            <ModalContent><p>Legacy body</p></ModalContent>
            <ModalFooter><button onClick={() => { state.actions++; props.onClose(); }}>Continue</button></ModalFooter>
          </ModalRoot>;
        };
        const options = {modalKey:"legacy", onCloseRequest:() => state.requests++, onCloseCallback:() => state.closed++};
        state.open = () => ModalAPI.openModal(legacy, options);
        state.close = () => ModalAPI.closeModal("legacy");
        state.load = () => openModalLazy(async () => props => <Modal {...props} title="Lazy" size="lg">
          <p>New body</p>
        </Modal>, {onCloseCallback:() => state.closed++});
        state.clear = closeAllModals;
        state.cancelLoad = () => {
          state.load();
          closeAllModals();
        };
        if (state.open() !== "legacy" || state.open() !== "legacy") throw Error("Bad dialog key");
      }
    });
  `);
  await write('src/plugins/notice/index.tsx', `
    import definePlugin from "@utils/types";
    import original from "./original";
    import { currentNotice, noticesQueue, showNotice, NoticeColors } from "@api/Notices";
    let calls = 0;
    globalThis.idleActions = [];
    globalThis.checkReturn = () => { original.handleOnline(); original.handleOnline(); };
    globalThis.noticeState = () => [currentNotice?.message ?? "empty", noticesQueue.length, calls].join(":");
    globalThis.showAgain = () => showNotice({
      message: "First", color: NoticeColors.WARNING, buttonText: "Next",
      callback({ event, dismiss }) { if (event.type === "click") calls++; dismiss(); }
    });
    export default definePlugin({
      name: "QueueProbe",
      flux: { IDLE(event) { idleActions.push(event.idle); } },
      start() {
        showAgain();
        showNotice({ message: "Second", color: NoticeColors.DANGER });
        if (!currentNotice.id || currentNotice.id === noticesQueue[0].id) throw Error("Notice identity");
      }
    });
  `);
  // Invoke the original helper in isolation, without simulating a Discord relationship event.
  for (const file of ['utils.ts', 'settings.ts']) {
    const source = await execute(tar, ['-xOf', 'Vencord.zip',
      'Vencord-d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/relationshipNotifier/' + file],
      { ...options, encoding: 'buffer' });
    await write('src/plugins/alerts/' + file, source.stdout);
  }
  await write('src/plugins/alerts/index.tsx', `
    import definePlugin from "@utils/types";
    import { notify } from "./utils";
    import { showNotification } from "@api/Notifications";
    import { openNotificationLogModal } from "@api/Notifications/notificationLog";
    import { Settings } from "@api/Settings";
    import * as DataStore from "@api/DataStore";
    import { WindowStore } from "@webpack/common";
    const actions = [];
    globalThis.changePosition = () => Settings.notifications.position = "top-right";
    globalThis.alertState = () => [
      document.querySelector(".vc-notification-title")?.textContent,
      document.querySelector(".vc-notification-p")?.textContent,
      actions.join(), document.hasFocus() === WindowStore.isFocused()
    ].join(":");
    globalThis.openLog = async () => {
      const rows = Array.from({ length: 16 }, (_, i) => ({
        id: String(i), title: "Local row " + (i + 1), body: "Test entry", timestamp: Date.UTC(2026, 0, 1, 0, i)
      }));
      await DataStore.set("notification-log", rows);
      openNotificationLogModal();
    };
    globalThis.logAction = label => {
      const button = [...document.bpDialog.querySelectorAll("button")].find(b => b.textContent === label);
      return !!button && VencordHost.event(button, "onClick", {});
    };
    globalThis.inspectLog = () => DataStore.get("notification-log").then(log => {
      globalThis.saved = log?.length === 1 && log[0].body === "Local test" && !!log[0].id && !("onClick" in log[0]);
    });
    export default definePlugin({
      name: "NotificationProbe",
      start() {
        notify("Local test", undefined, () => actions.push("original"));
        showNotification({ title: "Next", body: "Queued", permanent: true, noPersist: true,
          dismissOnClick: false, onClick: () => actions.push("click"), onClose: () => actions.push("close") });
      }
    });
  `);
  for (const [file, dest] of [['index.tsx', 'original.tsx'], ['style.css', 'style.css']]) {
    const source = await execute(tar, ['-xOf', 'Vencord.zip',
      'Vencord-d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/viewRaw/' + file],
      { ...options, encoding: 'buffer' });
    await write('src/plugins/feedback/' + dest, source.stdout);
  }
  await write('src/plugins/feedback/index.tsx', `
    import definePlugin from "@utils/types";
    import { createRoot, showToast } from "@webpack/common";
    import viewRaw from "./original";
    import { ClockIcon } from "@components/Icons";
    export default definePlugin({
      name: "FeedbackProbe",
      start() {
        const action = viewRaw.messagePopoverButton.render({content:""});
        action.onContextMenu({preventDefault(){}, stopPropagation(){}});
        globalThis.renderPaths = () => {
          const holder = document.createElement("div");
          document.body.append(holder);
          createRoot(holder).render(<div style={{display:"flex"}}>
            <ClockIcon height={24} width={24} fill="#5edca1" />
            <svg width="24" height="24" viewBox="0 0 24 24">
              <path fill="#ff0000" d="M2 12 Q7 0 12 12 T22 12 L22 22 H2 Z" />
            </svg>
            <svg width="24" height="24" viewBox="0 0 24 24">
              <path fill="#ff0000" d="M2 2 H20 V20 H2 Z M1 1 A8 8 0 2 1 8 8" />
            </svg>
          </div>);
        };
        globalThis.topFeedback = () => showToast({
          text:"Ready", variant:"success", position:"top", duration:260,
          icon:ClockIcon, iconColor:"#5edca1"
        });
      }
    });
  `);
  // The plugin imports its CSS first. Its own rules still follow the shared base styles.
  await write('src/plugins/probe/local.css', '.custom { background-color: #123478; }');
  await write('src/plugins/probe/Link.ts', 'globalThis.localLink = (globalThis.localLink || 0) + 1;');
  await write('src/components/Unread.ts', 'throw Error("unrelated-source");');
  await write('src/components/Escape.ts', 'import "../plugins/probe/Link";');
  const plugin = 'import definePlugin from "@utils/types"; export default definePlugin({name:"Invalid"});';
  await write('src/plugins/direct/index.ts', 'import "@components/../plugins/probe/Link";' + plugin);
  await write('src/plugins/transitive/index.ts', 'import "@components/Escape";' + plugin);
  await write('src/plugins/outside/index.ts', 'import "@plugins/probe/../feedback";' + plugin);
  await write('src/plugins/backtrack/index.ts', 'import "@plugins/backtrack/../probe/Link";' + plugin);
  await execute(tar, ['-acf', 'components.zip', 'src', 'packages'], options);
  const probe = await execute(audit, ['--test-components'], options);
  if (!probe.stdout.includes('PASS original CustomIdle handler deduplication action and worker-local event') ||
      !probe.stdout.includes('PASS original Vencord Notices queue') ||
      !probe.stdout.includes('PASS original Vencord modal utility legacy exports keys lazy cancellation callbacks and stop') ||
      !probe.stdout.includes('PASS original ViewRaw empty message toast') ||
      !probe.stdout.includes('PASS original Vencord Notifications') ||
      !probe.stdout.includes('PASS original notification history pages, preferences, cancellation and clear') ||
      !probe.stdout.includes('PASS original Button hover 0/75/150 ms, 50 ms leave and reduced motion') ||
      !probe.stdout.includes('PASS disabled control blocks clicks behind it without capture or callback') ||
      !probe.stdout.includes('PASS original ImageFilename and FixImagesQuality URL helpers') ||
      !probe.stdout.includes('PASS repository sibling identity, settings migration and lifecycle isolation') ||
      !probe.stdout.includes('PASS original DataStore transactions') ||
      !probe.stdout.includes('PASS original PlainFolderIcon and ReviewDB color-mix pixels hover and restore') ||
      !probe.stdout.includes('PASS original repository components TSX CSS nested hover mouse keyboard disabled isolation teardown'))
    throw Error('Incomplete component import checks.');
  console.log(probe.stdout.trim());
  return probe.stdout;
}
