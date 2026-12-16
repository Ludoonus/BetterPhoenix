# BetterPhoenix implementation plan

Windows x64 · 12 December 2026 · Based on commit `701810b` and the working changes in the renderer, plugin host and compatibility docs. This is the implementation order. See [current implementation and measured gaps](docs/IMPLEMENTATION_STATUS.md) for progress. The [coverage worklist](docs/COMPATIBILITY_BACKLOG.csv) records the initial inventory.

## What the user should experience

Download a portable release. Open BetterPhoenix. It finds the installed native Discord Phoenix build and offers **Install and open**. Open **User Settings → BetterPhoenix** in Discord. Choose a photo, drag it into position, change the sidebar, paste Quick CSS and see the result in Discord. Add a theme or plugin without rebuilding anything. Turn it off and Discord immediately returns to the previous appearance and behavior. Close the editor. Keep the customization and the performance of the native client.

**The goal is plug-and-play compatibility with the full BetterDiscord and Vencord ecosystems on native Rust Phoenix.** Install the original plugin or theme without editing it, building it by hand or asking its author for a Phoenix version. Preserve its original interface, positioning, styling, interactions, settings and behavior. BetterPhoenix supplies the shared environment the addon expects. The original addon supplies its own UI and logic.

### What counts as compatible

1. Start with pinned, untouched upstream files. Keep their hashes and license. Automatic compilation and shared API translation are allowed. A manual port, per-plugin UI replacement or separate manager page earns no compatibility credit.
2. Load the original entry point through the normal install path. Resolve its dependencies, lifecycle, stores, style imports, component tree, assets and event handlers through shared adapters. A missing capability must be visible in the compatibility report.
3. Compare the same plugin version and settings in the reference client and Phoenix at matching display scale, theme and state. Verify visual placement, layout, fonts, colors, icons, hover, focus, menus and changing state. Test input through the original callbacks, verify the actual effects and repeat after reload, disable and update.
4. Apply the performance and packaging gates below. An independent backend test, successful import or populated component tree is partial evidence. Require the original addon to pass the full user flow in the released app before marking it compatible.

**No web runtime.** Keep the existing Win32 manager and native rendering work. Target the Rust client without requiring a rewrite of the manager in Rust. Do not ship Electron, WebView2, Chromium, a browser process, a hidden browser tab, a local web server, a second full Discord layout tree or a Node runtime. Keep development tooling out of the Windows bundle. QuickJS may execute plugin logic on demand. It must never run on Discord's render thread.

## Decisions that determine the schedule

1. **Prove native control access early.** Drawing an image into a DirectComposition surface establishes a route for pixels. It does not identify a channel row, distinguish two equally colored labels, change text measurement or supply events. M2 must demonstrate those distinctions before we promise CSS layout or arbitrary plugin buttons.
2. **Build one shared interface for themes and plugins.** Both need stable element roles, states, bounds, actions and invalidation. Give each role a versioned identifier independent of Discord class names. Translate legacy selectors and addon calls at the edge.
3. **Count visible behavior.** A loaded bundle, a nonempty file, a window title and a successful draw are useful debugging signals. Promote a feature to verified only after independent checks on an installed build. Recheck after Phoenix changes.
4. **Pay only for enabled features.** A static wallpaper should have no script worker or periodic repaint. A moving cat should update a sprite. A track change should update the player. No whole-window polling, GDI capture loop, per-frame disk traffic or full UI reconstruction.

### Starting point

| Existing asset | Keep | Gap that determines the next work |
| --- | --- | --- |
| [Desktop manager](native/desktop/main.cpp) and [model](native/desktop/core.cpp) | Native UI, image decoding, local persistence, adjacent renderer discovery | Client scan waits for its page, accepts unfinished folders and sorts paths as text. Technical steps obscure whether anything applied. |
| [Renderer](vendor/phoenix-themes/src/d3d_theme_hook.hpp) and [plugin surfaces](vendor/phoenix-themes/src/plugin_surface.hpp) | DirectComposition drawing, wallpaper region mapping and graphics-state isolation | Resize tracking, resource lifetime, dirty-region alignment, color order and proof of actual presentation need repair. No demonstrated semantic layout bridge. |
| [Plugin host](native/plugins/host.cpp) and [JS runtime](native/plugins/compat/js_compat.cpp) | QuickJS-NG, lifecycle, original Oneko assets and differential tests | Rescans and timer callbacks invalidate live references. Plugin UI has synthetic dimensions, incomplete input and repeated bitmap work. A loaded Spotify bundle has no proven control path. |
| [CSS inspection](scripts/validate-theme-css.mjs) and [palette extraction](scripts/extract-theme-palette.mjs) | Fixtures and variable mapping experiments | Brace checks and partial color output cannot establish valid CSS, a valid native theme or visible styling. |
| [Distribution](scripts/lib/release.mjs) and [updater](native/desktop/updates.cpp) | Staged downloads, integrity checks and rollback foundation | Fixed eight-file list omits plugins and notices. Manager lookup under portable data differs from the bundle layout. |

