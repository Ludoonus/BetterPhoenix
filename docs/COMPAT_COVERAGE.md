# BetterPhoenix compatibility coverage record

BetterPhoenix hosts original plugin code in separate QuickJS-NG workers. [Local packages](LOCAL_PLUGINS.md) can create panels, settings, dialogs and menus. The [live verification record](IMPLEMENTATION_STATUS.md) distinguishes the results of isolated tests from effects verified on the native Phoenix window.

The [SpotifyControls fixture](VENCORD_COMPAT.md) renders the original React component and CSS through the shared native layer. [Placement and playback tests](IMPLEMENTATION_STATUS.md) covered one Phoenix build and a silent Windows player. Exact visual parity, an allocated sidebar slot, full pointer interaction and Spotify integration remain unverified. SpotifyCrack is unsupported.

See [VENCORD_COMPAT.md](VENCORD_COMPAT.md) for the QuickJS refcounting rules,
the DOM painter contract, and the verification gates.

## Runtime and bindings (implemented, gated)

| Contract | Binding | Notes |
| --- | --- | --- |
| `window.requestAnimationFrame` | Active panel animations request a 16 ms timer. The regular worker tick is 100 ms. | One-shot, cancellable requests. Timing depends on the Windows message queue. |
| `window.matchMedia` and `resize` | [Viewport, scheme and motion queries](VENCORD_COMPAT.md#responsive-panels), change listeners and cleanup | Plugin document viewport only. |
| `location` and `document.URL` | Local document address `about:blank` | Read-only. No Discord URLs or browser navigation. |
| [Images and tabs](VENCORD_COMPAT.md#local-image-previews-and-dialog-tabs) | Bounded local previews, object fitting, accessible tab groups and modal inputs | First image frame only. No remote image requests. |
| `window.innerWidth/innerHeight` | client window rect | refreshed each tick |
| `document.createElement` | host element record | `style`, `isConnected`, `tagName` |
| `element.style.{left,top,backgroundPosition}` | sprite surface from the original GIF sheet | 32px cells, CSS background-position semantics |
| [Mouse and pointer movement](LOCAL_PLUGINS.md#pointer-movement-in-plugins) | Sampled client positions, mouse deltas, capture, once and abort | Suppressed at rest and outside the visible client. |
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
| [Plugin events](LOCAL_PLUGINS.md#plugin-events) | Vencord `flux` declarations and dispatcher lookup in both APIs | Ordered local delivery, callback dependencies, Windows media updates and [voice panel presence](LOCAL_PLUGINS.md#show-call-duration). No channel, message or voice member data. |
| [Linked plugins](LOCAL_PLUGINS.md#linked-plugins) | Literal Vencord dependencies and JavaScript folder manifests | Worker tests cover transitive order, missing IDs, cycles, restart and rollback. The desktop test accepts and declines linked changes. |
| [Global plugin colors](VENCORD_COMPAT.md#colors-from-enabled-plugins) | Opaque named colors from active worker styles, including neutral HSL tokens | A local settings editor alone cannot change the running theme. The manager, worker and renderer must support the palette message. |
| Vencord source import | Local TS, TSX, JS, JSX and CSS with static dependencies | Original Oneko and SpotifyControls entry points run in native tests. Raw TS files still require import. |

## Native Quick CSS

[Text field edges](GETTING_STARTED.md#style-text-fields) and the [current page link](GETTING_STARTED.md#outline-the-current-page-link) share a geometry reader, menu clipping and the native composition path. The [field reader](../native/desktop/navigation_fields.hpp) restricts queries to control metadata. It skips password controls and unknown password state.

The [theme library](GETTING_STARTED.md#install-and-manage-themes) uses the same cascade across ordered stylesheets and Quick CSS. The [verification record](IMPLEMENTATION_STATUS.md#theme-library-checks) covers exact original bytes, direct links, rollback, independent overrides and live outline changes. Automatic theme updates are still open.

[Watch file](GETTING_STARTED.md#watch-a-css-file) follows one approved, local stylesheet until you stop, edit the theme in the manager or quit. Imports and changes to other files stay separate.

The native editor reads local UTF-8 CSS and applies supported palette variables to a copy of the base palette. Surface colors can blend against the base or set opacity on identified wallpaper panels. Neutral borders can have their own alpha. Text and accents require opaque colors. Tests exercise variable aliases, lookups, fallback, removal, invalid edits and persistence. After a desktop test build, run `node scripts/validate-theme-css.mjs theme.css` for strict diagnostics or `node scripts/extract-theme-palette.mjs theme.css` to write a new JSON palette. Both tools run the same native compiler. The exporter preserves defaults for missing slots and refuses to overwrite an existing file. Their output alone cannot certify a theme in Phoenix. The build uses repository fixtures only.

## Not supported (explicit gaps, not silently omitted)

- Full `BdApi` and Vencord coverage. The [supported APIs](LOCAL_PLUGINS.md) include plugin-owned React trees and menus. Discord internal modules, native menu patches, general webpack search and access to another plugin’s instance remain unavailable.
- Arbitrary browser selectors, page layout and automatic refresh of entire theme folders. [Reviewed linked CSS](GETTING_STARTED.md#install-and-manage-themes) supports a subset of HTTPS imports.
- Dynamic imports, arbitrary node_modules dependencies, out-of-folder dependencies and general TypeScript project configuration.
- Complete browser DOM and network access. The source host serves a small offline cache of pinned resources.
- Arbitrary CSS media features and browser-only display modes. [Supported conditions](VENCORD_COMPAT.md#responsive-panels) are shared with native panel styles.

## Original plugin checks

The [test record](IMPLEMENTATION_STATUS.md#what-works-in-the-current-checkout) distinguishes startup from working controls. The [Vencord catalog](research/VENCORD_RUNTIME.tsv) records these results for each pinned entry. A settings editor can still be usable while the underlying Discord feature is unavailable.

[Enabled styles](VENCORD_COMPAT.md#colors-from-enabled-plugins) can set supported native colors. The ZIP test uses the original ClientTheme entry beside an independent BetterDiscord plugin. It checks temporary colors, Quick CSS priority, mode changes, settings, restart and disabling each plugin. The [player test](VENCORD_COMPAT.md#placement-in-phoenix) exercises a separate media and layout path with a local Windows player.

The built-in Oneko package and the original Vencord wrapper use different upstream script revisions. The wrapper requests the [pinned engine](../scripts/vencord-tools/oneko-c4ee663.js) and uses the same GIF as the built-in package. [Resource hashes](../scripts/vencord-tools/assets.json) identify the exact cache entries. The native C++ transcription remains a differential test fixture.

## Gates (all run by `node scripts/build-native.mjs --desktop --test`)

- `oneko-js-live-adapter`: original JS + original GIF through the real
  PluginHost; lifecycle, two-runtime isolation, failed-start cleanup, honest
  CPU/working-set metrics (GetProcessTimes kernel+user; single-instant samples).
- `bd-package-discovery`: generic BD package discovery, shared console/timer/
  storage contracts, independent module graphs, local import boundaries and rejection of uncompiled TypeScript in the JavaScript loader.
- `theme-css-validator`: fixture theme classification.