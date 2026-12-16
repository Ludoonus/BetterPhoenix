# Vencord / BetterDiscord Plugin Compatibility (QuickJS runtime)

The [local plugin guide](LOCAL_PLUGINS.md) documents the current QuickJS subset. Verify the original entry point, UI, styles and event paths against the [compatibility requirements](../PLAN.md#what-counts-as-compatible). Native replacements receive no credit. An original script passing a fixture cannot prove that its UI or actions work in Phoenix.

## Source import

For normal use, follow [Install a Vencord plugin](LOCAL_PLUGINS.md#install-a-vencord-plugin). The desktop app embeds the import tools. It runs Sucrase and a module lexer in a short-lived compiler context and validates generated JavaScript without executing the plugin. Activation runs the installed copy in a QuickJS worker. No npm install, network fetch or web renderer is required at runtime.

Supported entries have a literal `definePlugin` name. The importer reads the name and [dependency list](LOCAL_PLUGINS.md#linked-plugins) from the definition using the pinned Sucrase parser. Declared dependencies must be a literal array of IDs. Each ID starts with a letter or digit and may contain ASCII letters, digits, spaces, underscores, dots or hyphens, up to 80 characters. The importer follows static local TS, TSX, JS, JSX and CSS imports, supports `?managed` CSS and a [limited host module list](../scripts/vencord-aliases.mjs). Limits are 160 modules, 1 MiB per source file, 4 MiB total source and 8 MiB compiled. General network requests, dynamic imports, browser-only plugins and arbitrary Webpack patches are unsupported.

In version 0.1.6, the importer follows static references into the same repository ZIP. It reads `@components/`, `@utils/` and `@shared/` from the corresponding folders under `src/` and `@vencord/discord-types/enums` from `packages/discord-types/enums/`. The host supplies the error boundary, Discord operations and logging. A registered adapter can fill a missing import, including in a standalone folder. A standalone import never searches parent folders.

Each root has its own path boundary. All roots share the module cache, size limits and deadline. An explicit `.js` reference can resolve to a TypeScript source file if JavaScript is absent. Import the ZIP again to pick up upstream changes. Imports of `@plugins/<selected-folder>` and its subpaths share module identity with relative imports. A `file://` import reads a relative text resource under the same path and size limits. The importer keeps the text separate from executable modules, even for a TSX example. In v0.1.12, the importer reads `~git-hash` from the Git archive comment and `~git-remote` from the root `package.json` repository field. It supplies the seven-character revision and GitHub owner/repository declared by the archive. These values are metadata only. A fork may still declare its upstream repository. Repacking a ZIP can discard the revision, so keep the original download. No Git installation or local checkout is required.

The [pinned catalog](research/VENCORD_IMPORT.tsv) records 168 successful compilations in the current source. Versions 0.1.12 through 0.1.14 compiled 167. The v0.1.11 release compiled 148 and v0.1.10 compiled 135. Versions 0.1.8 and 0.1.9 compiled 133. Version 0.1.7 compiled 131 and 0.1.6 compiled 113. The compiler does not run their code.

### Local Vencord imports

Use [Discover in Discord Settings](GETTING_STARTED.md#import-custom-vencord-plugins) to bring over a local file or a `userplugins` library. The [per-entry report](research/VENCORD_LOCAL.tsv) checks the same 168 pinned originals in three ways.

| Sources available | Result |
| --- | ---: |
| The original entry file by itself | 77 compiled |
| The same entry with shared Vencord modules | 113 compiled |
| The complete plugin folder with shared Vencord modules | 168 matched the repository output byte for byte |

The 55 remaining single files requested local dependencies. Preserve those folders. The folder comparison includes generated JavaScript, styles and metadata. It says nothing about whether the plugin’s actions work on Phoenix. See the [runtime results](research/VENCORD_RUNTIME.tsv) separately.

The application verifies the pinned archive once per batch. If a needed module is missing, **Get Vencord files** uses the same source as **Browse Vencord**. It retries blocked entries while keeping earlier reviewed bytes and selections. An existing complete repository retains its own revision. An individual source file has no access to adjacent files through the compiler.

To reproduce the three comparisons add `--inspect-userplugins` to the [repository ZIP check](#verify-the-repository-zip). The native test compiles the original entries in a fresh folder, repeats with the verified cache and compares the complete packages against the ZIP. It rejects a changed table, missing entry or duplicate result.

### Imports from other plugins

**Version 0.1.11 and later.** Choose the full [repository ZIP](#verify-the-repository-zip). A static `@plugins/<folder>` import loads that folder’s index module. Paths such as `@plugins/<folder>/images` resolve inside the named folder. Relative paths cannot leave it. Imports back into the selected plugin reuse its module cache, including during cycles. All imports count toward the same size and execution limits. Loose folders and standalone archives cannot read sibling folders.

When you enable a plugin, the imported modules’ top-level code runs in its worker with its permissions. Only the selected plugin receives lifecycle calls. Imported definitions do not automatically enable plugins, register their patches or satisfy [declared plugin dependencies](LOCAL_PLUGINS.md#linked-plugins). Each imported folder has a separate settings key within the selected worker. The helper’s copy does not synchronize with a separately installed plugin. A top-level `migratePluginSetting` can move an old key before startup when the owner matches and the new key has no saved value.

In v0.1.12 and later, selecting the whole extracted repository uses the same resolver for source files. The desktop test imports SpotifyControls from both formats and compares the complete generated graph. The picker reads referenced files on demand, skips linked folders and rejects hard-linked source files. Folder imports have no Git archive comment. Use the original download for `~git-hash`.

SpotifyControls imports the original OpenInApp definition from the full repository. In v0.1.12 and later, a standalone folder can also read a sibling’s exported name. The compiler permits that shortcut only for a default import whose uses are all direct `.name` reads. The [inventory](COMPATIBILITY_BACKLOG.csv) supplies the exact spelling. The portable test parses every original entry and compares all 168 names with the inventory. A name lookup never installs or starts another plugin.

Choose the complete repository for code, settings and named exports. For example, ShowConnections calls `handleLink` on OpenInApp. It needs the original module even though SpotifyControls only checks its name. Repository imports never fall back to metadata if a sibling source file is missing. Native redirect helpers remain unavailable. QuickReply and MessageClickActions import their dependencies but still need a live message provider. The manager leaves them disabled and explains what is missing.

The [keyboard connection](LOCAL_PLUGINS.md#vencord-keyboard-listeners) delivers explicitly approved keydown events to the original plugin document. A direct value import of `MessageStore` marks a shortcut listener as requiring message history. An installed Vencord worker can request `SettingsRouter.openUserSettings()` synchronously from a permitted press. Named subpages, general key capture and browser shortcuts are unavailable.

### Plugin registry

In v0.1.12 and later, a Vencord worker can look up plugins through `~plugins`, `@api/PluginManager` or `Vencord.Plugins.plugins`. The selected entry and its explicitly imported siblings expose their actual exports. Only the selected entry starts. A name-only import does not create an installed plugin.

Other installed Vencord files expose read-only names and descriptions, including disabled files. Each runs in a separate worker when enabled. Looking one up never evaluates its code or grants access to its functions or settings. The manager publishes changes to installed files. BetterDiscord files use [their own discovery API](LOCAL_PLUGINS.md#find-installed-plugins).

`PluginMeta` carries the source folder for the selected entry and its imports. Older saved graphs and isolated peers can lack a folder name. `ExcludedPlugins` lists platform exclusions from the pinned desktop catalogue. Neither list proves that a plugin runs in Phoenix. Settings visibility and restart checks call the definition’s predicates in its own worker.

The resolver also follows original modules under `src/api` inside the selected repository. Loading a registry such as `MessageAccessories` provides its original code. It cannot supply a live message stream, a Discord message cache or a member list.

### Worker utilities

The importer packages only the libraries a plugin imports. It includes the pinned `gifenc` encoder, `p-limit` task queue and the synchronous `deflateSync` and `inflateSync` exports of `fflate`. The Windows worker test encodes a two-pixel GIF, checks an exact compression round trip, and runs three asynchronous tasks in order. These tests cover local operations. Remote worker scripts and cloud sync remain unavailable.

**Versions 0.1.9 and later** expose `URL` and `URLSearchParams` on both the worker global and `window`. The [pinned pure JavaScript implementation](../scripts/vencord-tools/url.cjs) loads on first access. Plugins can resolve relative paths, parse hostnames, and edit repeated query parameters without starting React or a browser. Parsing a URL grants no network or navigation access.

The [component check](../scripts/lib/vencord-component-probe.mjs) imports unmodified ImageFilename and FixImagesQuality source files from the pinned ZIP. It calls their helpers with local examples to check filenames, content types, size limits, frozen GIFs and original image URLs. The Discord attachment hooks those plugins require are still unavailable.

Both plugin formats have a UTF-8 `TextEncoder` with `encode` and `encodeInto`. The Vencord worker bundles the original `@intrnl/xxhash64` 0.1.2 package pinned by [Vencord's lockfile](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/pnpm-lock.yaml). The [portable check](../scripts/lib/vencord-component-probe.mjs) runs the repository's original `@utils/intlHash` against ASCII, Unicode and multi-block inputs. The one-shot `hash` function is the path used by that helper. Two successive 60-byte updates can throw in the upstream streaming API, also reproduced under Node.

The Windows host exposes the Vencord production desktop build flags to every imported module. BetterPhoenix manages updates independently.

The worker loads ordinary shared stylesheets before plugin styles, so equal-specificity plugin rules win even when the entry point imports its CSS first. Managed stylesheets stay under plugin control.

For nested styles, see [Quick CSS on plugin panels](#quick-css-on-plugin-panels). It supplies overridable dark control colors. It lacks a full browser cascade, all Discord theme values and exact native layout parity.

The [resource manifest](../scripts/vencord-tools/assets.json) pins two script versions and a shared GIF by URL and SHA-256. The original [Vencord Oneko](../tests/fixtures/bd-package/ts-fixture/index.ts) and [BetterDiscord OnekoPlugin](../tests/fixtures/oneko-betterdiscord/) each fetch their requested version from the offline registry. Other URLs fail. Each wrapper runs its own startup and teardown logic.

### Dedicated workers and async startup

Both plugin formats can start a classic `Worker` from a `Blob` URL they create themselves. `Blob` accepts strings, byte views and other blobs. `fetch` can read a local object URL or an existing packaged text resource as text, JSON, a blob or an array buffer. `TextEncoder` and `TextDecoder` handle UTF-8. The worker gets its own QuickJS runtime, message events, timers and microtasks. It has no DOM, plugin APIs, filesystem or network connection. Worker creation is on demand and an idle worker waits for a message or timer.

| Resource | Per plugin or worker |
| --- | --- |
| Active dedicated workers | Two per plugin |
| Worker script and JS heap | 512 KiB of local script, 16 MiB of JS heap per worker |
| Posted values | 1 MiB serialized per message, 64 messages and 2 MiB per queue |
| Blobs and object URLs | 4 MiB per blob, 128 simultaneous URLs per plugin |

Message copies preserve repeated references, cycles and typed arrays. An explicit transfer list can hand off an `ArrayBuffer`. Failed sends keep the source attached. Shared memory, nested workers, JavaScript modules in workers, and loading scripts from remote URLs remain outside this contract. Termination cancels pending work and joins the thread before the plugin context is freed.

The host awaits `start()` and `stop()` within the existing 250 ms lifecycle budget. During that time it services local microtasks, timers and worker replies. Rejected or stalled startup leaves the plugin inactive and discards uncommitted settings. Plugins waiting for an unavailable service can still fail to start.

The [native tests](../native/plugins/compat/async_tests.hpp) check an independent BetterDiscord consumer, the real `WorkerClient` from `@vap/core/ipc` with a test responder, and cleanup over 100 reloads. The [original Shiki entry](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/shikiCodeblocks.desktop/api/shiki.ts) requests a remote worker script. The opt-in pinned ZIP test verifies the failed request leaves the plugin disabled. Highlighting still needs those resources, WebAssembly and a native code-block connection.

### Local audio

The [worker](../native/plugins/compat/audio.inc) supports `new Audio()` and `document.createElement("audio")` on the plugin document. It loads the playback code on demand. WAV and MP3 data come from the same plugin’s Blob URLs or inline base64. The [Windows player](../native/plugins/compat/audio_win32.hpp) accepts up to four open or playing clips per worker, each up to 4 MiB. Stop releases the players. A disabled editor or offline catalog probe cannot start playback.

Use [the muted playback test](../native/plugins/compat/audio_tests.hpp) on Windows with an audio device. From an empty working directory, run the test build’s `bd-package-tests.exe --test-local-audio`. It generates digital silence, mutes the element and checks both formats, source replacement, load and play events, pause, seek, resume, completion and teardown. The standard suite covers denied output, cancellation and invalid sources without an audio device.

There is no URL streaming, codec download, output device selection or Web Audio graph. Treat a rejected `play()` promise or an `error` event as a failed sound.

### BetterDiscord markup

[`BdApi.DOM.parseHTML`](https://docs.betterdiscord.app/api/DOM#parsehtml) works on both the global API and a named instance. One top-level node returns that node. Multiple nodes return an array with `item(index)`. Passing `true` returns a document fragment. Appending a fragment transfers its children in order. You can attach click listeners before insertion.

~~~js
const group = BdApi.DOM.parseHTML('<strong>Status</strong><button id="refresh">Refresh</button>', true);
const button = group.querySelector("#refresh");
button.addEventListener("click", () => { button.textContent = "Updated"; });
const panel = document.createElement("div");
panel.appendChild(group);
~~~

The [worker parser](../native/plugins/compat/inline_markup.inc) supports common text and container tags, tables, lists, labels, buttons, classes, IDs, titles, roles, disabled state, data attributes and ARIA attributes. The same parser handles `innerHTML` writes and formatted React text. Unsupported tags remain text. HTML event attributes, URLs and inline styles are ignored. Attach listeners in JavaScript and use plugin stylesheets. Serialization is limited to the supported subset. Browser error recovery and live NodeList methods are outside this implementation.

From v0.1.30, [`onAdded` and `onRemoved`](https://docs.betterdiscord.app/api/DOM) observe the plugin’s own document body. An existing match is delivered immediately. Later changes, including the removal of a matching element’s parent, are delivered once. A cancellation function lets you stop waiting. No Windows accessibility or desktop polling is involved.

[`DOM.animate`](https://docs.betterdiscord.app/api/DOM#animate) uses the worker’s native frame queue. You can supply an [easing function](https://docs.betterdiscord.app/api/AnimateOptions) or cancel a running animation. `performance.now()` and frame timestamps use the same monotonic clock. A visible panel with outstanding frame requests shares the CSS motion timer. The worker releases it when animation work ends or the window hides. This timer affects changes inside a panel. [Window attachment](#placement-in-phoenix) determines how the panel follows the client.

### Local files and code previews

The Windows [file picker](../native/plugins/compat/panel_files.hpp) distinguishes path-only settings from content requests. The original BetterDiscord demo uses **Share paths**. In a visible plugin dialog, a user action can open one content prompt through an HTML file input. A separate Save As dialog accepts a validated JSON blob with a suggested name. The user chooses the destination. The [local file adapter](../native/plugins/compat/panel_local_file.hpp) checks the selected file for reparse points and rejects network drive paths and alternate data streams. No open-by-path API is exposed.

- **Local input** supports up to 32 files and 4 MiB combined. The plugin sees a snapshot through `FileList`, `File`, `Blob` and `FileReader`. The [event bridge](../native/plugins/compat/file_inputs.inc) drops stale selections if the dialog or input changed. The [reader](../native/plugins/compat/local_reader.inc) handles local blob URLs and base64 data URLs. An [image check](../native/plugins/compat/web_images.hpp) decodes the first frame locally with Windows Imaging Component, up to 4,096 pixels per side and 4,194,304 pixels total.
- **Local output** accepts a nonempty JSON document up to 4 MiB. The native dialog asks before replacing a file. The writer stages the bytes beside the chosen file and commits them together. Plugins that expect an arbitrary browser download directory, external images or unrestricted file writes still need other APIs.
- **Formatted code** uses a [lazy syntax module](../scripts/vencord-tools/syntax.cjs) with 14 bundled grammars. The [inline renderer](../native/plugins/compat/inline_markup.inc) uses the same inert plugin markup as BetterDiscord. No document engine, external stylesheet or script is loaded. An individual highlight call accepts up to 16,384 UTF-16 code units. A fragment can contain up to 256 text and formatting nodes at 12 levels of nesting. Tables share column widths across rows and sections. Merged cells still need layout support.

The normal archive check opens the original EditUsers buttons and checks literal text, numbered rows, visible color and unclipped glyphs in the ShikiCodeblocks editor. To exercise Windows dialogs as well, keep the interactive desktop free and run this against an isolated build and the [pinned ZIP](research/VENCORD_RUNTIME.tsv).

~~~powershell
node scripts/check-portable.mjs --vencord-zip C:\path\to\Vencord.zip --vencord-files
~~~

The opt-in test uses generated files. It checks cancellation, incorrect image data, a file above the input limit, export, reload and a byte comparison. Neither editor test runs the plugin’s startup hook. The native user menu and live message highlighter remain unsupported.

### Configure without activating

[Configure](LOCAL_PLUGINS.md#configure-a-disabled-plugin) starts a temporary worker only after the user approves the installed file. The process reads the existing plugin profile and evaluates the module. Its settings factory and event handlers can run code and write settings. BetterPhoenix skips the plugin’s startup and shutdown hooks, leaves the enable switch unchanged and never publishes the worker’s command registry, shortcuts or media controls. Only an explicit settings request can open a panel. Closing the dialog, leaving the editor or quitting the manager releases the worker. Native DLLs and multi-file SDK projects are outside this mode.

The `configuration` column in the [catalog](research/VENCORD_RUNTIME.tsv) records a second, independent test. It asks for the real editor, opens it above an offscreen test owner and counts accessible children other than the dialog’s Close button. A control counts even when its live data provider is absent. Inspect individual behavior separately.

| Result | Observation |
| --- | --- |
| `controls` | Controls appeared, no React boundary reported a failure and the dialog closed cleanly. |
| `partial` | At least one control appeared, but a component failed to render. |
| `no-controls` | The dialog opened without any other accessible control. |
| `no-visible-fields` | The plugin declared settings but had no visible fields. |
| `needs-source` | The editor requires additional shared modules from the verified archive. |
| `error` | The check failed or no control survived an error. |
| `none` | The module offered no settings to inspect. |
| `-` | Evaluation failed before the check could run. |

The [drag handler](../native/plugins/compat/panel_drag.inc) dispatches the browser drag events to plugin-owned nodes. Drop requires an accepting target. Data stays in the worker and is limited to 16 text formats of up to 8,192 UTF-16 code units each. There is no operating-system file transfer. Escape and capture loss cancel the gesture. The TextReplace test checks both cancellation and a successful drop, reopens the saved rules and passes local text through the plugin’s own handlers.

The shared parser supports inline code and [timestamp styles](https://docs.discord.com/developers/reference#timestamp-styles). An unsupported mention or invalid date remains literal. Absolute labels use [Windows ICU](https://learn.microsoft.com/en-us/windows/win32/intl/international-components-for-unicode--icu-) and do not schedule updates. Relative labels share a timer until the last one unmounts. This parser covers a subset of Discord formatting inside plugin surfaces.

### Shared runtime and settings

Imports with `@betterphoenix-host 1` contain the compiled module graph and local resources. The worker loads the current embedded host on activation. Unknown host versions fail before startup. The importer also validates the combined script before saving. The [runtime loader](../native/plugins/compat/vencord_runtime.hpp) recognizes the previous development host by its exact byte length and SHA-256, substituting the current host in memory. Other legacy bundles retain their own runtime.

The [settings API](../native/plugins/compat/vencord/api-Settings.js) reads Vencord [option definitions](https://github.com/Vendicated/Vencord/blob/main/src/utils/types.ts) and implements part of the [settings contract](https://github.com/Vendicated/Vencord/blob/main/src/api/Settings.ts). The original plugin supplies defaults, checks, change handlers and React components. The desktop manager requests visible options from the worker and sends one key and input value back. A response follows validation and a storage flush. No settings polling runs while the page is idle.

- The manager supports switches, single-line strings, numbers, decimal integers including BigInt, and selects. It also provides numeric input for sliders with bounds and marker validation.
- Assignments, deletions and in-place edits of nested plain objects and arrays in `settings.store` persist for declared and private settings. Use JSON-compatible values. A change notifies subscribers to the owning setting and calls its `onChange` with the updated value. A single `push` or `splice` saves the final array once. Direct `settings.plain` edits are saved on the next store change or `SettingsStore.markAsChanged()`. A dotted key refreshes for any edit under its top-level setting. The plugin can migrate old keys and names only inside its own import.
- Requests and replies must each fit in 65,535 UTF-8 bytes. A timeout or invalid reply reports an unconfirmed change. Reopen settings to check the stored value.
- The desktop test imports an unrelated plugin that declares its own validation, visibility, defaults and React subscription. The original player tests also exercise its previous-track behavior and managed hover stylesheet. The plugin supplies the settings, hover rules, timing and callbacks. The shared renderer interpolates the CSS values.

#### Original controls in Phoenix

In v0.1.17, [Settings → Open in Phoenix](LOCAL_PLUGINS.md#vencord-settings-in-phoenix) asks the running worker to open a native dialog. The [importer](../scripts/vencord-tools/compiler.js) includes Vencord’s option component registry, Switch and associated styles in a separate module graph when the repository supplies them. Modules are evaluated on first use. The [loader](../scripts/vencord-tools/load.js) reuses modules already owned by the plugin. A worker that only uses the manager fields never mounts a dialog.

For older source imports and standalone folders, the manager offers to load the controls from its [verified copy of Vencord](LOCAL_PLUGINS.md#browse-vencord). If required, it downloads the pinned archive on that click. The [worker](../native/plugins/compat/source_import.hpp) checks the cached archive independently before compiling the editor modules in memory. The installed plugin is never recompiled or edited by this path.

If a lazily loaded Discord component is unavailable inside a settings section, its place displays a short message. Other controls keep their original callbacks. The same error outside settings still interrupts rendering. A missing account connection leaves the plugin inactive. A partial editor stays marked `partial` even if every visible button works.

The [dialog](../native/plugins/compat/vencord/plugin-settings.jsx) supports original settings information, custom component sections, switches, selects, strings, multiline text, numeric fields, BigInt and marker sliders. Components receive the active plugin’s settings and callbacks. The original editor handles validation. Hiding, disabling or detaching a control prevents a stale edit from changing its value. Shared native drawing handles common row-major CSS grids, mixed inline text, switch indicators and nested dialogs. CSS coverage and font metrics remain partial.

The Windows checks drive the complete SpotifyControls, ReplaceGoogleSearch, FixSpotifyEmbeds, TextReplace and CustomCommands packages. Some tests supply local menu, draft or command handlers. Only the [live checks](IMPLEMENTATION_STATUS.md#original-vencord-settings) establish what works in the Phoenix window.

The [mount adapter](../native/plugins/compat/vencord/mount.js) recognizes two types of component declarations. It reads the method name and prop from an account wrapper found by its localization key. For a child appended to `RTCConnectionMenu`, it maps the declared prop names to ordinary paths under `this.props`. It passes the resulting props to the original React component. Computed expressions, duplicate keys, prototype paths and calls are rejected. No replacement text is evaluated. The [tests](../native/plugins/compat/voice_status_tests.hpp) use unrelated method and prop names in addition to unchanged plugins.

BetterDiscord’s [link module](../native/plugins/compat/vencord/status-surfaces.jsx) exposes a local React link and the connection status roles to `BdApi.Webpack`. A patch on the link’s render method can append a node. Removing the final patch retires that mount. Replacing the patch within the same settings callback creates a new subscription. A component that fails during connection gets another attempt on a new mount or connection.

Both APIs share a [voice surface](../native/plugins/compat/vencord/native-surfaces.js). A visible, enabled leave button in a verified account group provides a presence signal. The worker assigns a temporary local channel ID for that observed connection. `SelectedChannelStore.getVoiceChannelId()` returns it or `null`. `VoiceStateStore.getVoiceStateForChannel(id)` returns the matching local state. The signal carries no real guild, channel, member or account IDs, call history or audio. A continuous leave button cannot identify a channel switch. [Setup and detection limits](LOCAL_PLUGINS.md#show-call-duration)

Phoenix draws its own account and voice controls. BetterPhoenix [stacks its own panels](#placement-in-phoenix) against that group, with the status rows closest to the group. It cannot resize the native sidebar or execute arbitrary Webpack patches.

### Shared appearance and controls

The [native worker](../native/plugins/panel_appearance.hpp) receives the selected CSS mode, eight display colors, per-slot overrides and the selected linear gradient. It never needs the original image path. The [shared store](../native/plugins/compat/stores.inc) exposes the same `ThemeStore` to `BdApi.Webpack.getStore("ThemeStore")` and Vencord’s `@webpack/common`. A change updates the palette and background before it calls listeners. `window.matchMedia("(prefers-color-scheme: dark)")` treats Darker and Midnight as dark. `ClientThemesBackgroundStore.getLinearGradient()` returns the local gradient or `null`. The host supplies no account gradient preset or subscription state.

[Palette aliases](../native/css_palette.hpp) supply defaults for the plugin document. Plugin declarations, imported themes and Quick CSS still participate in the cascade. The [pixel check](../native/plugins/compat/bd_package_tests.cpp) changes a native slot, reads a translucent pixel, applies a plugin override, resets and confirms the original color returns.

A personal color in [Appearance](GETTING_STARTED.md#change-a-theme-color) sets the corresponding variables on the plugin document root, including their [aliases](#theme-variable-names). A component can still declare a variable on a descendant. The [native pixel check](../native/plugins/compat/bd_package_tests.cpp) verifies both cases and a live reset. The [panel test](../tests/panel-motion.test.mjs) verifies that changing or removing a choice updates the next paint even when the base palette is unchanged.

- The shared `ColorPicker` displays the plugin’s own suggestions, accepts hex and RGB edits and passes a numeric RGB value to `onChange` after confirmation. The system eyedropper is unavailable.
- `SearchableSelect` searches labels and primitive values and limits the visible page. An isolated 180-item test uses keyboard paging, text input and a numeric selection. The original VcNarrator component selects a local voice.
- The [speech queue](../native/plugins/compat/speech.inc) uses [Windows speech synthesis](https://learn.microsoft.com/en-us/uwp/api/windows.media.speechsynthesis.speechsynthesizer.allvoices). Enumeration and playback are lazy. Each worker owns up to 16 queued utterances, each limited to 4,096 UTF-16 units. Windows receives plain text. The [native backend](../native/plugins/compat/speech_win32.hpp) clamps rate to 0.5–6, pitch to 0–2 and volume to 0–1. It handles pause, resume, cancellation and completion. Only enabled plugins may produce audible output. The native check synthesizes muted audio when an installed voice is available. The dropdown and stream tests do not verify live voice state, sample buttons that depend on the current user or audible playback.

To check an hour of settings use, follow [Verify the repository ZIP](#verify-the-repository-zip) and add `--soak-runtime` to the portable check. One test process starts and stops 100 fresh JavaScript runtimes. Each opens the original SpotifyControls settings dialog on an offscreen test window. The test hides and restores the window and checks that no frames were produced while it was hidden. It reports runtime startup, panel preparation and resources left after cleanup. See [the measurement procedure](PERFORMANCE.md#plugin-lifecycles) for the separate process test.

### Managed plugin styles

Versions 0.1.8 and later keep each `.css?managed` import separate by its module path. A plugin can enable, disable, toggle or query a stylesheet through [@api/Styles](../native/plugins/compat/vencord/api-Styles.js). Class substitutions can update immediately or wait for an explicit compilation. The worker also supports [dynamic style tags and class names](../native/plugins/compat/vencord/utils-css.js). Stopping the worker removes its styles.

The [package test](../native/plugins/compat/bd_package_tests.cpp) toggles two identical files independently. The [original SpotifyControls test](../native/plugins/compat/spotify_js_live_tests.cpp) switches its own hover setting and checks panel size and pixels. These styles apply within a plugin’s own native panel. Selectors targeting Discord’s web document still need corresponding native surfaces.

### Colors from enabled plugins

The original [ClientTheme](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/clientTheme) reads a host stylesheet and calculates a light and dark color ramp. The plugin owns its picker, math and generated CSS. The worker exposes one local `link[rel="stylesheet"]` at `betterphoenix:styles/tokens.css`. Fetching it returns a fixed [token sheet](../native/css_neutral.hpp) containing no private theme or account data. No browser or network access is involved.

The desktop compiler recognizes these numbered `--neutral-N` colors and `--neutral-N-hsl` channels. A semantic variable such as `--background-base-lower` takes priority over its raw neutral token. The mapping uses numeric roles from the [public Discord stylesheet](https://discord.com/assets/952007.c35e970d024cff5f.css), SHA-256 `c4393f9c5ccc546ca127ee885a022bf634986ded4b3da6c7f8dce4e9e51bf652`. This is a small selection of host colors. The sheet omits layout, resources and the rest of the color scale.

| Mode | Server rail | Sidebar | Chat | Cards | Text | Muted |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Dark | 73 | 69 | 66 | 64 | 4 | 23 |
| Light | 4 | 2 | 2 | 1 | 72 | 41 |
| Darker | 92 | 86 | 82 | 79 | 5 | 29 |
| Midnight | 100 | 100 | 100 | 96 | 12 | 35 |

The [worker](../native/plugins/worker.hpp) collects changes to enabled inline styles from the plugin’s private document. The [palette compiler](../native/desktop/plugin_palette.hpp) accepts explicit, opaque global color variables in supported root rules. This includes BetterDiscord `BdApi.DOM.addStyle` and Vencord managed styles. The worker limits combined style text to 64 KiB. Missing, invalid or oversized input can withdraw a color. Plugin selectors, URLs, account details, wallpaper files and arbitrary style text never travel through the [palette message](../native/plugins/style_palette.hpp).

Workers contribute colors only while enabled. The manager merges them in plugin ID order, with later IDs winning ties. Personal colors, Quick CSS and enabled theme layers take precedence. The manager shares the result through [properties on its own workspace window](../native/live_palette.hpp). The [renderer](../vendor/phoenix-themes/src/theme_palette.hpp) reads these on its existing theme check. It preserves surface alpha, framing and the loaded wallpaper. Disabling a plugin reveals the next color underneath it. Closing the manager withdraws every temporary plugin color.

The manager can preview a different color mode while the renderer keeps the last saved mode and overrides. When a plugin updates its colors, the worker wakes the manager. The manager signals the renderer through a workspace-specific Windows event. No extra thread or file write is needed to carry a color change. The regular status and theme checks cover missed signals and older builds.

This feature handles occasional palette edits. It cannot animate the entire Discord window or expose arbitrary client elements to CSS.

### Plugin logging

The Windows [log viewer](LOCAL_PLUGINS.md#view-a-plugin-log) reads the selected worker's current messages. Each worker keeps up to 256 recent entries and 60 KiB of UTF-8 text including line endings. An entry has a 4 KiB limit including the severity prefix. Older entries expire first. Refresh requests a snapshot through the existing settings channel. There is no continuous log stream or automatic file export.

Each worker can record 512 regular messages, 32 warnings and 32 errors per second. Console calls and both plugin APIs share these limits. The first excess entry in each group leaves a notice. Further calls in that group skip string conversion until the next interval. A flood of debug messages leaves room for errors. The [worker tests](../native/plugins/compat/bd_log_tests.hpp) check separate workers, exact recovery at one second and the conversion count during a burst.

- [Vencord Logger](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/utils/Logger.ts) is available through the named `Logger` import from `@utils/Logger`. The [adapter](../native/plugins/compat/vencord/utils-Logger.js) supports `log`, `debug`, `info`, `warn`, `error`, `makeTitle` and `errorCustomFmt`.
- [BetterDiscord Logger](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/api/logger.ts) supports the same five levels and `stacktrace`. Pass a plugin name first on `BdApi.Logger`, or use the logger from `new BdApi(name)` and omit that argument.
- The native viewer uses plain text. Browser CSS, interactive object inspection and collapsible console groups are unavailable. Objects use JavaScript string conversion. The worker flattens embedded line breaks and preserves complete UTF-8 characters at the cutoff.

The [repository ZIP check](#verify-the-repository-zip) imports the complete [TextReplace plugin](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/textReplace). The native test enters a rule in its own form, checks the preview, reloads the plugin and uses the original message event API with local drafts. It checks multiline text, conditional matches, the exempt channel and invalid patterns in the log. No messages are sent. A live Phoenix composer connection remains unavailable.

### Chat buttons and message events

Versions 0.1.7 and later load the repository’s own `@api/ChatButtons`, its stylesheet and `@api/MessageEvents` when requested. The [composer adapter](../native/plugins/compat/vencord/composer.js) connects the exported button registry and listeners to the worker’s native React renderer. Each plugin gets its own registrations and cleanup. The shared SVG renderer handles inherited fill variables, centered numeric scale and local black-and-white path masks, including simple stroke cutouts.

**Live Phoenix message composition remains unavailable.** The [local draft provider](../native/plugins/compat/vencord/local-draft.jsx) gives a compatible worker a private text field when there is no live composer. It registers a local action alongside commands. It never guesses a recipient, message, send event or chat field. The original plugin supplies its controls, rules and callbacks. See the [draft walkthrough](LOCAL_PLUGINS.md#use-a-local-draft).

A worker that registers only the host’s draft action shows **Open draft** directly. A mixed list retains the command picker. The worker checks the current registration again when clicked. A regular plugin command named `draft` cannot trigger that route.

The [selection adapter](../native/plugins/compat/vencord/selection-context.js) recognizes individual user, server, channel, role, emoji and image references. A local menu needs an independent callback and a matching argument. A named profile link can supply a username. IDs alone carry no name, permissions or account information. A menu can register even when the supplied fields are insufficient for an action. [Examples and limits](LOCAL_PLUGINS.md#open-a-menu-for-a-mention-or-link) cover this distinction.

The local `DraftStore` reads text from the open editor for its current channel and message type. Updates notify subscribers. Closing clears the field and retires the channel identity. The [original PreviewMessage button](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/previewMessage) uses its upstream ChatButtons component and `sendBotMessage` for text replies. The separate [Unindent test](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/unindent) exercises declared before-send and before-edit callbacks. When a plugin also needs unavailable display patches, the draft explains that limitation. No test submits an edit or a message to Discord.

The [native test](../native/plugins/compat/composer_tests.hpp) uses the original SilentMessageToggle installed from the pinned ZIP. A disposable composer supplies local drafts. The test checks SVG pixels, pointer and keyboard input, multiline text, automatic reset on the following submission, an existing prefix, a disabled composer, teardown and a fresh worker. A worker without either a command window or a composer still reports the missing provider. The portable manager test covers the separate local action. Neither test establishes visual parity with Discord’s real chat bar or sends a message.

### Local date and time controls

An original plugin can use a date, time or local date and time input in a dialog. Click the field or focus it and press Enter. Windows handles the edit. Enter applies a change, Tab moves on and Escape discards the edit. A required field needs a value. Dates and times use numeric components, with years from 1601 to 9999 and precision up to whole seconds. The adapter checks the field's range and step before dispatching input and change events.

The [Windows test](../native/plugins/compat/date_input_tests.hpp) imports the original [SendTimestamps](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/sendTimestamps) plugin. It opens its toolbar icon, cancels once, chooses February 29, 2028 at 17:36 and selects the long format. The plugin builds the markup and inserts it into a disposable local draft. The shared insertion API requires a connected editor. It has no send fallback.

![Original timestamp picker with nine format choices in the native test window](images/timestamp-picker.png)

The live chat bar still needs a Phoenix composer connection. The test uses its own draft and never sends a message. The screenshot was captured in a local Windows session. Relative times and localized dates vary.

### Relative time in plugin panels

The shared parser formats relative labels such as `<t:1800000000:R>` in supported native plugin panels. An enabled plugin can read the current rounding function through `moment.relativeTimeRounding()` from `@webpack/common` or find the same export with `BdApi.Webpack.getByKeys("relativeTimeRounding")`. A worker can set `Math.round`, `Math.floor`, `Math.ceil` or `Math.trunc`. An unsupported callback returns `false`. Only a built-in operation crosses process boundaries. The rest of the Moment API is unavailable.

Relative labels share one timer per worker. The timer is rescheduled at the next label or unit change and removed when the last label unmounts. Changes update visible labels without reopening a dialog. Absolute dates, fixed times and a pending draft retain their values.

The original DontRoundMyTimestamps start and stop callbacks control a [SendTimestamps picker test](../native/plugins/compat/date_input_tests.hpp) using an isolated composer. At 7 hours and 36 minutes the label changes from 8 hours to 7 hours, then returns to 8. The test uses a fixed clock and local draft. Phoenix's own message timestamps and live composer remain outside this integration.

### Reviewed field selections

A [foreground shortcut](LOCAL_PLUGINS.md#review-selected-text) can open an installed plugin’s local draft with selected text. It requires a saved grant for that file and action. The [reader](../native/desktop/selected_text.hpp) uses [GetSelection](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationclient/nf-uiautomationclient-iuiautomationtextpattern-getselection) and a [bounded range](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationclient/nf-uiautomationclient-iuiautomationtextrange-gettext) on a separate thread. It checks process, foreground window, ancestry, control type, password state and focus. A changed range, timeout, empty or excessive selection cannot open a draft.

The [native review](../native/desktop/selection_review.hpp) names the installed file and checks that the entire preview loaded. After approval, the [manager](../native/desktop/selection_window.inc) verifies the file digest, worker instance and command revision again. Only the resulting text crosses the local command channel. The plugin gets no Windows automation object. A partial or multiline selection is local only. With the entire contents of one writable, single-line field selected, the worker also receives a one-use request number. A changed result can be offered through **Review edit**. The manager presents a second confirmation, checks that the same worker, file, field and selection are still active, then enters plain text into the verified Phoenix window. The request expires after three minutes. It provides no message history, global typing events or send action.

### Text selection and editor components

In a BetterPhoenix dialog, `document.getSelection()`, `window.getSelection()` and `getSelection()` return the same live, read-only selection for the worker’s active text field. Read `toString()`, `isCollapsed`, `rangeCount`, `type`, the start and end nodes and their UTF-16 offsets. An active input or textarea supports `select()`, `setSelectionRange()`, `selectionStart`, `selectionEnd` and `selectionDirection`. The [field adapter](../native/plugins/compat/field_selection.inc) converts [HTML text ranges](https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#textFieldSelection) to [Windows edit selections](https://learn.microsoft.com/en-us/windows/win32/controls/em-setsel). It reads back the applied range and preserves backward programmatic selections. Windows line endings count as one newline. Changes emit `selectionchange` on the document and a nonempty selection also reaches the element’s `select` listener or React `onSelect`. Finishing or cancelling the edit clears the selection.

The [editor adapter](../native/plugins/compat/vencord/editor-insertion.js) recognizes a component call with two named arguments bound to captures of `editorRef` and `textValue`. It forwards the provider’s values to the original exported method. Other captures, executable replacements and ambiguous declarations remain unsupported. This interface neither executes the patch text nor hides Discord upsells.

The [composer connection](../native/plugins/compat/vencord/composer.js) supplies an empty extension container, channel identity, editor reference, focus state, character limit and text. An adapter can explicitly attach its **own** field for draft previews. Cancelling restores the previous value. The normal field change callback runs only on commit. The selection API cannot read another plugin’s inputs, Phoenix messages, the clipboard or arbitrary Windows controls. Detached fields, inactive inputs and document-wide text ranges remain outside this interface.

The [original CharacterCounter test](../native/plugins/compat/composer_tests.hpp) compiles the entry from the verified Vencord archive. In a disposable Windows dialog it checks multiline typing, selection, Escape, Tab, an updated limit, the rendered right and bottom insets, missing-provider behavior, unmounting and stale callbacks. This is an isolated editor test. The native Phoenix chat composer has no verified connection yet.

### Custom settings pages

When an enabled plugin adds an entry to the original Settings module’s `customEntries`, the [page reader](../native/plugins/compat/vencord/settings-pages.js) validates the key, title and component before mounting it. The worker rereads the list when settings are requested. A page-only plugin opens directly from **Plugins → Settings**. Other plugins can show editable rows first. Opening settings never runs a second copy of the plugin.

The [application clock](../native/plugins/compat/application_start.hpp) captures eight manager events once. It uses a wall-clock origin and monotonic elapsed time. A completed snapshot travels with the settings request. There is no frame timer, polling loop or Discord startup trace. The [JavaScript API](../native/plugins/compat/vencord/application-timing.js) makes the measurements available to the original component. An incomplete trace stays unavailable.

The archive test includes the original StartupTimings page with known event intervals. To exercise real manager startup and reopen the page on a visible Phoenix window, add both `--vencord-zip <path>` and `--live-plugins` to the portable check. [What was verified](IMPLEMENTATION_STATUS.md#custom-settings-pages).

### Plugin databases

Versions 0.1.7 and later expose a small [IndexedDB implementation](../native/plugins/compat/indexeddb.inc) in each QuickJS worker. Vencord ZIP imports follow `@api/DataStore` into the repository’s own `src/api/DataStore/index.ts`. This module needs the repository ZIP. BetterDiscord scripts can use `window.indexedDB` directly. Each plugin has its own database namespace in its existing SQLite-backed settings, separate from `localStorage` and `BdApi.Data`.

The supported path is version 1, explicit string or finite number keys and a single object store per transaction. It includes `get`, `put`, `delete`, `clear` and unfiltered `count`, `getAllKeys` and `getAll`. A write transaction serializes the whole database once. The structured index is limited to 64 KiB per database. From v0.1.30, File and Blob contents use additional 64 KiB records. The index and all encoded records count toward the 1 MiB plugin budget. They commit together, so a failed write leaves the previous database intact. Values also support plain data, arrays, dates, big integers, maps and sets. Cycles, raw binary buffers, indexes, cursors and schema migrations are unsupported. Loading a storage dependency does not provide channel, navigation or message APIs.

### Notices

Versions 0.1.7 and later support [BetterDiscord notices](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/ui/notices.ts) through both `BdApi.UI.showNotice` and `new BdApi(name).UI.showNotice`. Pass text and optional `type`, `buttons`, `timeout` and `onClose`. A button receives a close function. The returned close function accepts `true` for immediate removal. A zero timeout leaves the notice open.

Import from the complete Vencord ZIP to use its [original notice module](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/api/Notices.tsx). The original module manages the queue and dismissal. The plugin supplies the message and actions. The worker supplies `crypto.randomUUID()`, a local Flux dispatcher and React components for the native panel. The native module lookup resolves complete named interfaces from the component registry. Arbitrary minified Discord modules are unavailable.

A standalone notice appears 36 pixels below the top of the Phoenix client, up to 2,048 pixels wide. Notices share a worker's panel if it already has other controls. Each worker can display up to 16 rows. Standalone notices from separate workers stack downward and reclaim space on dismissal. Explicitly positioned content may overlap them. Long labels can be clipped. The overlay cannot move the underlying chat.

The [integration check](../native/plugins/compat/notice_tests.hpp) imports the unchanged CustomIdle source into a disposable test plugin and calls its return handler twice. The original handler queues one notice. Clicking **Exit idle** sends one worker-local event. Discord account status stays untouched. CustomIdle still needs an idle patch to run normally. WebRichPresence (arRPC) also compiles, but its connection is unavailable.

### Plugin dialogs

Version 0.1.13 adds one native dialog stack per plugin worker. The plugin supplies the React content, button labels and callbacks. The host measures the visible area, renders the top dialog and dims only the selected client. No browser or WebView is involved.

| API | Verified behavior |
| --- | --- |
| [BetterDiscord](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/ui/modals.ts) `BdApi.UI.alert` and `BdApi.UI.showConfirmationModal` | Strings, arrays, React elements, custom button text, danger styling, optional cancel, named keys and close callbacks. Static, bound and legacy entry points share the same implementation. |
| Vencord `@webpack/common` | `openModal`, `openModalLazy`, `closeModal`, `closeAllModals` and `Modal` with a title, subtitle, content and action buttons. The plugin decides when an action closes the dialog. |
| Original [`@utils/modal`](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/utils/modal.tsx) | `ModalAPI` and the legacy root, header, content, footer and close button. The portable check exercises duplicate keys, close requests, lazy loading and cancellation during shutdown. |

Use **Tab** or **Shift+Tab** to move between controls, **Enter** or **Space** to activate one and **Escape** to request dismissal. Click the dimmed area to dismiss. Long dialogs support the wheel and **Page Up** or **Page Down**. A covered React tree keeps its state and regains keyboard focus when revealed. The stack is limited to eight dialogs per worker. Stopping the plugin clears its dialogs without confirming or cancelling on the user's behalf.

#### Example from the original ViewRaw plugin

The [portable test](../native/plugins/compat/modal_tests.hpp) compares the installed code against a fresh import from the pinned Vencord ZIP. It gives the original message button a synthetic object and invokes its click handler. The plugin supplies both headings, the formatted JSON, the action labels and the text sent to an in-memory clipboard. Shared component styles come from Vencord's original text and margin generators.

![ViewRaw rendering a synthetic message and its JSON with two copy buttons in the native test window](../assets/screenshots/viewraw-dialog.png)

The example uses a local menu provider. **ViewRaw still needs a live Discord message menu.** No real messages or system clipboard contents were read. Code blocks display plain text. Syntax highlighting, media dialogs, arbitrary Markdown, text input and full visual parity remain unverified. The separate live check uses an independent BetterDiscord package to open and confirm a dialog on Phoenix.

### Installed themes and plugin changes

Version 0.1.14 adds the [theme and plugin switch APIs](LOCAL_PLUGINS.md#switch-themes-and-plugins-with-a-shortcut) to both `BdApi` and `new BdApi(name)`. The [BetterDiscord API](https://docs.betterdiscord.app/api/addonapi) is the reference. Each worker gets immutable metadata for the active profile. Theme names and filenames match exactly. The first matching entry wins. An absent entry returns `undefined` from `get` and `false` from `isEnabled`. The manager keeps the stylesheet, absolute paths, cached resources and download decisions private.

`Themes.enable`, `disable` and `toggle` update the worker’s view immediately. The manager combines requests against the current library order. It ignores stale revisions, validates size limits, applies the preview, then reports the accepted state to all workers. A clean profile saves automatically. Unsaved edits stay in preview. A plugin cannot add, remove, reorder or download themes through this API. Theme reload and settings methods remain unavailable.

`Plugins.enable`, `disable`, `toggle` and `reload` submit a request. Each worker can queue eight distinct targets. Requests for the same target merge. The [native manager](../native/desktop/main.cpp) displays **Review request** on the requesting plugin’s row. The user can decline or approve the named operation and dependencies. A successful submission does not guarantee approval. `isEnabled` follows the actual switch. Removed entries, changed catalogs and conflicting state invalidate pending requests. No cross-worker plugin objects are shared.

The [worker tests](../native/plugins/compat/bd_theme_tests.hpp) cover aliases, missing entries, stale requests, cancellations and switch composition. The [live desktop test](../native/desktop/ui_tests.cpp) exercises the unmodified plugin’s theme and plugin shortcuts against a disposable profile.

### BetterDiscord settings

Version 0.1.13 recognizes `getSettingsPanel()` on an enabled BetterDiscord single-file plugin. **Settings** invokes the original instance, once per opening. Reopening an active panel leaves its current React state intact. The [native settings tests](../native/plugins/compat/bd_settings_tests.hpp) exercise a frozen export with private fields and a panel that returns an existing DOM element. A missing client or unsupported return value produces a message. [Try the unmodified upstream demo](LOCAL_PLUGINS.md#betterdiscord-settings-in-phoenix).

| Contract | Current coverage |
| --- | --- |
| [`BdApi.UI.buildSettingsPanel` and `buildSettingItem`](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/api/ui.ts) | React elements, switch dependencies, drawer callbacks, hidden and disabled items. The item callback runs before the panel callback with the original value. The panel receives the category ID or `null`, setting ID and value. Object-valued options preserve identity. |
| [`BdApi.Components`](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/api/components.ts) | `SettingItem`, `SettingGroup`, `SwitchInput`, `Checkbox`, `SliderInput`, `TextInput`, `SearchInput`, `NumberInput`, `DropdownInput`, `RadioInput`, `KeybindInput`, `ColorInput` and basic `Button`, `Text`, `Flex` and `ErrorBoundary` components. Standalone inputs distinguish controlled values from defaults. |
| `BdApi.UI.showChangelogModal` | Title, version, blurb, sections, list items, React content and dismissal. Video and remote media are outside this path. |
| Native input | Text and numbers commit on confirmation or when moving to another control. Edits are single-line and limited to 4,096 UTF-16 units. The shortcut editor accepts one Windows shortcut with a main key and modifiers. Color editing accepts hex and RGB. BetterDiscord path settings return selected paths, up to 32 files and 32,768 characters in total. The file chooser runs separately from the plugin event loop. |

The [settings renderer](../native/plugins/compat/vencord/bd-settings.jsx) shares the normal React host and dialog stack. Only an activated field needs a Windows edit control. The BetterDiscord path picker returns only locations. [File inputs](#local-files-and-code-previews) use a separate consent dialog for contents. Disabled descendants do not accept pointer or keyboard input. The native accessibility provider exposes the switch state and the open or closed state of a drawer. The renderer limits opacity blending to the visible part of each group. That keeps long scrolled panels within the existing 16 MiB copy budget.

Version 0.1.14 also supports a [bounded HTML form reader](../native/plugins/compat/vencord/bd-html.js). Form elements become nodes in the private plugin document. Native controls support text, numbers, checkboxes, hotkeys, hidden values, buttons and ranges. Embedded styles use the same CSS subset as other plugin panels. Literal `onclick`, `onkeydown`, `oninput` and `onchange` handlers must come from the loaded plugin source. Dynamic handlers, scripts, remote resources and unsupported elements are rejected. The parser limits forms to 256 Ki UTF-16 code units, 4,096 parsing steps and 32 levels including the root. Rendering retains the existing panel limits.

The Windows controls differ in appearance and editing behavior from the browser controls. Per-keystroke text callbacks, every component prop, table editors, browser File objects and general browser markup are unsupported. A plugin also needs the live Discord APIs it calls outside its settings panel.

### Toast messages

Versions 0.1.8 and later show transient messages over the selected Phoenix window when plugin windows are enabled. Each worker has independent top and bottom stacks. The messages ignore pointer input and leave the existing interactive panel and keyboard focus alone.

Starting with v0.1.27, a connected renderer draws both toast stacks above its plugin panels. The same native menu cutouts apply to the shared pixels and the [fallback window](../native/plugins/compat/toast_layer.hpp). Moving the client reuses the existing bitmap. If the renderer disconnects, the worker can show that bitmap in its passive window until the connection returns. These changes cover transient toasts. Interactive in-app notifications use a separate API.

- [BetterDiscord's toast API](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/stores/toasts.ts) accepts `BdApi.UI.showToast(text, options)` and the bound equivalent. The host reads `type`, `icon` and `timeout`. The default duration is three seconds. There is no global BetterDiscord notification preference, so `forceShow` has no additional effect.
- Vencord plugins can import [`showToast` from `@webpack/common`](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/packages/discord-types/src/toasts.d.ts). The adapter accepts `text`, `variant`, `position`, `duration`, `icon` and `iconColor`. Custom icon components use the native React renderer.
- Quick CSS can target `#bd-toasts`, `.bd-toast` and type selectors such as `.bd-toast.toast-success`. The worker keeps up to five messages per edge and limits each message to 512 UTF-8 bytes and one minute. The [native layout](../native/plugins/compat/account_stack.hpp) places the first visible stack 40 pixels from the chosen edge when space permits. Independent workers share that edge with a 10 pixel gap. Older stacks keep their place when the client gets smaller. A stack that cannot fit stays hidden while its timeout runs and can reappear if space returns. The [Windows test](../native/plugins/compat/toast_tests.hpp) checks both edges, cached movement, height changes and cleanup. Native symbols and fonts can differ from Discord's. Entry and exit animations are not implemented.

The [portable component check](../scripts/lib/vencord-component-probe.mjs) invokes the original [ViewRaw](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/viewRaw/index.tsx) right-click callback on an empty local message. It checks the plugin's own warning, positioning, styling and cleanup. The [raw-data dialog](#example-from-the-original-viewraw-plugin) runs on a synthetic message. The real message popover is still unavailable.

### In-app notifications

In v0.1.8 and later, import the complete Vencord repository ZIP so the compiler can follow `@api/Notifications` into the [original queue and component](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/api/Notifications). The component owns its timer, hover behavior and dismissal. The worker supplies `createRoot`, `WindowStore.isFocused()`, `document.hasFocus()` and per-plugin notification preferences. The original log writes to the plugin's private database. No browser or Windows desktop notification service is used.

The [portable test](../scripts/lib/vencord-component-probe.mjs) invokes [RelationshipNotifier's original helper](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/relationshipNotifier/utils.ts) with local text. It checks the title and body pixels, progress bar, click callback, second queued item, position change, close button and log exclusion. BetterSessions and RelationshipNotifier now compile. Live relationship and session events, the log viewer, remote images and exact visual parity remain unverified.

A single positioned panel can follow the client's edges using CSS viewport units and `min()`. Other visible roots in the same worker can prevent this positioning. Right and bottom offsets use the final rounded surface size. Explicitly positioned windows from separate workers can overlap. Native wrapping handles auto-height labels with a declared line height, with a limit of 12 lines. Long content can still be clipped.

### BetterDiscord rendering

Accessing `BdApi.React` or `BdApi.ReactDOM` starts the [shared renderer](../native/plugins/compat/vencord/betterdiscord.js) in that plugin's worker. The [native test](../native/plugins/compat/bd_package_tests.cpp) mounts a counter, sends a Windows click and checks the new state, CSS pixels, portal, rerender and effect cleanup. It also checks that stopping the plugin releases forgotten roots and styles. This is a test component. Third-party React plugins still need individual checks.

The [plugin tree](../native/plugins/compat/addon_dom.inc) supports basic elements, class lists, simple tag, ID and class queries, child moves and scoped styles. It contains only the plugin's nodes. `Webpack.getModule` and `getByKeys` can resolve the [Flux dispatcher](LOCAL_PLUGINS.md#plugin-events), React and ReactDOM. Looking up the dispatcher by its keys alone does not load the BetterDiscord React renderer. Discord's private modules and document are unavailable.

### BetterDiscord React utilities

The static and plugin-bound [ReactUtils](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/api/reactutils.ts) operate on committed React trees inside the current worker. `rootInstance`, `getInternalInstance` and `getOwnerInstance` follow the current render, including portals. Plain DOM nodes and unmounted components have no internal instance. The worker has no React tree for native Phoenix controls or another plugin’s document.

[Tests](../native/plugins/compat/bd_react_tests.hpp) cover element wrapping, type resolution, hook overrides, node patch cleanup and targeted re-renders. A counter changes before patching. Refreshing the patched component preserves that value and leaves an unrelated sibling alone. [React error handlers](https://react.dev/reference/react-dom/client/createRoot) record recovered failures so a working sibling stays interactive and a partial editor is visible in the report. Plugins that depend on Discord’s own React or Webpack internals still require a native provider.

Older compiled packages can contain the first BetterPhoenix renderer. That renderer writes an empty text value when updating a parent with React-managed children. The DOM bridge preserves those children and still clears scalar values. The current host identifies its own renderer and uses ordinary DOM replacement for text. Both [the bundled player and a fresh source import](../native/plugins/compat/spotify_js_live_tests.cpp) must retain the timeline, native hit targets and accessible bounds across updates.

### Reactive hooks

The [shared hooks](../native/plugins/compat/vencord/hooks.js) support the [BetterDiscord Hooks interface](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/api/hooks.ts). Call them inside a component rendered by the plugin.

| Call | Behavior |
| --- | --- |
| `new BdApi(name).Hooks.useData(key)` or `BdApi.Hooks.useData(name, key)` | Read a JSON value in this worker. A missing or deleted value gives `undefined`. Saving through the bound, static or legacy `BdApi.saveData` method updates the matching subscription. The snapshot compares serialized values. |
| `useStateFromStores(stores, select, dependencies, compare)` | Accept one local store or a list with `addChangeListener` and `removeChangeListener`. The selector runs when a store signals a change. Pass a comparison function or `true` for a shallow comparison. A change of stores retires the old subscriptions. Vencord can import this hook from `@webpack/common`. |
| `useForceUpdate()` | Return a render counter and an update function. |

The [FocusTimer example](../examples/FocusTimer.plugin.js) uses its deadline as the source of truth. The native tests shorten that deadline through the public data API, check expiry and then restart a separate worker with a running timer. The [two plugin fixtures](../tests/fixtures/flux/) check key changes, rejected writes, equality, listener counts and unmount. Data notifications are local to the worker. Other plugins, external edits and Discord internal stores do not deliver changes through these hooks.

### Module discovery

The [worker registry](../native/plugins/compat/webpack.inc) supplies a local event dispatcher and the renderer's React and ReactDOM objects. A BetterDiscord dispatcher lookup can finish before loading React. In a Vencord worker, [the resolver](../native/plugins/compat/vencord/webpack.js) also sees the available Flux, menu, slider, store hook and media adapters. Both APIs in that worker return the same objects. Enabling a second plugin gives it a separate registry.

The importer can load the original lazy utility and shared package enums from the repository. When a public API and its implementation import one another, the loader preserves the registration order. For webpack chunk requests the compiler reads literal matchers from the upstream module using the TypeScript parser. The worker can resolve the signatures of providers it already has. A missing provider returns a failed match. The worker never downloads or executes Discord chunks.

This moved 14 more unedited entries through module evaluation in v0.1.18. For example, AddAttachments now reaches the missing composer connection. That tells us where the failure occurs. It does not add an attachment button.

| Interface | Supported lookups |
| --- | --- |
| [BetterDiscord](https://github.com/BetterDiscord/BetterDiscord/blob/main/src/betterdiscord/api/webpack.ts) | `getModule`, `getModules`, `getByKeys`, `getAllByKeys`, `getByPrototypeKeys`, `getAllByPrototypeKeys`, `getWithKey`, `getBulk`, `getBulkKeyed`, `getByStrings`, `getAllByStrings`, `getBySource`, `getAllBySource`, `getByRegex`, `getAllByRegex` and `waitForModule`. Combine key, prototype, function or display name filters with `combine` and `not`. |
| [Vencord](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/webpack/webpack.ts) | `filters.byProps`, `find`, `findAll`, `findBulk`, `findByProps`, `findLazy`, `findByPropsLazy`, `findByCode`, `findByCodeLazy`, `findComponentByCode`, `findComponentByCodeLazy`, `findComponentLazy`, `findExportedComponentLazy`, `waitFor` and `proxyLazyWebpack`. |

Use `searchExports: true` to search one level of named exports in BetterDiscord. Vencord searches this level by default. Use `topLevelOnly: true` to restrict `find` or `findAll`. Missing single lookups return `undefined` in BetterDiscord or `null` in Vencord. BetterDiscord's `fatal: true` throws on a missing single result. A missing lazy export fails on use. No lookup grants extra permissions.

`Filters.bySource` tests strings and regular expressions against registered implementations such as text actions, typography and spacing. Only the source of a worker implementation can match. The `map` option exposes live aliases for matching exports. Patching a mapped method reaches the original component and unpatching restores it. Discord’s private bundle factories and declarations are unavailable.

The [shared registry](../native/plugins/compat/webpack.inc) searches worker-owned exports. Function filters see only functions already present in this plugin’s local environment. Nested memo and forwardRef wrappers can resolve to a component. A provider can publish or retire its own module. [BetterDiscord waits](https://github.com/BetterDiscord/BetterDiscord/blob/development/src/betterdiscord/api/webpack.ts) use a promise, with an optional AbortSignal. Vencord callbacks run immediately for an existing result or once when a matching provider arrives. There is no polling. A signal and its controller belong to the creating worker.

The manager shows [pending component requests](LOCAL_PLUGINS.md#check-a-plugins-status) for BetterDiscord’s `waitForModule`. The worker publishes only the count. It allows up to 128 outstanding requests per plugin. Resolved, cancelled and failed subscriptions release their slots. Immediate results, synchronous searches, Vencord callbacks and lazy queries do not contribute to this status.

The [Windows formatting adapter](../native/plugins/compat/intl_win32.hpp) loads only when requested. It supports decimal formatting and selected date, time and name formats. When Windows ICU is available, plugins can list time zones, format dates in an explicit zone, use `formatToParts`, select cardinal or ordinal plural forms and display language, script and region names. Checks include a daylight saving transition in New York and Russian plural forms. Currency and the full set of browser locale options remain outside its scope.

Internal Discord stores, Webpack factory source, chunk loading, declaration maps and arbitrary Discord patches remain unsupported. Module identifiers describe local adapters. They do not identify Discord build modules.

### User settings

Version 0.1.11 imports [Vencord’s UserSettings API](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/api/UserSettings.ts) from the repository ZIP. The [worker adapter](../native/plugins/compat/vencord/user-settings.js) exposes the connected provider’s scalar settings through the original API. Its `findModuleId` and `wreq` lookups can only resolve explicitly registered worker modules. React subscribers and the BetterDiscord `UserSettingsProtoStore` share change notifications. Stopping the plugin disconnects the provider.

**Live Phoenix account settings and game events are unavailable.** The manager displays **No Phoenix user settings connection** and leaves the plugin disabled. The [Windows test](../native/plugins/compat/user_settings_tests.hpp) uses local events and values in a disposable worker. The unchanged AutoDNDWhilePlaying plugin chooses the new status, handles repeated events, respects manual changes and invisibility, and restores the previous status even when the window is hidden. The test also changes the plugin’s preferred status and checks cleanup. It never updates a Discord account.

### Server list extensions

**Versions 0.1.10 and later** load [Vencord’s original registry](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/api/ServerList.tsx) from the full repository ZIP. A plugin importing this API uses the registry included in its graph. The [native adapter](../native/plugins/compat/vencord/server-list.js) mounts the registered React components and disposes their roots on disconnect. The plugin retains its own settings, rendering, click actions and registration order.

**Live Phoenix server data is unavailable.** Activation in the desktop app reports **No Phoenix server list connection** and leaves the plugin off. No account data is read and no acknowledgements reach Discord. The [Windows test](../native/plugins/compat/server_list_tests.hpp) supplies local data to the ZIP-installed plugins in a disposable worker. It checks the visible **Above** position, both indicator lines, presence changes, settings, clicks, read-state updates, disconnect, reconnect and cleanup. Placement in the live server rail and the **In** position still need verification.

Within a worker, BetterDiscord’s `BdApi.Webpack.getStore` and Vencord’s imports share the [store registry](../native/plugins/compat/stores.inc). The [snapshot parser](../native/plugins/compat/server_stores.inc) loads on the first local `CONNECTION_OPEN`. It accepts normalized guild, channel, joined-thread, relationship, presence, join-request and read-state collections. Only the fields used by these store methods are retained. Each worker has its own snapshot. Disconnect and logout discard it.

| Store | Available methods |
| --- | --- |
| `GuildStore` | `getGuilds`, `getGuild`, `getGuildCount` |
| `RelationshipStore` | `getFriendIDs`, `isFriend`, `getRelationshipType` |
| `PresenceStore` | `getStatus` |
| `UserGuildJoinRequestStore` | `computeGuildIds` |
| `GuildChannelStore` | `getChannels` for selectable and voice channels |
| `ActiveJoinedThreadsStore` | `getActiveJoinedThreadsForGuild` |
| `ReadStateStore` | `hasUnread`, `lastMessageId` |

### Local commands

The [worker command registry](../native/plugins/compat/commands.inc) is shared by the [Vencord command adapter](../native/plugins/compat/vencord/api-Commands.js) and the bound and global forms of BetterDiscord’s [Commands API](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/api/commands.ts). The [command manager](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/modules/commandmanager.tsx) defines the upstream registration and ownership conventions. Each enabled script has a separate registry. Disabling or reloading retires its commands.

The [Windows picker](../native/desktop/command_window.inc) reads the registered description, option types and fixed choices from the active worker. Subcommands and groups appear as paths. Execution rebuilds the nested option arrays in order and calls the original handler. The worker accepts string, integer, number and boolean values, validates required fields and ranges, and supports promise results. A stale selection must be selected again. Required live objects and dynamic suggestions remain unavailable.

[Run a local command](LOCAL_PLUGINS.md#run-a-plugin-command-locally) to read a text result or open a plugin-owned dialog. The local provider uses a distinct draft ID, supplies no account, guild or real channel, and does not send or intercept Discord messages. Only a user action copies a result. Local results are limited to 8,000 UTF-16 code units. Rich embeds can contribute text fields. Images, files and rendered rich messages are outside this path.

In the [pinned inventory](research/VENCORD_RUNTIME.tsv), CustomCommands, FriendInvites, PetPet and SpotifyShareCommands expose ten command paths in total. The live Windows check creates, runs and deletes a command through the original CustomCommands plugin, including its own template and default option logic. The other three results confirm registration only. [BetterDiscord tests](../native/plugins/compat/command_tests.hpp) cover registration cleanup, duplicate rejection, caller isolation, asynchronous callbacks and invalid input.

### Media store and share commands

The [worker store registry](../native/plugins/compat/stores.inc) implements a read-only subset of [SpotifyStore](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/packages/discord-types/src/stores/SpotifyStore.d.ts). Each worker receives its own instance. It supports `getName()`, `getTrack()`, `addChangeListener(fn)` and `removeChangeListener(fn)`. The store updates before plugin Flux handlers. A timeline tick keeps the current track object. A playback change can notify listeners while retaining that object. Session retirement and worker teardown clear the track.

- BetterDiscord supports `BdApi.Webpack.getStore("SpotifyStore")`, `BdApi.Webpack.Stores.SpotifyStore` and `Filters.byStoreName`. A folder needs media read capability.
- Vencord supports the named `SpotifyStore` import from `@webpack/common`, `findStore`, `findStoreLazy` and `filters.byStoreName`. Importing a used named value or passing the literal store name to these lookups requests media read access. Computed names and indirect lookup aliases can require explicit access in the package.
- A Windows media session can supply track name, artist, album, duration and local artwork. `getTrack()` returns `null` without a track. No Spotify account or socket is exposed. A track without a canonical identifier has a null ID. A title is insufficient to build a share link.

**SpotifyShareCommands remains unavailable in live chat.** The local picker can display the three registered commands. Actual output depends on usable media identifiers and supported data providers. The offline probe checks the upstream handlers with controlled inputs. No Discord message is sent.

After building and packaging on Windows, download the pinned [original index.ts](https://raw.githubusercontent.com/Vendicated/Vencord/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/spotifyShareCommands/index.ts) to your project drive. The source is GPL-3.0-or-later and stays outside the distributed ZIP. Run the following command from the project root, replacing the path with your local file.

```powershell
npm run package:check -- --share-commands ".local/spotifyShareCommands/index.ts"
```

The test verifies SHA-256 `766bdea64f52c87b66e593e66e5670fd5d4d14b9c48d277210c65189d9e1e572` before import. It checks ordinary activation failure, then uses an offline test channel to verify `/track`, `/album`, `/artist`, an optional message, reply forwarding, missing media, local tracks, disable and restart. The success cases use synthetic identifiers. Run `npm run package:check -- --live-media` separately for the muted Windows media session and read-only store checks.

### BetterDiscord method patches

Use `BdApi.Patcher.before(caller, object, method, callback)` or `new BdApi(caller).Patcher.before(object, method, callback)`. Both forms support `before`, `instead`, `after`, `getPatchesByCaller` and `unpatchAll`. Each successful registration returns a function that removes just that callback. The [fixture](../tests/fixtures/bd-package/bd-probe/patcher.js) shows both forms on prototype methods and the local dispatcher.

A `before` callback can change the argument array. An `instead` callback can call the next handler with `next.apply(receiver, args)`. An `after` callback can replace the result by returning a value other than `undefined`. Call `unpatchAll()` on the bound API in `stop()` to release the caller's callbacks. The host clears remaining registrations during teardown.

The [worker implementation](../native/plugins/compat/patcher.inc) handles up to 4,096 registrations on local JavaScript objects, including the React module and dispatcher returned by supported Webpack lookups. It returns `null` for read-only methods and non-callable data properties. A missing lifecycle method on an extensible object may be supplied temporarily. A plugin must still check whether its target module exists. Other workers, private Discord modules and native Phoenix methods are outside this scope.

The Windows tests check startup, reload, method restoration and independent runtimes. A React test changes button text and CSS class through `createElement`, measures the rendered pixels and checks that removing the patch preserves component state. For an optional comparison, run `node scripts/compare-bd-patcher.mjs` with Node 22.13 or newer and internet access. The script verifies hashes for the [BetterDiscord API](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/api/patcher.ts) and [implementation](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/modules/patcher.ts), supplies a local dispatcher, and compares the fixture and 128 callback combinations in Node. This comparison covers JavaScript semantics only.

### Fonts and field hints

[Quick CSS](GETTING_STARTED.md#change-plugin-fonts) and imported styles can supply a local `font-family` list, `font-style`, named and numeric weights, and wrapping. Families resolve once per cached list. The same resolved face drives measurement, drawing, hit regions and the focused editor. Windows may substitute a missing style. Font discovery is bounded to 12 candidates and 512 bytes per declaration. Remote fonts, file paths and web fonts are unsupported.

Plugin text accepts `letter-spacing` as a length or `normal`. The computed gap inherits, is limited to ±64 logical pixels and resets on `normal`. Nonzero spacing uses DirectWrite to shape and position text for both layout and paint. The Windows test covers combining marks, surrogate pairs, right-to-left runs, wrapping and clipping at 150% scale. The ordinary text path stays in use for unspaced runs. Native edit controls use their own text layout during typing.

Use `text-overflow: clip` or `ellipsis` on narrow labels. A solid `outline` can use individual width, style and color properties, rounded corners and a positive or negative `outline-offset`. It leaves the layout and input bounds alone. [Try the focus example](GETTING_STARTED.md#change-plugin-fonts).

For horizontal writing, logical sizes, margins, padding, insets, borders and corner radii follow the inherited direction of each element. A later physical side can override a logical side or vice versa. The compiler preserves the original order and priority. Automatic margins can absorb free space in a flex line, a grid cell or a positioned box. [Native tests](../native/plugins/compat/panel_logical_tests.hpp) cover both directions, custom property pairs, generated boxes and input after layout. Vertical writing modes and full browser text layout remain outside this implementation.

The shared CSS parser accepts `::placeholder`, `::-webkit-input-placeholder` and `::-moz-placeholder` at the end of a selector. This preserves grouped theme rules for input controls. Hint text can use separate font and color declarations. Its background and box properties cannot change the field or its click target. Entering text restores the field style.

### Icon and label styles

The native panel renderer supports solid SVG fills and strokes on paths, rectangles, circles, ellipses, lines, polylines and polygons. Nested groups inherit SVG attributes and CSS, including `currentColor`, local variables, fill rules, opacity, line caps and joins. Group opacity applies after painting the fill and stroke together. Stroke widths accept numbers and pixels from 0 to 128. SVG paint servers, external references and arbitrary group transforms remain unsupported.

Labels can inherit left, center or right alignment and uppercase or lowercase styling. The original plugin text stays intact. Themes can override the built-in defaults for `--radius-xs`, `--radius-sm`, `--radius-md`, `--radius-lg`, `--radius-xl` and `--radius-round`. These defaults are local approximations of the host style.

[See the original Vencord switch with midnight](GETTING_STARTED.md#style-plugin-icons). The test verifies both states, clicks the themed switch and removes the sheet to compare the original pixels.

Grid rows use the tallest measured cell and stretch eligible auto-sized controls. Fixed heights, explicit alignment and maximum heights remain in effect.

### Quick CSS on plugin panels

Use [Details](GETTING_STARTED.md#check-plugin-selectors) to check which selectors match elements in currently open plugin panels. Counts cover the mounted plugin document at the time of the request. A competing declaration can still override a matching rule.

The [desktop compiler](../native/desktop/quick_css.hpp) produces a native palette and a bounded stylesheet for interactive plugin documents. The [panel compiler](../native/desktop/panel_css.hpp) accepts class, ID, element, attribute, descendant, child, hover and focus selectors. Use `:root` for inherited variables. See the [working example](GETTING_STARTED.md#style-a-plugin-panel).

Versions 0.1.8 and later use a [shared selector matcher](../native/plugins/compat/selectors.inc) for panel styles and the worker’s `matches`, `closest`, `querySelector` and `querySelectorAll` methods. It supports attribute presence, exact values, prefixes, suffixes, substrings, word and language matches, quoted spaces and commas, and the ASCII case-insensitive flag. It reads current React properties and dataset values. In the cascade, `:is()` and `:not()` use their most specific branch and `:where()` contributes zero specificity.

**Versions 0.1.9 and later** also support `:first-child`, `:last-child`, `:only-child`, adjacent siblings (`+`) and subsequent siblings (`~`). For example, `.toolbar > button + button` matches a button immediately after another button in the same toolbar. Text nodes do not interrupt adjacency. The worker exposes `previousSibling`, `nextSibling`, `previousElementSibling` and `nextElementSibling` on addon nodes.

**Version 0.1.22** adds `:checked`, `:has()`, `:nth-child()`, `:nth-last-child()` and the `first`, `last`, `only`, `nth` and `nth-last` variants of `-of-type`. Inside `:has()`, use descendants, direct children (`>`), adjacent siblings (`+`) or following siblings (`~`). For example, `.row:has(+ .selected)` targets the row just before the selected one. Positions count elements, ignoring text. They accept integers, `odd`, `even` and formulas such as `2n+1`.

Plugin sheets and Quick CSS support up to six levels of nested style rules. Start a rule with `&` to extend its parent or with a combinator or selector to target another element. A grouped parent uses the strongest selector’s specificity. Declarations on either side of a nested rule retain their source order. Nested styles apply to plugin panels only. [Try it on a slider](GETTING_STARTED.md#style-a-plugin-slider).

Eleven original selectors from EditUsers, PermissionsViewer and Shiki passed matching and nonmatching checks on representative element trees. The [native fixture](../native/plugins/compat/bd_package_tests.cpp) separately checks live node moves, text siblings and rendered pixels. These checks cover selector behavior only. They do not establish full plugin compatibility.

Quick CSS limits each selector to 512 bytes and 32 parts. Both paths allow up to six nested selector functions. An unsupported branch inside a selector function rejects that selector, including exclusions. Nested `:has()`, `:nth-child(… of selector)`, escaped identifiers and arbitrary Discord elements remain unsupported. Relative matching limits traversal to bound the work on large trees, so a distant match may be skipped. A worker can query its own document only.

The renderer supports text and background colors, font size, numeric weights from 100 to 900, dimensions, margins, padding, gap and corner radius.

Use hex, RGB, HSL, OKLab or OKLCH colors and lengths in px, em, rem or percent. Variables can supply single channels, channel lists or complete colors. Nested fallbacks work inside functions. RGB and HSL support both comma and space syntax. OKLab and OKLCH take space-separated channels. All four support a slash and percentage alpha in space syntax. The native parser maps out-of-gamut OKLab and OKLCH colors to sRGB using [CSS Color 4 chroma reduction](https://www.w3.org/TR/css-color-4/#binsearch). [Lagoon](../examples/Lagoon.theme.css) demonstrates both forms. The [native parser](../native/css_color.hpp) also handles computed colors in plugin styles and menus. Each layout caches up to 256 computed color strings and clears them when its stylesheet changes.

Priority, specificity, source order and inline styles affect which declaration wins.

In v0.1.21 the [border renderer](../native/plugins/compat/panel_border.inc) accepts solid borders on all sides or individual edges, including widths and colors supplied through custom properties. The border contributes to the measured size of the box, the position of later controls and the hit area. `none` and `hidden` remove an edge. Dashed and dotted rendering remain unsupported.

The theme compiler can follow a named `@container page style(--enabled: yes)` switch on a root or body with `container-name: page`. It uses the resolved custom property and keeps the original source order. This covers theme switches. It does not implement arbitrary container size queries. Styles can match the virtual `#app-mount` ancestor and supported Discord class aliases on plugin host elements. These aliases do not expose Discord's private document to scripts. See [a shared palette with before and after images](GETTING_STARTED.md#give-plugin-panels-a-shared-palette).

The editor accepts up to 1,024 plugin selectors and 96 KiB of compiled styles as of v0.1.21. Versions 0.1.9 through 0.1.20 used a 64 KiB limit. The plugin’s own stylesheets keep their separate 512-selector limit. The [selector engine](../native/plugins/compat/selectors.inc) indexes larger sheets by required ID, class or tag on the target. It still checks ancestry, attributes and hover state at render time and applies matches in cascade order. For an oversized sheet, the [compiler](../native/desktop/extension_css.hpp) keeps shared root rules and a bounded set of rules that explicitly target add-on IDs and classes. The prefixes are `vc-`, `bd-` and `bp-`. It preserves selector qualifiers, media conditions and source order. When this smaller set also exceeds a limit, only the root rules remain.

[Linked CSS](GETTING_STARTED.md#load-linked-css) is resolved in the manager after site approval. [Theme modes](GETTING_STARTED.md#choose-a-theme-mode) project supported computed custom properties onto the plugin root. This lets the original component inherit colors such as `--interactive-icon-default` from the theme. Plugin workers receive only the compiled rules. Complex selectors, arbitrary images, full CSS variable semantics and layout changes to Discord itself remain outside this path.

Version 0.1.13 adds the [CSS named colors](https://www.w3.org/TR/css-color-4/#named-colors) and a subset of [relative colors](https://www.w3.org/TR/css-color-5/#relative-HSL). `rgb(from …)` and `hsl(from …)` support channel references, alpha and bounded arithmetic with `calc()`. The same parser runs in the [theme compiler](GETTING_STARTED.md#relative-colors-and-surface-selectors) and plugin renderer. A native pixel test renders the original SpotifyControls Play icon using `hsl(from var(--Source) h s l / alpha)` and compares it with the direct color `#18db82`. A BetterDiscord test rotates blue through 120 degrees and checks the resulting half-transparent red background. These checks cover the plugin’s own elements. They do not imply support for every CSS property or a browser layout engine.

Version 0.1.9 supports two-stop [`color-mix()`](https://www.w3.org/TR/css-color-5/#color-mix) in sRGB, linear sRGB (`srgb-linear`), OKLab, OKLCH and HSL. Omit the space to mix in OKLab. For example, `color-mix(in srgb, var(--accent, #81e8cf) 25%, transparent)` applies a quarter-strength tint. You can put a percentage on either color or both. The worker resolves variables before blending. Hue follows the shorter arc. Each expression is limited to 512 bytes and 12 nested mixes. In v0.1.12, named colors other than `transparent`, gradients and calculations in percentages are unsupported. In v0.1.12 and later, [Quick CSS](GETTING_STARTED.md#panel-and-border-transparency) also accepts alpha for the four native surfaces and neutral borders. Text and accent colors must be opaque.

Each worker receives the current sheet on startup. Rapid edits can replace unread previews. The worker holds the sheet outside the plugin DOM, reparses styles when they change and invalidates the panel and any open menu. Clearing the editor removes the override. The standalone palette validator continues to flag selectors that have no native palette mapping.

#### Scoped account panel styles

Starting in 0.1.30, a selector such as `#app-mount .panels__5e434` can set variables and text styles for controls in the account panel. A nested rule can target an individual control. Try this in Quick CSS with a plugin panel open.

~~~css
[class^="panels_"] {
  --interactive-normal: #18db82;
}
~~~

Clear the rule to restore the original colors. The [selector engine](../native/plugins/compat/selectors.inc) recognizes six-character module suffixes and the common `[class^="role_"]` and `[class*="role__"]` forms for supported host controls. A rule for `bar_` leaves `barFill_` alone. The matcher keeps the host names out of plugin DOM queries.

The native host controls the wrapper size and placement. Its background is painted once, so a translucent fill keeps the intended opacity. Width, padding and margins on the wrapper cannot move Phoenix's voice controls or resize the channel list. Child elements still use their own layout rules.

#### Theme variable names

Older BetterDiscord themes can style newer plugin components and the reverse. A declaration on an element supplies the paired name on that element and its descendants. If the same element declares both names, each keeps its own value. Names are case-sensitive. The [native layout engine](../native/plugins/compat/panel_layout.inc) performs this translation in memory. Your installed files stay unchanged.

| Older name | Current name |
| --- | --- |
| `--interactive-normal` | `--interactive-icon-default` |
| `--interactive-hover` | `--interactive-icon-hover` |
| `--interactive-active` | `--interactive-icon-active` |
| `--text-normal` | `--text-default` |
| `--header-primary` | `--text-strong` |
| `--text-muted` | `--text-subtle` |
| `--background-primary` | `--background-base-low` |
| `--background-secondary` | `--background-base-lower` |
| `--background-tertiary` | `--background-base-lowest` |
| `--background-floating` | `--background-surface-high` |
| `--brand-experiment` | `--brand-500` |

The [BetterDiscord checks](../native/plugins/compat/bd_package_tests.cpp) compare painted pixels for every pair in both directions. The [original player checks](../native/plugins/compat/spotify_js_live_tests.cpp) cover inherited control colors, explicit overrides and removal. Selector support still depends on which elements the plugin exposes.

### Responsive panels

The [query parser](../native/plugins/compat/media_queries.inc) serves both plugin stylesheets and `window.matchMedia`. A [Windows regression test](../native/plugins/compat/media_query_tests.hpp) compares callback counts and rendered pixels after a move, a resize, a motion change and listener removal.

- Test viewport width and height with `min-`, `max-` or a comparison such as `(width < 900px)`. Use `px`, `em`, `rem` or unitless zero. The base size for media-query font units is 16 pixels.
- Use `orientation`, `prefers-color-scheme` and `prefers-reduced-motion`. Combine conditions with `and`, commas or nested groups. Queries are limited to 512 characters. Unknown conditions stay inactive.
- Subscribe with `addEventListener("change", fn)`, `onchange` or `addListener(fn)`. A notification requires a change in the result. A position-only move leaves the viewport unchanged. A size change also delivers a window `resize` event. Windows motion subscriptions use existing worker turns and stop sampling when the last listener leaves.
- [Quick CSS](GETTING_STARTED.md#responsive-plugin-styles) validates each condition before forwarding panel rules. The existing static light and dark rules still apply to theme imports and palette projection. New viewport and motion rules only affect plugin-owned content. They do not enable conditional imports.
- [Horizontal flex rows](../native/plugins/compat/panel_flex.inc) support explicit grow, shrink and basis values, line wrapping, gaps and alignment. Flex columns support alignment and distribution. [Grid columns](../native/plugins/compat/panel_grid.inc) accept up to 32 tracks, including fixed and fractional widths, basic intrinsic sizes, one level of `repeat()` and a length-to-fraction `minmax()`. Flex containers can reverse their rows or columns. Flex and grid children honor [visual order](https://www.w3.org/TR/css-flexbox-1/#order-property) with stable ties and unchanged Tab order. Panels default to border boxes and accept an explicit [content box](https://www.w3.org/TR/css-sizing-3/#box-sizing). The native cursor follows supported hints such as `pointer` and `default`. Column wrapping, named grid lines and explicit grid placement remain unsupported.

### Local image previews and dialog tabs

The shared Vencord host exposes `TabBar`, `TabBar.Item`, `Modal.input` and `Modal.actionBarInput`. Tab groups have one sequential focus stop. Left and Right change horizontal tabs, Up and Down change vertical tabs, and Home and End select the first and last available tabs. A disabled item cannot be selected. Windows accessibility clients receive the tab role and selected state.

An isolated [original-source test](../native/plugins/compat/vencord_settings_tests.hpp) invokes the EditUsers menu callback with a synthetic user, changes tabs and selects a generated PNG through a test-owned Windows picker. It checks the actual preview pixels and dialog dismissal. A Windows accessibility reader verifies the labels, positions and selected state of all four tabs after each change. **A real Phoenix user menu is still required to use EditUsers on Discord profiles.** The test does not read or change an account.

The [local picture loader](../native/plugins/compat/local_reader.inc) accepts worker-owned blob URLs and bounded base64 data images. The [native decoder](../native/plugins/compat/web_images.hpp) accepts at most 4 MiB of encoded bytes, 4,096 pixels per edge and 4,194,304 pixels total. Inline data URLs have a separate 524,288-character limit. It renders the first frame with alpha, antialiased corners and `object-fit` values `fill`, `contain`, `cover`, `none` or `scale-down`. Up to eight previews are cached per worker, downsampled to a maximum edge of 512 pixels. Layout uses the original dimensions. Revoking the URL or closing the worker releases its cache entry. Filesystem paths and remote URLs are never opened by the image renderer.

Set [`object-position`](https://www.w3.org/TR/css-images-3/#the-object-position) to choose the visible crop of a local image or a media cover. The default is centered. The [layout](../native/plugins/compat/panel_layout.inc) supports corner keywords, percentages, lengths in px, em or rem, and paired edge offsets such as `bottom 2px right 4px`. Percentages apply to the space left after fitting. The [pixel tests](../native/plugins/compat/panel_image_tests.hpp) check left and right crops, bottom alignment, rounded edges, offsets and an image moved completely outside its box.

### Keep content inside a plugin panel

In v0.1.40 the worker respects `overflow: hidden` and `overflow: clip` on plugin containers. Both crop descendants to the rectangular padding box. A nested container keeps the intersection of all its parents. The [original SpotifyControls stylesheet](../plugins/spotify-controls-js/upstream/spotifyStyles.css) uses this for its title block. The same rules work in imported CSS and **Quick CSS**. Use `overflow: visible` to undo an earlier clip.

The [shared layout](../native/plugins/compat/panel_clip.inc) uses the visible area for clicks, hover, keyboard focus, tooltips, drag targets and accessible control bounds. A cropped slider still uses its full track to calculate values. The [Windows tests](../native/plugins/compat/panel_clip_tests.hpp) compare pixels and click callbacks on both sides of a clip, restore the original tree and check nested opacity and a partially hidden slider.

[Nested lists](../native/plugins/compat/panel_scroll.inc) share wheel routing, keyboard navigation and clipped hit targets. Use `overflow: auto`, `scroll`, or separate `overflow-x` and `overflow-y` values. The worker supports `scrollbar-width`, paired thumb and track colors, and vertical scroll containment. [Shared scroller components](../native/plugins/compat/vencord/scrollers.jsx) expose offsets, dimensions and scrolling methods to plugin code. Clipping is rectangular. Rounded corners, draggable scrollbar thumbs and full browser layout behavior remain open. These rules affect plugin content only.

### Shadows and pressed controls

[Text shadows](GETTING_STARTED.md#add-a-text-shadow) follow plugin labels through wrapping, clipping, rotation and opacity changes. Use up to four layers with two offsets, an optional blur of 0–32 CSS pixels and an optional color. The first layer goes on top. Children inherit the effect. Use `none` to reset it. The [native painter](../native/plugins/compat/panel_text_shadow.hpp) limits the area and amount of filtering per frame. Very large effects can be skipped. Text remains visible and the shadow never enlarges a click target.

BetterPhoenix draws [box shadows](https://www.w3.org/TR/css-backgrounds-3/#shadow-layers) in plugin panels and menus. List up to four layers. The first layer appears on top within each group. Outer shadows stop at the border edge. Inset shadows sit inside the padding edge, above the background and below the border. They follow rounded corners and parent clipping. Try the [pressed button example](GETTING_STARTED.md#show-a-pressed-button).

Each layer takes horizontal and vertical offsets, optional blur and spread, an optional color and optional `inset`. The default is the element’s text color. Use zero or lengths in px, em, rem, vw, vh, vmin or vmax. Blur is between 0 and 128 CSS pixels. This implementation supports a single corner radius. Unequal border widths use the widest edge to estimate the inner radius. Very large shadows may be skipped when they exceed the [per-frame work and memory limits](../native/plugins/compat/panel_shadow.hpp). The renderer keeps the controls and their hit regions.

`:active` matches a primary pointer press on a plugin control and its ancestors. Release, capture loss and replacement clear the state. The click goes to the original target only if released over it. Sliders and drag sources keep their separate capture rules. Menus and normal panels use the same [node identity](../native/plugins/compat/panel_paint.hpp). Hover, keyboard focus and the pressed state can have different styles. Native Discord controls remain outside this selector scope.

### Background images on plugin panels

A plugin’s own CSS, themes and Quick CSS can combine one image or gradient with a base color. The [worker](../native/plugins/compat/panel_background.inc) resolves variables per element and respects longhand overrides, source order and `!important`. A later `background` resets position, repeat, size, image and color. See the [Quick CSS example](GETTING_STARTED.md#style-a-plugin-background).

* `background-size` supports `auto`, `cover`, `contain` and one or two sizes. Percentages refer to the padding box.
* `background-position` accepts axis keywords, lengths, percentages and edge offsets such as `right 4px bottom`. The slash in the [shorthand](https://www.w3.org/TR/css-backgrounds-3/#the-background) separates position and size.
* Use `repeat`, `no-repeat`, `repeat-x`, `repeat-y` or two repeat values. A single textured paint operation handles tiles without adding layout boxes or click targets.

The [Quick CSS reader](../native/desktop/panel_css.hpp) accepts direct base64 PNG, JPEG, WebP, BMP and GIF image declarations up to 16 KiB. Variables have a 512-byte limit. A plugin can also use an object URL created in its own worker. Images share the worker’s eight-image cache and 512-pixel decoding limit. This path cannot fetch a web URL or read a file. Multiple layers, SVG backgrounds and fixed attachment remain unsupported.

### Panel gradients

A supported `background` or `background-image` declaration can draw one `linear-gradient()` or `radial-gradient()` on a native plugin element. The [parser](../native/css_gradient.hpp) accepts CSS angles, sides or corners, alpha colors, resolved variables, percentages and two positions on one stop. It accepts up to 16 stops after expansion and a value of up to 512 bytes. Pixel offsets on color stops, color hints, repeating gradients and multiple layers remain unsupported.

The [radial parser](../native/css_radial.hpp) uses [CSS Images geometry](https://www.w3.org/TR/css-images-3/#radial-gradients). Use `circle` or `ellipse`, side or corner extents such as `closest-side`, and an optional `at` position with one or two values. A circle takes one pixel radius, an ellipse takes two pixel or percentage radii. Without a size or center, the ellipse reaches the farthest corner from the middle of the element.

The worker [caches radial pixels](../native/plugins/compat/panel_radial.hpp) while the plugin runs. Drawing a frame can generate up to 262,144 pixels, shared between radial layers. The cache holds up to eight images and 1 MiB of pixel data. Large layers scale to fit. A new position on screen reuses existing pixels. A different size, resolution or resolved gradient can require a new image. [Wallpaper import](GETTING_STARTED.md#use-a-css-gradient) renders the background separately and saves it as a local PNG.

The [desktop mapper](../native/desktop/surface_css.hpp) can use an unambiguous filled primary button color when the theme supplies no explicit accent. A supported opaque gradient in that position yields a solid midpoint for the native accent. A matching element in a plugin panel can receive the gradient itself. A [theme report](GETTING_STARTED.md#find-the-rule-behind-a-color) marks the approximation. The app does not turn a gradient into a downloaded wallpaper.

### Panel motion and visual effects

The [native image path](../native/plugins/compat/panel_paint.hpp) can clip artwork, canvases and cover images to rounded or elliptical corners. The same corner geometry applies to panel fills, shadows, gradients and borders. The [filter parser](../native/css_filters.hpp) accepts up to eight color effects on artwork. Use `brightness`, `contrast`, `grayscale`, `hue-rotate`, `invert`, `opacity`, `saturate` or `sepia`. Unsupported lists leave the image unfiltered. Blur is available on [wallpaper](GETTING_STARTED.md#wallpaper-filters).

The painter combines colors into one matrix per image draw. It clamps the final channels, so a chain with intermediate oversaturation can differ from browser rendering. Compatible lists animate in order. Changing the order switches the list at the midpoint. These controls do not create a page-wide filter or resample the Discord window.

Plugin labels support `text-transform: capitalize` and inherited unitless `line-height`. Logical padding and margins use horizontal left-to-right flow. Vertical writing modes and bidirectional layout remain outside this subset.

The [shared transition code](../native/plugins/compat/panel_motion.inc) animates numeric heights, opacity, brightness, text color, solid backgrounds, SVG fill and stroke, and translations on plugin elements. It mixes colors in premultiplied sRGB. A child that inherits animated paint follows its parent without an extra fade. The same translated box drives paint and hit testing.

Quick CSS accepts one `translateX()`, `translateY()` or `translate()` with plain lengths in px, em, rem, percentages or zero. Percentages use the element's own width and height. Rotation, chained transforms and interpolation between SVG path geometries are outside this subset.

For styles authored inside a plugin, passive text can also use a trailing rotation in degrees, turns, radians or gradians. `transitionend` and `transitioncancel` bubble in the plugin document. Callbacks run after the paint pass. The renderer drops pending events for detached elements and starts fresh when a node is reused. Internal transition durations and delays are bounded at 60 seconds.

The original Vencord switch slides over 100 ms. With [midnight applied](GETTING_STARTED.md#style-plugin-icons), the track, thumb and mark change color over 200 ms. Use `transition` or the property, duration, delay and timing function longhands. Supported timing functions are `linear`, `ease`, `ease-in`, `ease-out` and `ease-in-out`. Quick CSS accepts up to 16 transitions per list and time values up to 10 seconds. The painter also supports underlined text. Opacity applies to a group so overlapping children fade together. The painter limits temporary group storage to 16 MiB and nesting to 16 levels.

While a transition runs, the worker schedules frames at roughly 16 ms intervals. It uses elapsed time and releases the timer when the panel settles or hides. Turning Windows animation effects off applies the end values immediately. This covers a subset of panel CSS. Popup animations, general filters and keyframes remain unsupported. A [subset of media queries](GETTING_STARTED.md#responsive-plugin-styles) works in plugin panels.

Run `node --test tests/panel-motion.test.mjs` to check intermediate frames, reversal and reduced motion. To capture the bundled original player after a desktop test build, use a fresh empty directory in PowerShell.

```powershell
New-Item -ItemType Directory -Path .\build\desktop\frames
.\build\desktop\music-tests.exe --live .\plugins\spotify-controls-js\bundle\spotify-controls-js-bundle.js --capture .\build\desktop\frames
```

The probe renders the component in a separate native test window using a muted Windows media session it owns. It records the cover before, during and after hover and the panel as it expands and collapses. It skips the intermediate frame when Windows animations are off. These captures cannot establish pixel parity with Vencord inside Discord.

### Sliders and input timing

When a shared Slider supplies `onValueRender`, pausing over its track shows the value under the pointer. The [range calculation](../native/plugins/compat/panel_layout.inc) applies the same step or marker as a click. Hover never dispatches an input or change event. A non-text result or thrown formatter leaves the hint hidden. The original component still owns accessibility text, playback and seeking.

The native [tooltip](../native/plugins/compat/panel_tooltip.hpp) accepts opaque `color` and `background-color` through `.bp-tooltipGrey` and supported build-suffixed class names. The style target belongs to the host and does not appear in plugin DOM queries. It uses the next worker tick after a 40 ms pause. Once visible, the label moves with the pointer. Changes in the same range reuse the window and leave the panel bitmap alone. See the [measurement](PERFORMANCE.md#range-preview-timing).

The [shared Slider](../native/plugins/compat/vencord/webpack-common.js) exposes track, fill and handle elements to plugin CSS. The [panel renderer](../native/plugins/compat/panel_layout.inc) compiles selectors when the stylesheet changes. It rechecks node classes, ancestry and hover on each layout. Lengths support simple sums and scalar products or divisions in `calc()`. Nested expressions and general browser layout remain open.

The worker queues a frame on interaction. Continuous drags share a bounded queue and keep the latest position for the captured range. Release works outside its rectangle. Removing the element, replacing it or canceling capture prevents a pending drag from acting on the replacement. BetterDiscord DOM ranges report `input` and `change` events. The Vencord adapter passes numbers to the plugin's slider callbacks. Timers use elapsed time, so extra pointer events cannot fast-forward a plugin's debounce interval.

The native tests change a CSS variable and verify both the hover fill and the visible handle in the rendered image. The menu test exercises volume changes and cancellation. These tests use a local request collector. The independent [BetterDiscord test](../native/plugins/compat/bd_package_tests.cpp) checks step rounding, clamping, queued input, replacement and cancellation.

### Plugin input and playback

[SpotifyControls](../plugins/spotify-controls-js/upstream/PlayerComponent.tsx) builds the buttons, picks the next repeat and shuffle settings, and decides when Previous should restart a track. Its [store](../plugins/spotify-controls-js/upstream/SpotifyStore.ts) makes the requests. The shared adapter translates supported requests to Windows media operations. It validates permissions, the session revision, capabilities and argument ranges. The plugin may request any valid repeat or shuffle target, including the current value.

For source imports, the [shared host](../native/plugins/compat/vencord/bootstrap.js) keeps the request pending until Windows answers. A missing session, unsupported operation, stale target or declined request rejects the promise. A successful transport response means the player accepted the operation. Playback events supply the actual position and state. Volume also requires a matching Windows media session and readback from the same mixer instance.

The portable media check uses a muted Windows player. It verifies the original component’s pause, two seeks and resume. A [three-track playlist](../native/probe/playlist_controls.inc) verifies Next, both actions of Previous, shuffle and all three repeat modes. The check reads Windows playback state, verifies the component’s rendered state and compares the button pixels after hover ends. It also changes the original Previous preference, checks that a mid-song press changes tracks and verifies that an old seek cannot target a new track. A separate source import test supplies delayed success and failure responses for shuffle and volume. Live Spotify playback remains unverified.

After a successful seek, the [timeline](../native/plugins/paused_timeline.hpp) advances from the accepted position while playing and stays there while paused. A new provider timestamp, reported position, playback state, track, session or duration supersedes the estimate. A rejected seek never changes the estimate. Historical self-contained test bundles retain their embedded adapters.

The [shared panel](../native/plugins/compat/panel_layout.inc) dispatches keydown to the focused element before applying button, range and Tab defaults. Plugins can cancel those defaults with `preventDefault()`. The adapter exposes `document.activeElement`, focus and blur handlers, and the `:focus`, `:focus-visible` and `:focus-within` selectors. The [Windows accessibility provider](../native/plugins/compat/panel_access.hpp) exposes names, roles, values and bounds from the same layout used for mouse input. Queued actions identify a specific node and expire if that node disappears.

[Focus controls](LOCAL_PLUGINS.md#keyboard-controls) requests [Windows foreground activation](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setforegroundwindow) for the selected worker’s visible panel. Windows can decline the request. Standard text editing, full browser event propagation and full ARIA support remain open.

### Local reference menus

Both runtimes use the same [reference parser](../native/plugins/compat/vencord/selection-context.js) for explicitly selected text and whole drafts. It recognizes exact user and channel mentions, custom emoji codes and supported Discord profile, server and channel links. It passes the parsed IDs to the corresponding registered menu. Emoji metadata is local. The DOM adapter synchronizes `dataset` with `data-*` attributes. A copy action can use `DiscordNative.clipboard.copy` under the same gesture requirement as the shared clipboard writer. It cannot read the clipboard. There is no lookup of live user, guild, channel or message records. [Try a reference menu](LOCAL_PLUGINS.md#open-a-menu-for-a-mention-or-link).

### Plugin-owned context menus

The [Vencord components](../native/plugins/compat/vencord/menu.jsx) mount the plugin’s own React menu in a separate root. An independent [BetterDiscord ContextMenu](https://docs.betterdiscord.app/api/contextmenu) subset accepts declarative items and groups. Both use the same [native popup window](../native/plugins/compat/popup.hpp), CSS layout and input queue. The worker runs callbacks on its normal tick. No browser or extra process is created per menu.

**Submenus in v0.1.9 and later** use nested Vencord `MenuItem` children or BetterDiscord items with `type: "submenu"` and an `items` array. Hover or press Right to open a branch. Up and Down select enabled entries, Left returns to the parent, Enter activates the selection and Escape closes the menu. The surface supports up to three nested branches, subject to screen size and the native bitmap limit. Remote icons are not downloaded.

The [shared patch API](../native/plugins/compat/vencord/api-ContextMenu.js) implements [Vencord's ContextMenu contract](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/api/ContextMenu.ts) for the current worker. Use `addContextMenuPatch` with a navigation ID or an array of IDs. Use `addGlobalContextMenuPatch` to observe every Vencord menu in that worker. Matching callbacks run first, followed by global callbacks. The latter receive the navigation ID before the mutable children and extra arguments. A thrown callback is logged and later callbacks still run.

`findGroupChildrenByChildId` searches nested groups by one or several item IDs. Its optional third argument enables substring matching. Insert or remove items in the returned array. Each render starts with a fresh copy of the original menu tree. Use the matching `removeContextMenuPatch` or `removeGlobalContextMenuPatch` to unregister a callback. Stopping the plugin removes its subscriptions.

The [native tests](../native/plugins/compat/menu_patch_tests.hpp) exercise repeated openings, single-child groups, duplicate registrations, a throwing callback and cleanup. For [ReplaceGoogleSearch](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/replaceGoogleSearch/index.tsx), a fresh import offers a [local draft](LOCAL_PLUGINS.md#search-selected-text). The [native selection test](../native/plugins/compat/composer_tests.hpp) verifies the actual selection across a line break, the original submenu and URL encoding. A separate mock provider checks the single-engine setting and restoration after clearing the selection. Both tests use an in-memory URL recorder.

[BetterDiscord selection menus](../native/plugins/compat/vencord/bd-menu.jsx) expose the local text actions through both a patchable module and `BdApi.ContextMenu.patch`. The local menu accepts the `message` ID, a matching wildcard or a regular expression. Callbacks receive the mutable menu and a target field. They get no Discord message or channel. Use `unpatch` with the same callback or invoke the cancellation function. Other client menu targets remain unavailable.

The native checks retain `song-menu.png` and `album-menu.png` under the build’s session log directory. They read back the popup bitmap and check icons and text separately. The song test supplies a synthetic ID, records the requested clipboard text and links, and checks both URL and URI preferences. The album test checks slider click and drag callbacks. A separate `music-tests.exe --live` run checks an owned silent session’s artwork pixels and Escape dismissal. These checks leave the system clipboard and external apps alone.

The [BetterDiscord fixture](../native/plugins/compat/bd_package_tests.cpp) runs in its own worker without Vencord. It verifies grouping, a disabled command, a toggle callback, two nested submenus, cancellation on hide and cleanup on stop. Patching Discord’s built-in menus, cross-plugin patch ordering, arbitrary custom controls and exact reference-client styling remain open.

### Rebuild the embedded tools

These commands are for maintainers changing the compiler or shared adapters. Run from the project root. The checked-in bundles keep a normal Windows build offline.

```powershell
$tools = Join-Path $PWD ".local/vencord-compiler"
New-Item -ItemType Directory -Force -Path $tools | Out-Null
Copy-Item scripts/vencord-tools/package*.json $tools
npm ci --prefix $tools --ignore-scripts --no-audit --no-fund
node scripts/vencord-tools/build.mjs $tools
git diff --exit-code -- scripts/vencord-tools
```

### Original title bar menus

The [declaration reader](../native/plugins/compat/vencord/component-declarations.js) recognizes a component wrapper around a trailing child list. It gives React the plugin’s exported function. A separate patch that changes navigation buttons in the same source module cannot claim this slot. BetterPhoenix never evaluates the replacement string. The [title bar placement check](IMPLEMENTATION_STATUS.md#native-title-bar) uses the visible Phoenix caption and one measured empty position. The manager labels this startup result **Title bar**.

The [shared controls adapter](../native/plugins/compat/vencord/shared-controls.js) publishes visible switches, fixed lists of choices and continuous sliders. Up to 32 controls and 8 KiB of descriptors fit in each worker’s snapshot. The combined menu budget is 32 KiB. Another worker receives the current value and public choices. It cannot request the owner’s text fields, storage or executable callbacks through this interface. A selection sends an option index or bounded number through the [native worker channel](../native/plugins/public_controls.hpp). The owner checks the active revision, key, type, availability and original validation rules before saving. A mounted menu subscribes to changes and stops listening on close. An edit made against a retired worker cannot be replayed against its replacement.

The original menu can open the installed plugin, theme and Quick CSS pages. The notification list uses the original log and settings components with 12 entries per page. Desktop notification permission is unavailable in these workers, so the original permission check can fall back to in-app delivery. Preferences and history stay local to each worker. Custom toolbox callbacks from another process and general changes to Phoenix’s own header layout remain unsupported.

Run the [portable check](../scripts/check-portable.mjs) with a visible English Phoenix window and your pinned Vencord ZIP.

~~~powershell
rtk proxy node scripts/check-portable.mjs --vencord-zip "C:\Downloads\Vencord.zip" --live-toolbar
~~~

## Verification gates

```
node scripts/build-native.mjs --desktop --test --out-dir build/native/verify-dist2
```

Must exit 0 with:

- The module test renders and unmounts a hooked Vencord component through the shared renderer, patches a discovered BetterDiscord export and restores it. Two separate workers check object identity and isolation during startup and restart.
- The package test imports both [event observers](../tests/fixtures/flux/). It checks ordered delivery, nested dispatch, listener mutation, worker isolation, error handling, cleanup, restart and read-only access.
- The desktop controls test starts two worker processes, forces one test worker to exit and checks recovery and persistence after a manager restart.
- `isolated-plugin-surface` verifies two concurrent fake-window runtimes, exact pixels, sequence numbers, stale-output rejection and cleanup.
- `plugin-pixel-readback-warp` checks atlas clipping, BGRA ordering, state restoration and channel retirement. The hardware test is recorded separately when a GPU is available.
- `oneko-original-wrapper` verifies offline resource lookup, actual sprite output, DOM removal and reactivation.
- `source-spotify-controls-js` and `source-spotify-crack-js` start from the original source folders. One checks actual component output and the other checks unsupported patch reporting.
- `verify-vencord-fixtures` compares each bundle's recorded source hashes with the complete adjacent upstream folder. This detects stale inputs. Rebuild and compare the generated files to check the bundle itself.
- `test-spotify-js-live-adapter` checks the original React component, the five rasterized SVGs, title, artist, both times, progress track and hit-tested Pause control. A live stylesheet edit must recolor the native pause icon. It also checks callbacks and layer retirement.
- `test-spotify-crack-js-live-adapter` must report `PASS unsupported-webpack-patches`. This checks that the host rejects the package and gives it no compatibility credit.

Run `npm run check`, `npm run docs:check` and `npm test` as well.

### Reproduce the development fixtures

From the repo root in PowerShell, use a separate local directory for the build dependencies.

```powershell
$tools = Join-Path $PWD ".local/vencord-build"
npm install --prefix $tools --ignore-scripts --no-audit --no-fund --no-save react@19.2.0 react-reconciler@0.33.0 scheduler@0.27.0 esbuild@0.25.11
node scripts/build-vencord-bundle.mjs --esbuild-root $tools --plugin spotify-controls-js --check
node scripts/build-vencord-bundle.mjs --esbuild-root $tools --plugin spotify-crack-js --check
node scripts/verify-vencord-fixtures.mjs
```

The two `--check` commands compare the checked-in fixtures with a fresh build in memory. To regenerate an outdated fixture, run its command again without that flag and review the diff. The final command checks the original source hashes.

For a different source directory, use `--source <directory> --out <file.js>`. The bundler resolves a limited set of Vencord imports from `native/plugins/compat/vencord`. New imports may require shared host support. This separate developer workflow produces the reference fixture bundles for comparison. The desktop importer accepts source directly.

After the native test build above, run the following in an interactive Windows session with media controls available.

```powershell
$bundle = (Resolve-Path plugins/spotify-controls-js/bundle/spotify-controls-js-bundle.js).Path
./build/native/verify-dist2/music-tests.exe --live $bundle
```

The live probe publishes its own silent Windows media session and checks metadata, cover pixels, pause, seek, play and cleanup. It sends Windows mouse messages through native hit testing on an isolated test window. The 120-second fixture must pause, seek to 30 seconds, drag to 90 seconds and resume. The test reads positions from the Windows player. It also reports the median, p95, p99 and maximum for 100 alternating timeline hover and leave events. Timing starts at window message dispatch and stops when Windows accepts the new layer. Measuring physical input and display latency requires a separate trace. These checks do not exercise a Spotify account. The portable app excludes the two development bundles.

### Check event delivery from the portable ZIP

Run the following in an interactive Windows session with media playback available.

```powershell
npm run build:desktop
npm run package:desktop
npm run package:check -- --live-media
```

The ordinary package check imports the original player and both observer fixtures with the extracted manager. It checks the media access headers and the BetterDiscord file contents. The optional live step runs those installed files in separate QuickJS contexts in the native test executable. The original player controls a muted Windows test session. Both observers receive playback and retirement events, and their pause requests must fail. The test uses no Discord account or real Spotify device.

### Verify the repository ZIP

The desktop picker can [browse the tested repository](LOCAL_PLUGINS.md#browse-vencord) without a manual download. For a reproducible test, supply the same pinned source as an independent fixture. The portable ZIP suite checks a cold cache, altered data, cancellation, offline reuse, descriptions and keyboard selection. Add `--browse-vencord` to the command below to also run a fresh desktop download from GitHub in its own profile and compare the selected plugin against a manual import.

Download the [pinned Vencord source ZIP](https://codeload.github.com/Vendicated/Vencord/zip/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2) as `Vencord.zip` in your project build directory. After building and packaging the Windows desktop, run the command below with one supported Phoenix window open.

~~~powershell
node scripts/check-portable.mjs --vencord-zip .\build\Vencord.zip --managed-media
~~~

The optional check expects archive SHA-256 `f04142a418795d221c2bd267bf6c703a1dcb6c6fd6d7cbf8816de9b392f6ed8f`. The in-app catalog and its test use this pin. The manual file picker also accepts other archives. The test uses a disposable extraction. It checks the 17 shared component and utility files in the ZIP installation and compares the compiled local player modules byte for byte with a folder import after normalizing only the shared dependency paths. It also starts and removes Oneko, then runs the [two-player test](#verify-the-managed-music-source) with the ZIP-installed player.

The [component probe](../scripts/lib/vencord-component-probe.mjs) builds a temporary repository with an independent test plugin and unmodified Vencord Button, Icons and Link files. The [native test](../native/plugins/compat/component_tests.hpp) verifies equal-specificity plugin overrides, minimum control height, background and hover pixels, mouse and keyboard callbacks, disabled controls, teardown, separate same-name local imports and rejection of cross-tree paths. This checks a component on an isolated panel. Each plugin still needs its own activation and behavior tests.

The native test also compiles every top-level source through the same ZIP reader and compiler the manager uses. It compares each result and first error with the [checked-in report](research/VENCORD_IMPORT.tsv). Entry points are never executed during this scan. To review the raw output after a compiler change, run `bd-package-tests.exe --audit-vencord-zip` from a directory containing the pinned `Vencord.zip`. The table keeps the folder, compiler result and first error for each entry in that order.

A [first-party settings fixture](../scripts/lib/vencord-settings-probe.mjs) checks deferred rendering, nested updates and persistence independently. The [native settings tests](../native/plugins/compat/vencord_settings_tests.hpp) compile complete upstream plugins. The [CustomCommands](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/customCommands) test opens the original nested form, checks validation, creates a multiline command, exercises a default argument, reloads and removes it. Command delivery stays in memory. The catalog checks also require a blocked message listener to remain disabled when there is no Phoenix composer.

#### Check the isolated runtime inventory

Add `--inspect-runtime` to the repository ZIP command above to evaluate the verified snapshot in disposable workers. This flag runs third-party code. Use only the pinned source and the matching test build. The [report](research/VENCORD_RUNTIME.tsv) separates entry evaluation, lifecycle start, stop, the availability of settings, command path counts, the independent inactive editor result and the first error. A dash means that step was skipped or no error was recorded. No Discord account, connected store, media player or network resource is supplied to these workers. Plugin features that depend on these providers require separate checks.

A **draft** result marks an entry whose worker registered a [local draft](LOCAL_PLUGINS.md#use-a-local-draft) and shut down cleanly. Its draft action does not count as a slash command. To check the optional data path, add `--draft-data .\data.min.json` to the pinned ZIP command with a local copy of the [reviewed data](https://github.com/ClearURLs/Rules/blob/dd46755c39562a13725c5b226cf41e47720b545b/data.min.json). The desktop test checks the cache separately. The inventory stays offline and uses an empty data store. For a separate, opt-in live check, add `--fetch-draft-data` to the pinned ZIP command. The test approves the manager’s download in a disposable profile, checks the saved bytes and requires a second action before the plugin starts.

The same option runs the original SpotifyControls code in 100 fresh JavaScript runtimes within one test process after five warmups. Each one opens the original settings dialog, dismisses it and stops. It records setup time, first panel preparation, handles, GUI resources and process private bytes. The measurement excludes source compilation, live playback and compositor latency. Use `--live-plugins` separately on a Windows desktop with one visible supported Phoenix window to test the manager, original settings and the older source path.

The [archive reader](../native/plugins/plugin_archive.hpp) holds the ZIP in memory while the picker is open. Vencord dependencies are resolved by exact archive keys under the selected directory. The reader does not expand unrelated files to disk or search the local filesystem for missing modules. Standalone BetterDiscord scripts are copied unchanged with a `bd-` filename prefix. The [miniz license](../vendor/miniz/LICENSE) is included in the portable notice.

### Verify the managed music source

Leave one supported native Phoenix window open with its account row visible. From a packaged Windows test build, run the following.

~~~powershell
node scripts/check-portable.mjs --managed-media
~~~

The extracted manager imports the original SpotifyControls folder and starts a normal isolated plugin worker. The check creates two muted Windows players in separate test processes. It selects one through [Music source](LOCAL_PLUGINS.md#choose-a-music-source), sends mouse input only to the worker's panel, and reads back pause, seek and resume from the selected player. It restarts the manager, closes the selected session, checks that the panel disappears while the other player remains available, then explicitly selects the second source. The test also compares the installed plugin bytes before and after. It cannot verify an actual Spotify account or exact visual parity with Vencord.

Source selection belongs to the host. Only an enabled media plugin can use the picker. The manager requests app identities on its existing status tick while that plugin is selected. The worker returns up to 32 source identifiers of at most 255 UTF-16 code units. It stores the selection with the installation's enable switch. Plugin settings and the plugin's UI stay independent of this choice.

To check fallback motion with the original player and sprite, run the following **only on an idle test desktop**. The check moves the foreground Phoenix window 96 times. Use a restored window with room around it, no call or stream, normal animation settings and at least a minute of idle time. Schedule the command from a hidden terminal so Phoenix keeps focus. The probe verifies the starting bounds again after the run. It stops if foreground ownership, user input or expected placement changes.

```powershell
node scripts/check-portable.mjs --phoenix-panel --phoenix-motion
```

An independent observer checks both rectangles at 7 and 16 ms while the plugin thread stays busy. It measures from the command and from the observed client move. [Recorded measurements](IMPLEMENTATION_STATUS.md#fallback-movement-while-dragging) include failed deadlines and the slowest observations. This is a developer test. Installation and startup never move Discord for this purpose.

### Placement in Phoenix

With exactly one supported native Phoenix client open and the account row visible, run this after building and packaging the desktop app.

~~~powershell
node scripts/check-portable.mjs --phoenix-panel
~~~

The extracted app imports the original source. A separate Windows test process loads that installed copy and provides a muted test session. It checks the visible layer against an independent reading of the account row, verifies artwork, metadata and all five controls, then checks that the panel disappears when playback ends. If there is enough vertical space, it clicks the cover twice and checks that the same window stays attached as the plugin expands and collapses its artwork. A skip is reported when the window is too short.

Add `--capture-panel` to save the imported component’s rendered pixels in a new `build/desktop/verification/player-frames-*` folder. The files contain only the test layer. The probe never screenshots the desktop or sends commands to Discord or personal music apps. The test seeks a silent local track to one minute. The hovered image must show the original track and thumb. After the CSS fade the entire panel must match its paused image. It also applies six older color names and their current equivalents. Both images must match each other and differ from the original. Cancelling a press on the original Play button must restore [its ring](GETTING_STARTED.md#show-a-pressed-button) without starting playback. Clearing the theme must restore the original pixels above the same account row.

The same command also runs an isolated playback test. It changes the host density to 125%, 150%, 200% and back to 100%, checks artwork pixels and click targets at each size, then seeks and drags at 150%. It leaves Windows display settings alone.

For a separate check with the bundled fixture, pass a fresh, existing directory as the last argument.

~~~powershell
$frames = New-Item -ItemType Directory -Path .\build\desktop\player-frames
.\build\desktop\music-tests.exe --phoenix-panel .\plugins\spotify-controls-js\bundle\spotify-controls-js-bundle.js $frames.FullName
~~~

On Phoenix 2.0.101321, Windows exposes the account group as `user-panels` with separate IDs for mute, deafen and settings. BetterPhoenix checks those IDs first. On a client that lacks the group ID it looks for a unique group with the English button labels. An ambiguous match, stale sample or missing group hides the panel. Only the first method was verified on this build. Other locales still need a live check.

To check the connection status without opening Discord, run `npm run package:check -- --check-visuals` from the matching Windows build. This uses the extracted executable, a bundled sprite, a disposable BetterDiscord button and an offscreen DirectComposition window owned by the test. The test requires hardware D3D11. It checks a delayed first commit, 64 moves for each plugin, hiding, restoring and reconnecting. The [button check](IMPLEMENTATION_STATUS.md#input-during-script-execution) also verifies the clickable area and the result of five clicks. The `--live-plugins` check also runs this test and verifies the [visible status in the manager](IMPLEMENTATION_STATUS.md#panel-connection-status).

To [measure worker startup and retirement](PERFORMANCE.md#plugin-lifecycles), add `--restart-controls` for a BetterDiscord button, `--restart-workers` for the original bundled sprite or both for 200 launches. Each worker must present a frame, exit normally and release its visual before the next one starts.

Starting in v0.1.26, the worker subscribes to Windows bounding rectangle changes on that group only. A notification wakes the existing geometry reader. During a client resize, the worker keeps an ID-verified group at its last measured distance from the bottom while waiting for updated bounds. During the transition, the old panel gives up clicks and pixels in the newly occupied area. If a provider omits notifications, the idle check still runs about every 600 ms. See the [account resize tests](IMPLEMENTATION_STATUS.md#account-area-changes).

Starting with v0.1.25, **Client → Connect Phoenix** lets supported plugin panels and sprites move as part of the Phoenix window. The [renderer](../native/plugins/compat/composition_service.hpp) accepts visuals from workers in the same installation. It shares a graphics device across those visuals and releases it after about three idle seconds. The worker reuses the original bitmap and sends changes in client coordinates. A window move alone needs no new bitmap. Input and accessibility still use worker windows. From v0.1.27, a connected panel’s tooltips and the worker’s toast stacks also move with the client. See the [visible test results](IMPLEMENTATION_STATUS.md#passive-notifications-and-tooltips).

Starting in v0.1.28, [plugin context menus](IMPLEMENTATION_STATUS.md#connected-plugin-menus) also move with a connected panel when they fit inside the client. Menus appear above notifications. Cutouts keep native popups clickable. Labels and menus that cross the client edge use separate windows so you can still see the whole item.

[Connected plugin dialogs](IMPLEMENTATION_STATUS.md#connected-plugin-dialogs) draw above regular panels. The input owner stays in place during a renderer disconnect, so you can finish editing or dismiss the dialog. A dialog opened without a renderer uses its own window until you close it. The manager’s own settings dialogs always use native windows.

If you start Discord normally, use a different installation or lose the renderer connection, the [worker](../native/plugins/compat/layer_motion.hpp) follows window location events and repositions the cached bitmap without waiting for a plugin tick. It uses the client's DPI for layout, drawing and pointer conversion. Before displaying a finished frame, it checks the current client origin again so a slow render cannot move a panel back to its starting location. Pure movement reuses the bitmap. Since v0.1.23 a [shared observer](../native/plugins/compat/layer_follower.hpp) can move per-pixel layers during plugin work. Ordinary windows still use the owner thread. See the [movement measurements](IMPLEMENTATION_STATUS.md#dragging-while-a-plugin-is-busy) for the remaining frame differences. Changing DPI invalidates the cached account row. The [account stack](../native/plugins/compat/account_stack.hpp) reserves the measured height of each earlier plugin. Later panels move when earlier ones resize or disappear. A panel that cannot fit waits for space. Ordinary document panels and standalone notices stack downward in separate groups. Explicit CSS positioning, dialogs and pointer sprites keep their own placement.

A visible plugin can share one native menu observer across its panel, sprite, tooltip, context menu and notifications. A plugin without an account panel checks only popup geometry. It waits for a Windows focus, menu or visibility event when the area is clear. It rechecks changed popup bounds after 32 ms. When two or more popups coexist, it takes up to four follow-up samples while their bounds are stable, then backs off to about 300 ms while a popup stays open. A client that exposes no usable bounds can still draw behind a plugin.

The [menu check](../native/probe/native_menu_test.hpp) compares the worker's actual window region with the menu bounds exposed by Phoenix. An overlapping menu has priority for both drawing and clicks. Closing it restores the full panel. The check reads rectangles and sends hit tests only to the test layer. It never changes a device, adjusts volume or sends a message. The same check requires an independent observer with no account panel to find and release the same rectangle. The Windows fixture opens menus and tooltips without a focus change and checks two simultaneous cutouts. The live check requires the menu to be fully clear and hit-transparent on the first cutout. It allows up to 250 ms for a lingering tooltip to leave, then requires the exact menu-only region before the menu closes.

A plain wheel gesture over an account panel temporarily releases the whole area to Phoenix. The panel keeps its place in the stack and returns when the pointer leaves. The first wheel event is consumed. Further input reaches Phoenix normally. The worker does not replay input. No list timer runs while the panel is visible normally. The gesture is suppressed while dragging, using keyboard controls or interacting with a plugin popup.

The [geometry reader](../native/plugins/compat/account_anchor.hpp) also checks the focused native element in the same accessibility query. A focused link or row must belong to a list or tree that reaches the account column. Only the overlapping slot steps aside. The player returns once focus moves away. An [offscreen provider](../native/probe/account_focus_test.hpp) exercises this path. Live keyboard behavior depends on the client exposing focus for individual rows.

For the optional checks, keep a tall Phoenix window in front, close its menus and leave the pointer outside the player. Use the test app built from the same revision as the ZIP.

~~~powershell
node scripts/check-portable.mjs --phoenix-panel --phoenix-stack --phoenix-list --phoenix-menu
~~~

The stack check uses two independent instances of the same original component. `--phoenix-list` sends a partial wheel delta only to the test layer and uses `WindowFromPoint` to check both the padding and the center. It verifies the same window, bounds and foreground owner after restoration. For `--phoenix-menu`, open **Input Options** or **Output Options** over the player, then close the menu within 25 seconds. Omit the menu check for an unattended run.

**Remaining layout limit.** The account stack reserves space among BetterPhoenix panels only. Phoenix still owns the channel list, stream controls and voice area. A plugin panel can still cover the lower channel list and appear above the whole group during a call. The measured build exposes no resize action for this list or its account container. Full placement between voice and the account row, physical mixed-DPI movement and unsupported popup types remain unverified.

## QuickJS reference-counting rules (the bug that bit us)

The fatal assertion was `JS_REF_COUNT(p) > 0` in `gc_decref_child`
(quickjs-amalgam.c) during `JS_FreeContext`. Root cause: **a value stored into a
QuickJS object without `JS_DupValue`**. The property holds a raw pointer with no
refcount behind it, so the GC's decref pass drives the object to 0 via one path
and then trips over it via the second.

```c
// WRONG — self-reference with no counted ref:
JS_SetPropertyStr(ctx, obj, "port2", obj);

// RIGHT:
JS_SetPropertyStr(ctx, obj, "port2", JS_DupValue(ctx, obj));
```

`JS_SetPropertyStr`/`JS_SetPropertyUint32` CONSUME the value you pass — it does
not dup for you. Every value that will outlive the call site (stored into an
object, an array slot, a prototype, a global) must be `JS_DupValue`d first, or
be a freshly created value with exactly one reference handed over.

Other API notes that cost time:

- `JS_ExecutePendingJob(rt, &ctx)` sets `*pctx = NULL` when the job list is
  empty. Never pass `&i->context` directly — copy to a local first.
- `stop()` must keep its explicit frees (windowListeners, timers, raf, mouse,
  element, style, panel layout, lifecycle, global). Skipping them trips
  `assert(list_empty(&rt->gc_obj_list))` in `JS_FreeRuntime`.
- `JS_TAG_OBJECT == -1`; all refcounted tags are negative.
- Debug prints must go to **stderr** — stdout is buffered and lost when the
  process aborts on an assert.
- `document.body.appendChild` must use the real `bpElementAppendChild`. The old
  no-op stub silently dropped React's host node: spotify "passed" but nothing
  ever mounted (`hosts=0`, `dom-paint visible=0`).

## Native layers

Sprite layers use the first element with an inline background image or position and a locally supplied sheet. The original style controls width, height, offsets, opacity, visibility, background position, size and repeat within the supported subset. A native test moves and resizes a tile on a non-square sheet, hides it and replaces it with an ordinary panel. Multiple simultaneous sheets and arbitrary remote images remain unsupported.

Sprites and unstyled text stay click-through. A connected renderer can draw them in Phoenix. A disconnected client uses separate Windows layers. In v0.1.10 and later, React panels also use CSS layout when they have only inline styles. Adjacent text nodes paint as a single label and full-width inline rows wrap. For documents with stylesheets, the shared renderer handles a subset of CSS variables, selectors, flex rows and columns, spacing, positioning, text and colors. It supports local media cover art, range controls and filled SVG paths using M, L, H, V, C, S and Z commands. Versions 0.1.8 and later also handle elliptical arcs (A), quadratic curves (Q and T), relative commands and even-odd fills. A native pixel test checks that the hands of the original ClockIcon remain visible inside the clock face. Only hit-tested controls receive pointer events. CSS transitions, arbitrary image URLs, full browser layout, keyboard text input and drag gestures outside range inputs remain incomplete. No browser engine ships with the app.

Interactive panel layout is limited to 2,048 nodes, 48 levels and 2,048 pixels of height. A [click-through decoration](LOCAL_PLUGINS.md#plugin-documents-and-animation) can use the larger client area. Oversized panels are hidden when they cannot fit the window. Multiple unpositioned documents reflow when a sibling grows, shrinks or closes. Explicitly positioned panels can overlap. The [live checks](IMPLEMENTATION_STATUS.md) cover Oneko and the [Local clock](LOCAL_PLUGINS.md) fixture.

## Client-owned DirectComposition test

The [Windows probe](../native/probe/composition_test.cpp) owns its entire visual tree. It creates a worker with an anonymous mapping and two events. The worker publishes premultiplied BGRA frames. The test client uploads them to a child visual and places that child above its existing content using the [documented sibling order](https://learn.microsoft.com/en-us/windows/win32/api/dcomp/nf-dcomp-idcompositionvisual-addvisual). Window movement requires no frame publication. The connection test adds the same discovery, frame exchange and input handoff used with Phoenix. It also checks that a [current link outline](IMPLEMENTATION_STATUS.md#current-page-links) stays below plugin panels, even when the outline arrives last.

From a Windows x64 checkout with the [native build prerequisites](GETTING_STARTED.md), run these commands in PowerShell. Use an unused output folder.

```powershell
node scripts/build-native.mjs --desktop --test --out-dir build/native/composition-check
.\build\native\composition-check\composition-test.exe --visible
.\build\native\composition-check\composition-test.exe --connection
```

The build runs the transport test without reading the display. The optional visible check needs an unlocked hardware-accelerated desktop. It briefly displays a 208 × 20 pixel strip near the lower right of the work area. Keep the strip unobstructed. It samples marker positions there after composition flushes and writes only counts and drift. It never starts Discord or saves screen images.

- The [exchange](../native/plugins/compat/frame_exchange.hpp) holds three bounded slots. A single writer owns one, a single reader owns another and the third carries the latest complete frame. Allocate a fresh mapping for every worker. The sender and receiver must use the same byte capacity. A 320 × 156 panel uses 599,296 bytes including metadata.
- The [publisher](../native/plugins/compat/layer_publisher.hpp) uses the existing panel or sprite bitmap and client-relative placement. It clears pixels under native popups, skips unchanged frames, and signals a clear on hide or detach. The original plugin tests opt into this second output via `setFrameOutput`. They check exact player pixels and sprite visibility separately from the marker test.
- The [client visual](../native/plugins/compat/composition_layer.hpp) needs an owning DirectComposition root and its matching graphics device. The host must dispatch frame and process-exit signals to the composition thread, call `consume`, commit changes, and retire the attachment with its client session. A signaled worker process takes priority over a pending repaint.

The `--connection` test verifies that a worker keeps its independent window until the first commit, then transfers hit testing to a window without a backing bitmap. It overlaps a passive notification with the interactive panel and samples both colors after moving only the client. The input check targets the overlap. The connection test also draws a tooltip in a 208 × 180 pixel window, moves it 100 pixels, samples its background color and confirms that the separate tooltip window is cloaked. It stops the renderer, checks the restored fallback, reconnects the same worker and checks removal on exit. Run both visible tests on an unlocked Windows desktop. See the separate [live measurements and limitations](IMPLEMENTATION_STATUS.md#plugin-movement-in-phoenix-20101321).

## Optional D3D11 surface test path

The renderer still has a file-based path for isolated compositor experiments. In a real Phoenix session a text row on this path could remain invisible until a redraw, then persist after disable. The manager no longer enables this output for its JS packages.

Channel (both directions use the shared `--data-dir`, i.e. the workspace's
`.local/native` directory, which the launcher exports as `PHOENIX_THEMES_HOME`):

- Host → DLL: one channel per explicitly configured test surface — `plugin-surface-<id>.bgra` (straight-alpha
  BGRA, top-down) plus `plugin-surface-<id>.json` (`{"w":N,"h":N,"x":N,"y":N,"seq":N}`);
  the default channel is `plugin-surface.*`. Updated when pixels, dimensions or placement change,
  replacing each file individually via `.tmp` + `MoveFileExW`.
  `JsCompatRuntime::publishCompositorSurface()` (called from `tick()`) owns
  this. Probes opt in via `setSurfaceOutputDir()` and `setSurfaceName()`.
- The watcher tracks changes across channels, including removal of the last one. The renderer reuses textures and clips plugin quads to the current composition update. Swapchains use the completed frame before presentation. Clear calls do not draw plugin UI.
- A surface update has no independent proof of visibility. Confirm the intended client, build and window before claiming in-client support.

Pitfalls: `GetBaseDir()` resolves via `PHOENIX_THEMES_HOME` (set by the
launcher to the data dir), NOT the DLL directory — write/read the surface in
the data dir, never beside the DLL. The surface painter rasterizes via GDI
(`DrawTextW` into a compatible DC), so it must run on the host process thread.