## Runtime design

| Layer | Responsibility | Boundary |
| --- | --- | --- |
| Native manager | Discovery, profiles, theme editing, addon installation, diagnostics, updates | Close the editor independently. Leave only an on-demand worker when a feature needs one. |
| Phoenix adapter | Report the selected build, window, supported roles, properties, events, slots and actions | Validate capabilities per build and session. Unknown builds start with only independently proven operations. Always offer ordinary Discord launch. |
| Style compiler | Resolve imports, parse CSS, map selectors, compute cascade and compile typed styles | Run on load or edit. Cache by source, dependencies, adapter version, scale and user overrides. Publish immutable revisions. |
| Plugin worker | One on-demand QuickJS process per enabled script, with quotas and brokered APIs | Recover from worker exit, attribute repeated faults, disable the offender and restore healthy plugins. Isolate trusted native extensions separately. |
| Compositor | Reuse native drawing and cached textures for wallpaper, bounded effects and plugin-owned UI | Consume the latest complete revision. No parsing, JS, synchronous IPC, network, asset decoding, logging or forced flushes during drawing. |

The adapter returns a capability table for each session. A change carries the session ID, target window, revision, feature ID and asset generation. The result identifies **saved**, **accepted**, **drawn**, **presented**, **rejected** or **unavailable**, with a reason. Discard stale replies. Keep the last known good revision. Never report an unseen change as applied.

Use bounded messages for state and actions, shared memory for larger immutable assets, and explicit ownership and retirement of each generation. Coalesce superseded updates. Pass sprite IDs, positions and source rectangles for animation. Stop sending full BGRA files through the filesystem. Preserve a diagnostic export on request. For interactive surfaces, use native focus, hit testing, keyboard navigation, accessibility and event dispatch. Outside the owned bounds all input continues to Phoenix.

## Implementation sequence

### M0 · Make tests trustworthy and collect the baseline

**First change.** In [build-native.mjs](scripts/build-native.mjs) and [dom_paint_live.cpp](native/probe/dom_paint_live.cpp), use a unique scratch workspace for each probe. Pass the fixture paths separately. Reject the real session directory. Close the runtime normally. Verify that a deliberately stale surface, zero pixels, a mismatched revision and a crashed worker all fail the corresponding check. Run two probes concurrently and prove their outputs cannot collide.

- Record HEAD, working diff fingerprint, toolchain, app version, target build, graphics adapter, scale, refresh rate, fixture hashes and test mode with every run. Preserve the current uncommitted work.
- Separate compile, unit, fake-window, GPU readback, real Phoenix and extracted-release results. Missing prerequisites mean **untested**. Never convert a skipped or failed result to a pass.
- Collect unmodified Phoenix performance on the same machine before changing the renderer. Establish a repeatable test window and locally retained, cropped visual evidence with no user content in the repository.

**Exit** — tests cannot affect an active client. The old false positives fail. A baseline and repeatable comparison procedure exist.

### M1 · Repair rendering and plugin ownership

- In [dcomp_theme_hook.hpp](vendor/phoenix-themes/src/dcomp_theme_hook.hpp), correct the virtual surface Resize dispatch. Slot 5 is SuspendDraw and Resize is slot 8. Test both independently, including unchanged extents on failed resize.
- Share the wallpaper path's D3D11 state preservation. Restore all modified state on every exit. Remove extra references, reuse constant buffers and textures, repair geometry, handle BGRA correctly, and map dirty rectangles through the surface offset. Remove unconditional flushes and per-draw logging. Retire the last channel when a plugin stops. Handle device loss and recovery.
- Separate stable runtime ownership from the discovery list. Reconcile by plugin ID, preserve running JS and native instances across refresh, stop removed instances once, and report actual toggle state. Hold callbacks safely across JS calls, reconcile timers by ID, release cancelled values, isolate message ports and bind lifecycle methods to the plugin object.
- Add deterministic WARP rendering tests with asymmetric pixels, two channels, a partially updated atlas, loss of the final channel and a sentinel draw after plugin rendering. Exercise nested timers, self-cancel, failed start, rescan and 100 enable/disable cycles. Check live resource counts after warm-up.

**Exit** — correct pixels and untouched caller state, no stale surfaces, no sustained resource growth or invalid callback access. Repeat with hardware acceleration.

### M2 · Prove what native Phoenix actually exposes

Run two small experiments on a named installed build. Keep the results separate.

1. **Appearance.** Apply a distinctive wallpaper and change only the selected channel row. Use a second same-colored control as a negative control. Change font size or padding and verify the row reflows, neighboring bounds change correctly and the hit area follows. Check hover, selection, scroll/recycling, restart, resize and two scale factors.
2. **Interaction.** Mount one accessible button beside a verified account-panel location. Activate by mouse and keyboard. Confirm exactly one action, a visible state change, focus return and clean removal. Check a nearby Discord control still works. Repeat after a channel change.

