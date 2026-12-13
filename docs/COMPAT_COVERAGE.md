# BetterPhoenix compatibility coverage record

The native manager runs a limited set of JavaScript packages in QuickJS-NG. It can load the bundled Oneko script and [local packages](LOCAL_PLUGINS.md). The host uses passive Windows layers for sprites and text panels. The separate D3D11 test channel remains available for probes. Renderer tests check D3D11 output in isolation. The [live verification record](IMPLEMENTATION_STATUS.md) distinguishes that evidence from visible behavior in Phoenix.

The [SpotifyControls fixture](VENCORD_COMPAT.md) renders the original React component and CSS through the shared native layer. [Placement and playback tests](IMPLEMENTATION_STATUS.md) covered one Phoenix build and a silent Windows player. Exact visual parity, an allocated sidebar slot, full pointer interaction and Spotify integration remain unverified. SpotifyCrack is unsupported.

See [VENCORD_COMPAT.md](VENCORD_COMPAT.md) for the QuickJS refcounting rules,
the DOM painter contract, and the verification gates.

## Runtime and bindings (implemented, gated)

| Contract | Binding | Notes |
| --- | --- | --- |
| `window.requestAnimationFrame` | message-queue timer, 100ms | multiple one-shot, cancellable requests |
| `window.matchMedia` | Evaluates simple `prefers-reduced-motion` queries against the Windows animation setting | Snapshot only. No change events or general media queries. |
| `window.innerWidth/innerHeight` | client window rect | refreshed each tick |
| `document.createElement` | host element record | `style`, `isConnected`, `tagName` |
| `element.style.{left,top,backgroundPosition}` | sprite surface from the original GIF sheet | 32px cells, CSS background-position semantics |
| `document.addEventListener("mousemove")` | sampled cursor in client space | frozen when cursor is outside the client |
| `document.body.appendChild` | adds the child to the native tree | |
| `console.{log,warn,error,info,debug}` | per-plugin ordered log | observed in the package gate |
| `setTimeout` / `setInterval` / `clear*` | same 100ms message-queue tick | no extra threads, no busy polling |
| `BdApi.Themes` | [Local library](VENCORD_COMPAT.md#installed-themes-and-plugin-changes) metadata, enabled state and switches | Original [Toggle Your Stuff](LOCAL_PLUGINS.md#switch-themes-and-plugins-with-a-shortcut) shortcut verified on Phoenix. No plugin-initiated downloads. |
| `BdApi.Plugins` changes | Request enable, disable, toggle or reload for an installed plugin | Manager approval required. Existing dependency checks apply. |
| `BdApi.Plugins.get` and `getAll` | [Installed metadata](LOCAL_PLUGINS.md#find-installed-plugins) for available plugins, including disabled entries | Read-only records in v0.1.12 and later. Cross-worker instances remain unavailable. |
| `BdApi.Plugins.isEnabled` and Vencord `isPluginEnabled` | [Manager switch state](LOCAL_PLUGINS.md#check-whether-another-plugin-is-enabled) in each worker | Tested before module initialization completes, on live changes, after a failed start, after restart and on removal |
| `localStorage` / `window.localStorage` | persistent strings scoped to the plugin ID | restart, Unicode and clearing covered |
| `window.addEventListener` / `removeEventListener` | per-runtime listener list; aborted `signal` removes the entry | `beforeunload` is dispatched once during stop() |
| `AbortController` | constructor on both `window` and the global object (bare `new AbortController()` resolves through global scope) | |
| `requestAnimationFrame` timestamp | advances +100ms per tick | Oneko uses its own 100 ms interval |
| Plugin lifecycle | start, stop, reload and saved activation | one process per enabled script in the desktop app |
| BD/Vencord package discovery | `manifest.json` + `index.js` or a local `.plugin.js` file | no Oneko-specific loader |
| `BdApi.DataStore` (get/set/delete) | persistent string storage | observed in the package gate |
| `BdApi.Data` and bound `new BdApi(name).Data` | save, load and delete JSON values | scoped to the plugin ID |
| [`BdApi.UI.showToast` and Vencord `showToast`](VENCORD_COMPAT.md#toast-messages) | Native feedback, type, duration, icons and Quick CSS in v0.1.8 and later | Five messages per edge per worker. Workers can overlap. The manager retains one pending message per worker. |
| [`BdApi.UI.createTooltip` and `title`](LOCAL_PLUGINS.md#tooltips) | Native text hints in a plugin-owned panel. Static and bound calls, `mouseenter` and `mouseleave`, manual show and hide | One at a time. No HTML, popup hints or access to the Discord tree. |
| `module.exports` object or class | host invokes start after eval and stop before teardown; a throwing start fails the plugin with the original error | observed in the package gate (`bd-lifecycle`) |
| [`BdApi.Patcher`](VENCORD_COMPAT.md#betterdiscord-method-patches) | Static and bound methods in one worker | Prototype, dispatcher and React callbacks. Native methods and other workers are inaccessible. |
| [BetterDiscord and Vencord dialogs](VENCORD_COMPAT.md#plugin-dialogs) | v0.1.13 supports React content, actions, focus, scrolling and cleanup | ViewRaw uses a synthetic message. Live message menus still need a provider. |
| [`BdApi.Logger`](VENCORD_COMPAT.md#plugin-logging) | Worker-local logging | Entries stay in the plugin log. |
| [BetterDiscord settings](VENCORD_COMPAT.md#betterdiscord-settings) | v0.1.14 supports original React, DOM and selected HTML form panels, the settings builders, selected `BdApi.Components` and changelogs | [Original demo and native controls](LOCAL_PLUGINS.md#betterdiscord-settings-in-phoenix). Tables and browser-specific controls remain unsupported. |
| other `BdApi` members (Alerts, Modal, webpack, Notifier) | getter reports an unsupported contract | explicit rejection, never silent no-op |
| `Vencord`, `require` | getter throws actionable TypeError | explicit rejection, never silent no-op |
| [Plugin events](LOCAL_PLUGINS.md#plugin-events) | Vencord `flux` declarations and dispatcher lookup in both APIs | Ordered local delivery and Windows media updates. No Discord channel, message or voice provider. |
| [Linked plugins](LOCAL_PLUGINS.md#linked-plugins) | Literal Vencord dependencies and JavaScript folder manifests | Worker tests cover transitive order, missing IDs, cycles, restart and rollback. The desktop test accepts and declines linked changes. |
| Vencord source import | Local TS, TSX, JS, JSX and CSS with static dependencies | Original Oneko and SpotifyControls entry points run in native tests. Raw TS files still require import. |

## Native Quick CSS

The [theme library](GETTING_STARTED.md#install-and-manage-themes) uses the same cascade across ordered stylesheets and Quick CSS. The [verification record](IMPLEMENTATION_STATUS.md#theme-library-checks) covers exact original bytes, direct links, rollback, independent overrides and live outline changes. Automatic theme updates are still open.

The native editor reads local UTF-8 CSS and applies supported palette variables to a copy of the base palette. Surface colors can blend against the base or set opacity on identified wallpaper panels. Neutral borders can have their own alpha. Text and accents require opaque colors. Tests exercise variable aliases, lookups, fallback, removal, invalid edits and persistence. After a desktop test build, run `node scripts/validate-theme-css.mjs theme.css` for strict diagnostics or `node scripts/extract-theme-palette.mjs theme.css` to write a new JSON palette. Both tools run the same native compiler. The exporter preserves defaults for missing slots and refuses to overwrite an existing file. Their output alone cannot certify a theme in Phoenix. The build uses repository fixtures only.

## Not supported (explicit gaps, not silently omitted)

- Full `BdApi` and Vencord coverage. The [supported APIs](LOCAL_PLUGINS.md) include plugin-owned React trees and menus. Discord internal modules, native menu patches, general webpack search and access to another plugin’s instance remain unavailable.
- Arbitrary browser selectors, layout, stylesheet URL imports and file watching.
- Dynamic imports, arbitrary node_modules dependencies, out-of-folder dependencies and general TypeScript project configuration.
- Complete browser DOM and network access. The source host serves a small offline cache of pinned resources.
- Live media query listeners and CSS `@media` rules. [Panel transitions](VENCORD_COMPAT.md#panel-motion-and-visual-effects) honor the Windows animation setting directly.

## Oneko

The built-in Oneko package and the original Vencord wrapper use different upstream script revisions. The wrapper requests the [pinned engine](../scripts/vencord-tools/oneko-c4ee663.js) and uses the same GIF as the built-in package. [Resource hashes](../scripts/vencord-tools/assets.json) identify the exact cache entries. The native C++ transcription remains a differential test fixture.

## Gates (all run by `node scripts/build-native.mjs --desktop --test`)

- `oneko-js-live-adapter`: original JS + original GIF through the real
  PluginHost; lifecycle, two-runtime isolation, failed-start cleanup, honest
  CPU/working-set metrics (GetProcessTimes kernel+user; single-instant samples).
- `bd-package-discovery`: generic BD package discovery, shared console/timer/
  storage contracts, independent module graphs, local import boundaries and rejection of uncompiled TypeScript in the JavaScript loader.
- `theme-css-validator`: fixture theme classification.