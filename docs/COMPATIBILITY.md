# Current support

BetterPhoenix is a **Windows desktop preview**. Its Windows desktop app runs natively with Win32/GDI+ and Windows image/JSON APIs. It has no embedded browser or Node.js runtime dependency. The optional browser studio is development tooling.

## Platform scope

[Watch a local file](GETTING_STARTED.md#watch-a-css-file) while editing Quick CSS in another app. Use [Quick CSS on edit controls](GETTING_STARTED.md#style-text-fields) without granting a plugin any access to their contents. A [separate shortcut](LOCAL_PLUGINS.md#review-selected-text) asks before sharing a selected excerpt with a local draft. The live Discord composer and message history are unavailable.

**Windows app.** Get the portable x64 build for Windows 10 or 11 from [Releases](https://github.com/Ludoonus/BetterPhoenix/releases). Setup selects a Phoenix channel. The background host adds a native button beside Close and hosts the eight settings tabs over the content area. The Discord sidebar stays available. This uses owned Win32 windows and public accessibility landmarks observed on Phoenix 2.0.101321. The controls are external to Discord’s Rust widget tree. If those landmarks change, [use recovery mode](GETTING_STARTED.md#download-and-first-launch).

- **Native renderer:** Windows x64 with an available Phoenix client and compatible D3D11 rendering path.
- **Observed native build:** Phoenix `2.0.101321`; Ember palette observed on its signed-in Friends screen. This does not establish support for every screen or subsequent update.
- **Other platforms:** not implemented. Electron, browser Discord and mobile use different adapters.

## Controls and images

| Feature | Implemented behavior | Scope / remaining gap |
| --- | --- | --- |
| Desktop controls | Native presets, [hex and RGB editing](GETTING_STARTED.md#change-a-theme-color), name, rounding, image picker, drop, paste, undo, opacity, save/export and client discovery | Plugin settings depend on the controls exposed by the addon. [Supported settings](LOCAL_PLUGINS.md#change-plugin-settings) |
| Eight palette colors | Per-color sources, reversible custom choices and shared plugin variables | The picker sets opaque colors. [CSS supports transparency](GETTING_STARTED.md#panel-and-border-transparency). Phoenix can group elements that share a color or geometry. |
| Local wallpaper | Full desktop WIC decode; normalized PNG; source-name/dimension metadata; preview | Fit, Fill, drag, Ctrl + arrows and 100–400% zoom. Placement travels in the native configuration. |
| [Gradient backgrounds](GETTING_STARTED.md#use-a-css-gradient) | Render a linear or radial gradient to a local PNG. Plugin panels use their own live styles. | Single layer with [supported sizes and color stops](VENCORD_COMPAT.md#panel-gradients). |
| [Theme wallpaper](GETTING_STARTED.md#use-a-theme-background) | Import a supported image from Quick CSS for offline use | Linked stylesheets and remote images require separate approval. Some CSS layouts cannot be reproduced. |
| [Pressed controls](GETTING_STARTED.md#show-a-pressed-button) | Plugin buttons and menu items respond to the primary pointer. Outer and inset shadows preserve click areas. | [Panel limits](VENCORD_COMPAT.md#shadows-and-pressed-controls) apply. Phoenix controls retain their own styles. |
| [Plugin notices](VENCORD_COMPAT.md#notices) | Text, buttons, dismissal and timeouts in a native panel | Standalone notices stack down from the top. Explicitly positioned content can still overlap them. |
| [Toast messages](VENCORD_COMPAT.md#toast-messages) | Separate plugins share the top and bottom edges and reclaim space on exit. | Messages that cannot fit stay hidden while their timeout runs. Entry and exit animations are unavailable. |
| Background opacity | 0–1 inclusive, including explicit zero | Visual coverage across all client surfaces is incomplete |
| Panel opacity | Uniform configured alpha cap on matched panels; 0–1 inclusive | Intrinsically translucent quads retain their lower alpha; full-window structural backdrop stays transparent over wallpaper |
| Corner scale | 0–2 inclusive | Scales eligible existing radii; does not round square/excluded large-radius elements |
| Image replacement | Decode/resource preparation keeps the prior valid image on failure; image-only changes are watched and failed files can be retried | Native media/crop/DPI visual matrix remains incomplete |
| Transparency | Desktop normalization and renderer compositing honor image alpha | Full color-profile management remains planned |
| [Wallpaper effects](GETTING_STARTED.md#wallpaper-filters) | Import CSS color adjustments, opacity and blur into a saved PNG | One supported filter chain applies to the image. Live per-panel backdrop blur is unavailable. |
| Density, text size and the studio blur control | Retained in shared documents for development preview | Not exposed as native desktop controls |

Desktop imports accept a source up to **20 MiB / 32 megapixels**, apply supported EXIF orientation and normalize to PNG with a longest edge of at most **4096 pixels**. Available Windows WIC codecs determine input formats. Animated sources use their first frame. Invalid replacements preserve the prior selection and cannot be saved/exported as new valid assets.

The optional development studio retains a legacy signature-based upload route. It does not provide the desktop's full decoding contract. Historical defects and acceptance work are recorded in the [editor audit](research/CURRENT_EDITOR_GAPS.md) and [native audit](research/CURRENT_NATIVE_GAPS.md); those documents describe the baseline, not a claim that every finding remains open.

## Native feedback

Saving writes a unique revision into the renderer configuration. An atomic live status file includes session/PID/process-creation identity, heartbeat, revision, resource stage and effective settings/scope. The desktop checks process identity and heartbeat freshness. It reports when the renderer loads the current revision. A DirectComposition surface update alone cannot prove a visible change. See [live test results](IMPLEMENTATION_STATUS.md). Test, minimized and occluded presentations do not acknowledge a new revision.

A stale status file or historical screenshot cannot establish a live connection. A current presentation receipt establishes that stage of the renderer pipeline; it does not prove every visual element matches its intended role. Multi-surface screenshots and behavior checks remain necessary.

## Plugins

The [shared form controls](LOCAL_PLUGINS.md#configure-a-disabled-plugin) can display original HTML template content, text areas and lists. [Short sounds](LOCAL_PLUGINS.md#play-local-sounds) require an active worker and a local WAV or MP3 source. [Generated labels](GETTING_STARTED.md#style-a-plugin-label) work on plugin elements. Native Discord widgets still require a corresponding Phoenix surface or palette role.

[Original toolbar menus](LOCAL_PLUGINS.md#use-vencord-toolbox) can change the state of installed themes, Quick CSS and supported settings on other enabled Vencord plugins. The current title bar check needs English labels and one unoccupied button position. See [the Windows test](IMPLEMENTATION_STATUS.md#native-title-bar) for coverage and limits.

BetterPhoenix runs one QuickJS worker per enabled JS package and exposes [a subset of the BetterDiscord API](LOCAL_PLUGINS.md). [Automatic plugin windows](GETTING_STARTED.md#start-a-plugin) can use a visible installed Phoenix client without connecting the theme renderer. Oneko is embedded in the manager. Test coverage includes startup, timers, rescan, shutdown and isolated surface rendering. [Oneko followed the pointer](IMPLEMENTATION_STATUS.md) on Phoenix 2.0.101321 at 96 DPI. Other builds and scales need independent confirmation. [SpotifyControls](VENCORD_COMPAT.md) rendered above the account controls on that build with a silent test player. The overlay can cover the sidebar. Real Spotify playback and exact visual parity remain unverified. SpotifyCrack requires unsupported Webpack patches.

[Themes](GETTING_STARTED.md#install-and-manage-themes) and Quick CSS share eight native palette slots and a [separate subset for plugin panels](VENCORD_COMPAT.md#quick-css-on-plugin-panels). See [setup](GETTING_STARTED.md) for supported input and [the implementation plan](../PLAN.md) for remaining work.

[Toggle Your Stuff](LOCAL_PLUGINS.md#switch-themes-and-plugins-with-a-shortcut) uses the shared library and plugin registry. Its original settings form and shortcut handler ran against a live Phoenix window. The selected plugin receives shortcuts from the focused BetterPhoenix list. v0.1.40 adds optional per-file approval for specific shortcuts while Phoenix has focus. The [Vencord listener check](LOCAL_PLUGINS.md#vencord-keyboard-listeners) verifies Ctrl+Comma in the original WebKeybinds worker. Browser tab shortcuts and DevTools remain unavailable. The live test checks Windows registration and release on a disposable profile. Controlled windows test focus changes and key conflicts. System-wide shortcuts and arbitrary HTML remain unsupported.

The [voice panel](LOCAL_PLUGINS.md#show-call-duration) accepts an original Vencord child component or a BetterDiscord patch on the status link. [Tests with an independent Windows provider](IMPLEMENTATION_STATUS.md#voice-panel-checks) cover the two original timers. A live call, channel switches and other languages remain unverified.

The [Windows compiler report](research/PARITY_CATALOG.md#windows-compiler-check) records 168 successful compilations in the current source. Versions 0.1.12 through 0.1.14 compiled 167. The v0.1.11 release compiled 148 and v0.1.10 compiled 135. Runtime and visual support vary by plugin. The inventory covers 168 top-level Vencord plugins, six core plugins and 14 internal API modules. See the [priority specifications](research/PRIORITY_PLUGINS.md) and [SDK design](PLUGIN_PLATFORM.md).

## Interpreting checks

| Evidence | What it establishes |
| --- | --- |
| JavaScript/shared fixtures | The tested document contracts and file/API flows |
| Native model/image tests | Windows JSON/WIC validation, EXIF/resize, persistence, portable assets and status consumers |
| Native window smoke | The actual manager's tested controls, save flow, image import and failure retention |
| Renderer unit modes | CSS/config/alpha and image resource contracts in the tested cases |
| Launcher dry-run | Selected executable/DLL/data files meet the checked requirements |
| Current presented receipt | A matching revision reached a successful visible native frame |
| Native screenshot/behavior check | The observed appearance/action on that specific client build and screen |

Build and test evidence is retained in the project-local build receipt and logs. M0 remains open until the broader visual and image UX acceptance set passes.