Inspect available native integration points and accessibility metadata. Treat read-only observations as evidence of identity only. A role needs a demonstrated styling or action path before it is advertised. Map each role to its lifetime, state transitions, supported operations and invalidation. Correlate compositor evidence with the intended window, matching surface, revision and image, followed by the relevant composition commit or present. Independently compare the visible result. Avoid capturing private text.

**Decision** — if only pixels are available, continue wallpaper and bounded noninteractive effects, keep the semantic adapter as an explicit open engineering task, and withhold unsupported layout, slot and interaction claims. Do not emulate Discord in a browser, guess controls by fixed screen coordinates or recolor every matching pixel. Record the missing contract by build and revisit with each adapter change.

### M3 · First usable Windows release

[Automatic plugin window selection](docs/LOCAL_PLUGINS.md#verify-changes) works independently of theme status. The [connection checks](docs/IMPLEMENTATION_STATUS.md#connecting-an-open-client) cover automatic selection, a cancelable wait, identity changes, a clean exit in a test process, and cancellation with Phoenix open. Confirm an actual Discord relaunch and verify appearance, movement across monitors and performance.

- Scan at startup and after Discord updates. Prefer the running verified Phoenix build, then a valid saved choice, then the newest compatible numeric version from complete installations. Ignore staging, `.installing`, bootstrap and Electron paths. Test version 9 vs 10, multiple channels, broken installs, access errors and no Phoenix. Expose manual selection under **Advanced**.
- One primary **Connect Phoenix** action. Explain restart when required. Offer retry, **Open Discord normally**, and precise missing-component recovery. No build instructions in a packaged user's error dialog.
- Make appearance the home screen. Offer drag/drop, paste and file picker, thumbnail, pan, zoom, fit/fill, focal point, opacity, dimming, remove, undo and reset. Honor orientation, DPI and image limits. Decode off the UI thread. Replace atomically. Keep the previous image after bad input. Label animated image behavior accurately. Persist across resize, restart and moves of portable data.
- Test every visible control against the actual client. Hide unsupported controls or explain what's missing. Keep a short user-facing status and put the event trace under Advanced. A preview alone cannot satisfy this gate.
- Ship the complete portable path using the release checks below. This first build can ship verified appearance while deeper integration continues.

**Exit** — a clean machine can extract, connect, change a real background, undo, close the manager, reopen and recover without a checkout, terminal or developer tools.

### M4 · Import existing themes and Quick CSS

[Personal colors](docs/GETTING_STARTED.md#change-a-theme-color) preserve the original files and restore individual roles to the current cascade. The native picker and restart checks cover RGB, hex, an incomplete rule and a preset change. [Registered keyword defaults](docs/IMPLEMENTATION_STATUS.md#css-modes-and-palette-coverage) activate supported named style queries in the full midnight stylesheet.

[Watch file](docs/GETTING_STARTED.md#watch-a-css-file) applies local, self-contained Quick CSS on save. The [picker and cancellation tests](docs/IMPLEMENTATION_STATUS.md#editing-css-in-a-separate-app) cover consent, locked files, renames and restart.

[CSS gradient backgrounds](docs/GETTING_STARTED.md#use-a-css-gradient) use the same color stops and radial geometry as plugin panels. Wallpaper changes require a fresh import.

**M4a — source and cascade.** [Local folder import](docs/GETTING_STARTED.md#import-a-theme-folder) now produces an editable offline copy from relative CSS imports. [Linked stylesheets](docs/GETTING_STARTED.md#load-linked-css) support explicit site review and saved offline snapshots. [Theme backgrounds](docs/GETTING_STARTED.md#use-a-theme-background) support one separately approved HTTPS image and offline reuse. Versions 0.1.8 and later resolve relative wallpapers against the local or linked stylesheet that declares them and apply supported CSS size and position values on approval. Mixed local and approved HTTPS imports retain source order and supported media conditions during a folder import. The [theme library](docs/GETTING_STARTED.md#install-and-manage-themes) stacks enabled entries, preserves original bytes and separately refreshes approved downloads. Automatic theme updates remain open. Accept `.theme.css`, plain CSS, folder drops, theme URLs and live Quick CSS. Keep original source, metadata, ordering, enable state and per-profile overrides. Resolve relative assets and imports against their source. Bound cycles, file counts, bytes and decode sizes. Require explicit permission for remote origins, show where assets come from, cache last good copies and support offline use. Use the same compiler for files, URLs and editor changes.

Use a standards-aware CSS parser in a native build or install-time component. Compare candidates on syntax coverage, diagnostics, dependency footprint and startup cost. Retire the brace scanner as a compatibility authority. Implement custom properties, nested fallbacks, inheritance, specificity, source order, important declarations, supported media queries, units and color normalization. Start from a valid default theme. Preserve alpha when the target supports it. Report loss otherwise. Round-trip through the desktop parser. Add partial palettes, shorthand hex, RGB, invalid declarations, comments, imports and cyclic variables to fixtures.

[Original theme checks](docs/IMPLEMENTATION_STATUS.md#unmodified-theme-entry-files) cover [mode selection and palette roles](docs/IMPLEMENTATION_STATUS.md#css-modes-and-palette-coverage) as well as desktop source retention. The bounded native component reader handles a CSS subset. Full grammar coverage, reference comparisons, adapted runs and the remaining palette roles are still open.

**M4b — native styling.** [Text field edges](docs/GETTING_STARTED.md#style-text-fields) and current page outlines follow control bounds, hover and focus through the same layer. They cannot reserve layout space. The [account-area tests](docs/IMPLEMENTATION_STATUS.md#account-area-changes) exercise geometry changes, occlusion and hit testing with a separate Windows process. Verify changes during an actual voice or streaming session and establish a native layout operation before claiming channel-list displacement. [Plugin document queries and styles](docs/VENCORD_COMPAT.md#quick-css-on-plugin-panels) share a selector matcher. The [0.1.22 selector tests](docs/IMPLEMENTATION_STATUS.md#plugin-panel-selectors) cover nested style rules, relative matches, element positions and live BetterDiscord queries. The [original player checks](docs/IMPLEMENTATION_STATUS.md#original-player-and-theme-check) now cover three pinned stylesheets, hover states, exact restoration and isolation from unrelated media events. [Current-page outlines](docs/GETTING_STARTED.md#outline-the-current-page-link) use an accessibility marker on a visible list link. This is a navigation role. Channel identity, switching between channels, a same-colored negative control and text reflow still need live verification. Map known Discord classes, attribute patterns, aliases, relationships and pseudo-states to the roles proved in M2. Start with server rail, channel list, chat, composer, account panel and popovers. Compile by role and state. Extend in order from colors, background images and radius to gradients, typography, spacing, sizing and layout. Require native measurement and hit testing for layout changes. Constrain costly effects and honor reduced motion. Invalidate only affected roles on a state change. If a selector cannot be matched safely, leave it unapplied.

[Pressed controls and shadow layers](docs/VENCORD_COMPAT.md#shadows-and-pressed-controls) cover native plugin panels and menus. The Windows gate exercises cancellation, physical clipping, [unchanged hit regions and exact restoration](docs/IMPLEMENTATION_STATUS.md#pressed-controls-and-shadows). Native list reflow still needs a client layout operation.

**M4c — porting tools.** [Theme details](docs/IMPLEMENTATION_STATUS.md#inspecting-selectors-in-open-panels) now traces plugin rules to the file, source line, selector and properties. A one-time request distinguishes matches, zero matches, skipped rules and unavailable workers. The portable player test verifies an unsaved edit, its effect, selection of the original declaration and exact restoration. Continue with winning-declaration explanations, per-role native matches, missing asset diagnostics and preserving user edits across upstream changes.

The [v0.1.18 inspector](docs/GETTING_STARTED.md#find-the-rule-behind-a-color) covers the eight palette roles, their source declarations, gradient approximations, file or line navigation and bounded skipped-rule diagnostics. Live element match counts, asset provenance and source maps for individual imports still need work.

**Exit** — test self-contained snippets plus pinned versions of [ClearVision](https://betterdiscord.app/theme/ClearVision), [Frosted Glass](https://betterdiscord.app/theme/Frosted%20Glass) and [midnight](https://betterdiscord.app/theme/midnight). Record unmodified and adapted runs separately. Compare defined scenes and states with a reference, including wrong-target controls. Verify keyboard focus, text clipping, resize, light/dark mode, offline launch, bad-edit recovery, theme stacking and removal. A successful parse earns no visual coverage.

### M5 · Custom plugins and Oneko

The [startup comparison](docs/PERFORMANCE.md#first-frame-comparison) covers independent button and sprite processes. Both can paint on startup and hand off after the first confirmed renderer frame. The [log viewer](docs/VENCORD_COMPAT.md#plugin-logging) limits bursts before formatting messages and preserves separate room for warnings and errors.

[Implemented so far](docs/LOCAL_PLUGINS.md) — local scripts, [CommonJS folders](docs/LOCAL_PLUGINS.md#local-modules), [linked plugin activation](docs/LOCAL_PLUGINS.md#linked-plugins), [worker-local events](docs/LOCAL_PLUGINS.md#plugin-events), Vencord source import, search, enable, disable, reload, removal and undo, scoped storage, plugin-defined settings, notices and separate JS workers. The [test record](docs/IMPLEMENTATION_STATUS.md) covers manager recovery and live overlays. Remaining work includes dependency version checks, package updates, permission controls, fuller settings support and broader porting support.

- Install a local package, dropped BetterDiscord `.plugin.js` or supported prebuilt Vencord bundle. Identify format and unsupported dependencies before activation. Build Vencord TS/TSX in developer tooling or provide optional install-time transformation. Keep build tools out of the client. Preserve source, author, license, version, dependencies, API range, settings migrations and declared permissions. No automatic execution of arbitrary package install scripts.
- Provide a searchable manager with enable, disable, reload, uninstall, settings, dependency errors, export, backup and recovery. Persist data by stable ID separately from code. Make native DLLs a clearly identified trusted extension path. A worker alone does not sandbox a DLL.
- Give plugins typed settings, scoped storage, timers, owned subscriptions, logging, notices, assets, pointer events and small native UI primitives. Use a stable registry before module initialization. Limit memory, callback time, queue depth, network and storage. Test runaway loops, repeated exceptions, malformed data, dependency cycles, worker death and manager exit. Start safe mode after repeated failures.
- Replace synthetic DOM success checks with event, layout and rendering checks. Limit compatibility elements to plugin-owned trees. Fix structural mutations, dispatch, listener cleanup and instance state where required by fixture plugins. Implement a shared native primitive once per capability. Avoid maintaining per-plugin facsimiles of all of React and Discord.
- **Oneko first.** Preserve the upstream JS, GIF, provenance and 80-tick comparison. Use passive client-relative pointer coordinates, cached sprite frames and timed updates only when needed. Prove one cat, correct idle and motion states, click-through, DPI transitions, clipping, minimized suspension, no duplicates after rescan and complete cleanup. Test from the extracted ZIP. The [portable test](docs/IMPLEMENTATION_STATUS.md) covers one build at 96 DPI. Check mixed DPI, longer idle and rescan before marking this complete.

**Exit** — pass the [Oneko cases](docs/research/PRIORITY_PLUGINS.md) plus an independently authored addon implementing a setting, notice and cleanup without a special-case host branch. Publish SDK examples, a template, API versions, supported methods and actionable rejection messages.

### M6 · SpotifyControls, SpotifyCrack and sharing

The [Windows playlist check](docs/IMPLEMENTATION_STATUS.md#playlist-controls) exercises the original transport controls on a muted player. Direct Spotify and call scenarios still need verification.

1. **Shared provider.** Model player identity, metadata, artwork, device, transport capabilities, timeline, volume, repeat and shuffle separately. [Local measurements](docs/research/SC_A_FINDINGS.md) found active Spotify audio but no Windows media session. Reprobe on a new build. Treat window titles as approximate metadata. Global media keys cannot establish Spotify-specific control. Test with two media apps open.
2. **[SpotifyControls](https://vencord.dev/plugins/SpotifyControls/).** Route real provider events to the original plugin store. Render the original account-panel component and imported CSS through the shared runtime. Bind play, pause, next, previous, seek, volume, shuffle, repeat, links and device actions only when supported. Use user-authorized provider integration for richer device features. Keep authorization inside the broker. Verify the resulting state at the player and in Phoenix. Test stopped music, no device, unavailable actions, offline and session changes. Add share commands when canonical track links are available.
3. **[SpotifyCrack](https://vencord.dev/plugins/SpotifyCrack/).** Track voice auto-pause, idle activity and Listen Along independently. Establish baseline behavior with the plugin off, then test the relevant conditions with it enabled and off again using consenting test participants and eligible accounts. A short playback sample cannot prove the voice case. Map each supported local behavior to a verified native capability. Keep service eligibility separate. Record unavailable or service-controlled behavior explicitly. A discarded webpack patch cannot count as success.

**Exit** — pass the original-addon requirements above and publish per-action results for the [priority scenarios](docs/research/PRIORITY_PLUGINS.md) with build, provider and observed outcome. Missing support for one action does not invalidate working actions or grant credit for the rest.

The [original date and time picker](docs/VENCORD_COMPAT.md#local-date-and-time-controls) now reaches a disposable draft through shared button, SVG, field, dialog and editor APIs. The next composer test needs a real supported Phoenix draft connection with a specific target and user action.

### M7 · Expand coverage by common capability

The [local import comparison](docs/VENCORD_COMPAT.md#local-vencord-imports) uses all 168 catalog entries. With verified shared modules, each full plugin folder produced the same compiled bytes as the original repository. The standalone check distinguishes framework dependencies from missing neighboring files. Runtime and native interaction coverage remain separate.

[Local discovery and migration](docs/GETTING_STARTED.md#find-your-existing-add-ons) matches existing libraries and enabled Vencord plugin names to reviewed originals. [Settings migration](docs/GETTING_STARTED.md#import-plugin-settings) supports selected BetterDiscord config files and Vencord JSON backups. The original Vencord editor and a BetterDiscord test plugin verified the saved values. The [form benchmark](docs/PERFORMANCE.md#large-plugin-settings-forms) covers repeated selector work in a large editor.

The [switch trials](docs/research/COMMUNITY_COVERAGE.md#test-a-setting) cover 89 disabled editors and 55 running entries. [Canvas rendering](docs/LOCAL_PLUGINS.md#draw-local-images), grouped library settings, shared theme selectors and in-app color inheritance now have native tests. Keep lifecycle, editor, persistence and live feature results separate. The next integration checks need authoritative Phoenix menus and layout slots. Continue to expose unmet dependencies in Discover.

[The installed host](docs/IMPLEMENTATION_STATUS.md#setup-and-discord-user-settings) now places the eight settings pages inside Discord User Settings on a supported Windows layout. [Component lookups](docs/LOCAL_PLUGINS.md#find-shared-components) and [layout observers](docs/LOCAL_PLUGINS.md#watch-a-plugin-document) work on the worker’s own UI. A move between test stages in the [community inventory](docs/research/BETTERDISCORD_RUNTIME.tsv) does not qualify an add-on for end-to-end support.

The [moving account test](docs/PERFORMANCE.md#moving-panels-and-changing-controls) measures original plugin placement while native controls grow and shrink. Physical drag latency, mixed-DPI movement and reserving channel list space in Phoenix remain open.

The [panel connection shortcut](docs/IMPLEMENTATION_STATUS.md#panel-connection-status) helps locate a separate window after an update. The [original player test](docs/IMPLEMENTATION_STATUS.md#original-player-and-theme-check) checks the three metadata rows with local media. The [theme check](docs/GETTING_STARTED.md#original-themes-on-a-plugin) exercises the original switch with imported colors and motion settings.

The [input tests](docs/IMPLEMENTATION_STATUS.md#input-during-script-execution) exercise active JavaScript, independent menu retirement and clicks from the extracted worker. [Account selectors](docs/VENCORD_COMPAT.md#scoped-account-panel-styles) inherit theme variables without changing the source plugin. Physical drag latency, native voice order and channel-list reflow remain open.

The [color name tests](docs/VENCORD_COMPAT.md#theme-variable-names) cover 11 pairs in both directions. The [live player check](docs/IMPLEMENTATION_STATUS.md#player-colors-and-pointer-exit) compares the original panel before and after hover, recoloring and reset. Keep the [process restart and JavaScript runtime checks](docs/PERFORMANCE.md#plugin-lifecycles) separate when evaluating resource use.

The [toast and tooltip checks](docs/IMPLEMENTATION_STATUS.md#passive-notifications-and-tooltips), [connected menu checks](docs/IMPLEMENTATION_STATUS.md#connected-plugin-menus) and [dialog checks](docs/IMPLEMENTATION_STATUS.md#connected-plugin-dialogs) cover shared BetterDiscord and Vencord display paths. The original player menu and an independent nested menu run through the same host. Verify movement during a real voice call and across displays at different scales. Continue tracking list reflow and native voice ordering separately.

The [Vencord catalogue](https://vencord.dev/plugins/) and [pinned research](docs/research/PARITY_CATALOG.md) provide a reproducible starting set. The CSV assigns 168 top-level entries, six core modules and 14 API dependencies to work. The latter 14 are infrastructure and must stay out of plugin completion percentages. Each row links to the inspected revision. The area and milestone are first-pass assignments. The extracted app exercises the original sprite and player. SpotifyCrack still requires an unavailable Discord action.

`entry_signals` records literal patterns in the pinned entry file for patch declarations, webpack imports, Flux, settings, styles, document access, menus or commands. The scan found `patches:` in 130 of 168 top-level entries. Comments, dynamic code and transitive imports can affect this heuristic. Inspect the actual behavior before assigning a port. Empty means no signal detected by this scan.

The [worker results](docs/research/VENCORD_RUNTIME.tsv) measure 168 compilations, 168 loaded entries, 24 ordinary start and stop cycles, 14 local draft cycles, three registrations without a demonstrated menu action, two [keyboard listeners](docs/LOCAL_PLUGINS.md#vencord-keyboard-listeners), one conditional [voice panel](docs/LOCAL_PLUGINS.md#show-call-duration), one conditional [title bar button](docs/LOCAL_PLUGINS.md#use-vencord-toolbox), 29 running settings surfaces and 10 command paths across four plugins. The manager shows these outcomes in the tested catalog. Keep the feature checklist independent of module loading and lifecycle counts.

The [custom settings page check](docs/IMPLEMENTATION_STATUS.md#custom-settings-pages) opens the original StartupTimings page with measured BetterPhoenix events. Discord startup events, shortcut removal and idle behavior remain separate M7g checks.

The [editor and selection checks](docs/IMPLEMENTATION_STATUS.md#native-text-selection) exercise the unmodified CharacterCounter component. The [text action checks](docs/IMPLEMENTATION_STATUS.md#local-text-actions) cover two plugin APIs on one native menu implementation. [Reviewed selection shortcuts](docs/LOCAL_PLUGINS.md#review-selected-text) pass one approved excerpt to a local draft. A second review can replace a fully selected line in the original field. The [live check](docs/IMPLEMENTATION_STATUS.md#text-fields-and-reviewed-selections) covered Phoenix search and a BetterDiscord editor. Native chat composition, live channel ownership and message submission remain open for M7a.

The [inactive editor check](docs/VENCORD_COMPAT.md#configure-without-activating) runs in its own worker. It found controls without a component error for 97 entries, including 79 that failed startup, and partial editors for two. Keep this separate from lifecycle and in-client results. Re-run the same archive after shared API changes. The [React ownership tests](docs/VENCORD_COMPAT.md#betterdiscord-react-utilities) use the real reconciler in the plugin worker. A native Discord control still needs its own verified role and event source.

The [folder importer](docs/LOCAL_PLUGINS.md#bring-your-betterdiscord-folder) copies selections without enabling code or overwriting existing scripts. M7a now has [a shared local command provider](docs/VENCORD_COMPAT.md#local-commands). The original CustomCommands dialog and handlers work with a local draft. [Separate drafts](docs/LOCAL_PLUGINS.md#use-a-local-draft) also exercise four original message plugins and a fifth with user-approved rule data. The next acceptance target is the real Phoenix composer. A manager-only picker and controlled input tests do not satisfy that gate.

| Wave | First shared capability | Representative acceptance case |
| --- | --- | --- |
| M7a | Composer state, context menus, commands and buttons | CharacterCounter tracks multiline composing and edits. TextReplace changes only the intended input. Test keyboard and cancellation. |
| M7b | Recycled message rows, decorators, actions and invalidation | ReplyTimestamp, Quick actions and Translate stay associated with the right message during scrolling and edits. |
| M7c | Persistent order, navigation, DMs and server lists | PinDMs and BetterFolders survive restarts and account changes without altering another profile. |
| M7d | Member, role, badge and presence state | RoleColorEverywhere and PlatformIndicators update on state change and cleanly disappear. |
| M7e | Attachment, image, GIF and embed views | ImageZoom handles scale, keyboard close, cache eviction and focus return. |
| M7f | Voice state, audio events and notification settings | CallTimer ends on disconnect. NotificationVolume restores original behavior on disable. |
| M7g | Native preferences, diagnostics, keybinds and desktop integrations | StartupTimings reports measured events. A disabled shortcut stops intercepting input. |
| M7h | Privacy, retention and permission-sensitive behavior | Check opt-in, local deletion, account isolation and authorized visibility. Distinguish local changes from actions controlled by a service. |
| M7i | Browser, Electron and host-specific features | Implement the shared APIs that original addons call. Record unmet dependencies individually with evidence. |

Within each wave, implement the shared API, test two independently written consumers, then work through every remaining row. Prioritize capabilities unlocking the most additional addons after the requested three. Move a dependency earlier when needed. Preserve behavior and settings across upgrades. Never enable a feature by returning dummy success from a missing API.

#### BetterDiscord and Vencord compatibility contracts

| Source contract | Native implementation and test |
| --- | --- |
| BetterDiscord lifecycle, Plugins, Themes, Data, Utils, Logger | Bound and global APIs with correct receiver, per-addon persistence, list, enable, disable and reload. Run two addons with identical key names. |
| DOM and styles, Components, UI, React, ReactDOM, ReactUtils, Hooks | Route CSS to M4. Translate supported addon-owned components to native controls. Verify mount, input, focus, reactive state and unmount. List unsupported browser internals. |
| Commands, ContextMenu, Vencord slots, settings and events | Typed registries, ordered callbacks, scoped subscriptions and owned cleanup. Verify dependency ordering and hot reload. |
| Net and provider access | Broker explicit allowed origins, sizes, cancellation, timeouts and offline behavior. Test denied operations without exposing account data. |
| Patcher, Webpack, React tree and Discord stores | Map known intentions to a typed native event, action or transform. Support patching addon-owned JS where applicable. Port unsupported Discord-internal patch logic explicitly. |
| Platform features | Theme/plugin browser, local installs, update channels, profiles, import/export, optional sync, keyboard shortcuts, safe mode, ordinary launch and diagnostics. Verify conflict recovery and offline use. |

The [BetterDiscord worklist](docs/BETTERDISCORD_BACKLOG.csv) covers 17 public API surfaces and seven community examples. [Theme and plugin shortcuts](docs/IMPLEMENTATION_STATUS.md#theme-and-plugin-shortcuts) now exercise shared methods from a pinned BetterDiscord plugin. Split each API row into method-level cases during implementation. Use the [BetterDiscord API](https://docs.betterdiscord.app/api/), [theme guide](https://docs.betterdiscord.app/themes/introduction/quick-start), [Vencord extension definitions](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/utils/types.ts) and [local SDK proposal](docs/PLUGIN_PLATFORM.md). BetterDiscord's [plugins](https://betterdiscord.app/plugins) and [themes](https://betterdiscord.app/themes) are changing catalogues. At M0 pin a first community sample with source URL, version, hash, license and scenarios. Include [Translator](https://betterdiscord.app/plugin/Translator), the three named themes, a storage-only plugin, a menu extension, a React UI extension and a module-dependent plugin. Expand by dependency family, usage and user requests each release. Compare against the same versions on a reference client separately from the shipped product.

Count only verified original-addon results toward compatibility. Keep adapted sources and backend experiments outside that numerator. Record partial, blocked, untested, verified or regressed status, exact upstream and Phoenix versions, missing contracts, tested settings, evidence and retest date. Reconcile additions, renames and removals on every catalogue refresh. Track API methods, scenarios and complete addons separately. Publish denominators including untested cases. Never extrapolate a sample to all community addons.

## Performance gates for every milestone

Use the [grouped process sampler](docs/PERFORMANCE.md) for aligned idle readings and five alternating pairs. [Five settings comparisons](docs/PERFORMANCE.md#idle-tray-host) measured the tray host alongside unmodified Phoenix. The combined CPU delta varied from −0.177 to +0.937 percentage points. Static themes, active workers, wakeups and actual display latency still need paired measurements. These engineering targets are provisional. Compare the whole setup with unmodified Phoenix, including manager and workers. Record manager open and closed separately. Report CPU as percentage points of one logical core and memory as total incremental private bytes. Record GPU allocations, working set, handles, wakeups and disk writes alongside them.

| Workload | Initial target above baseline |
| --- | --- |
| Static theme with editor closed | ≤ 25 MiB private memory, ≤ 0.2 percentage points idle CPU, zero steady-state frame writes to disk and zero plugin workers |
| Theme, Oneko and active music panel with editor closed | ≤ 60 MiB private memory and ≤ 1 percentage point CPU with stationary pointer and playback paused |
| Startup and editing | ≤ 150 ms additional median time to usable window. Cached color edit to visible result ≤ 100 ms at p95 |
| Scrolling, typing, animated sprite, active playback | Added p95 frame time ≤ 0.5 ms, p99 ≤ 1 ms, added p95 input-to-display latency ≤ 2 ms. Track missed frames separately |
| Hidden or minimized | Suspend visual work and animation timers. Event-driven media state only. No steady-state surface writes |
| One-hour session and 100 reloads | No monotonic live-object, handle or texture growth. Account for caches and demonstrate eviction |

Alternate five stock and five modified runs on the same build, display, driver, power profile, channel fixture, image size and refresh rate. Separate cold from warm starts. Allow 60 seconds to settle, measure five idle minutes and repeat identical typing, scrolling, resize, animation, voice and media workloads. Record high-refresh and 60 Hz runs where available. Use Windows performance traces, present timing, process counters and targeted input instrumentation. Present latency requires a display observation or calibrated trace. Report uncertainty, failing scenarios and raw local receipts. Do not pass a gate on missing or noisy data. Profile regressions before expanding the feature set.

## Release gates from M3 onward

- Define a versioned inventory shared by build, ZIP, installer, updater, rollback and verification. Include manager, launcher, renderer, updater, workers, approved built-in packages, resources and third-party notices. Resolve bundled addons relative to the app and user addons relative to writable data. Preserve the user's settings, themes, originals, Quick CSS, plugin data and disabled state. Do not overwrite a user package with a matching ID.
- Rehearse the upgrade from the existing eight-file updater. If necessary ship a bridge version the old updater accepts before switching manifest formats. Test altered downloads, interruption, locked binaries, restart, incompatible plugins, rollback and recovery after a Phoenix update. Keep automatic checks, manual checks, opt-out and a clear restart prompt. Verify release origin and integrity. Keep third-party addon updates separate.
- Keep project-owned code and branding Apache-2.0. Review licenses and distribution terms for QuickJS-NG, Oneko, Vencord sources, assets and all shipped dependencies. Preserve required notices and source information. Do not represent vendored work as Apache-licensed by default.
- Verify the actual extracted release on a clean Windows profile, including missing Phoenix, correct build selection, first connection, wallpaper, supported CSS, bundled and custom plugin discovery, disable, uninstall and normal launch. Ensure the runtime process tree and shipped files contain no web engine.
- Generate feature claims from verified results. Update README, installation instructions, compatibility docs, troubleshooting, release notes and rollback instructions. Publish a single precompiled Windows ZIP after the appropriate gates pass. Keep the update manifest inside the ZIP. Verify the download against the GitHub asset digest.

### Execution checklist

1. Preserve the working tree. Run `rtk git status --short --branch`. Check project drive and space before building. Keep scratch work, caches and receipts on the project drive.
2. Start with M0. Run `rtk proxy npm.cmd run check`, `rtk proxy npm.cmd test`, `rtk proxy npm.cmd run docs:check` and `rtk git diff --check`. These do not prove native functionality.
3. After the probe isolation fix, run `rtk proxy npm.cmd run build:desktop` in an isolated project workspace. Verify the receipt requested tests and lists completed checks. Use a separate output when a client has loaded the current renderer.
4. Run `rtk proxy npm.cmd run package:desktop` and `rtk proxy npm.cmd run package:check` against the same tested build. Run the real-client acceptance cases from that archive. Keep fake-window results separate.
5. Record the result of each milestone, open blockers and next failing scenario. Refresh the worklist and compatibility documentation in the same change. Do not push unfinished working changes or tag a build on compile-only evidence.

**First reviewable change** — the isolated probe, its stale-output regression case and a receipt proving real runtime files stayed untouched. **First user-facing release** — automatic connection, reliable wallpaper controls and recovery from the extracted ZIP. **First compatibility proof** — a real CSS rule changing a native control and an independently installed plugin completing its action in that same build.
