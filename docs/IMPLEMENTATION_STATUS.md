# Windows implementation status

The goal is plug-and-play support for original BetterDiscord and Vencord addons on native Phoenix. Only unchanged addons that meet the [compatibility requirements](../PLAN.md#what-counts-as-compatible) count as supported. The [plan](../PLAN.md) defines the milestones. The [Vencord inventory](COMPATIBILITY_BACKLOG.csv) and [BetterDiscord inventory](BETTERDISCORD_BACKLOG.csv) are worklists.

## Setup and Discord User Settings

Version 0.1.44 separates setup from everyday customization. Setup locates a complete Phoenix build, remembers the channel and offers repair and removal. The tray host places a **BetterPhoenix** button beside **Close** in Discord User Settings. A native Windows pane covers the settings content while leaving the Discord sidebar available. The button becomes **Back to Discord** while the pane is open. [Setup and recovery](GETTING_STARTED.md#download-and-first-launch) cover an absent button, a running Discord client and an unsupported layout.

The host reads public accessibility landmarks on a background thread. The button and pane are owned Windows controls outside the Rust widget tree. The host withdraws them when the dialog goes away. A future Phoenix layout may require a new adapter. There is no browser engine in this workflow.

On native Windows Phoenix 2.0.101321, the desktop check used a separate portable profile. It found the running client, opened all eight pages, saved and reloaded a theme name and Quick CSS, returned to Discord settings and checked dismissal when the user switched to Discord Appearance or closed Settings. Installer checks covered rescan, cancellation, registration, repair and removal. See [window movement and host cost](PERFORMANCE.md#discord-user-settings).

Version 0.1.45 adds an optional **Discord with BetterPhoenix** Start menu entry. Tests created an actual Shell link in an isolated directory and read it back with the Windows Shell. They verified the target and arguments, repair, removal and preservation of a conflicting file, another copy’s link and user-edited arguments. The attached settings pane now shares the compiled panel colors. A separate test checks text and button contrast on 160 mixed palettes.

Version 0.1.46 adds keyboard page switching, [local fonts](GETTING_STARTED.md#use-an-installed-font) and file or folder review from [Discover](GETTING_STARTED.md#browse-add-ons). On Phoenix 2.0.101321, a separate test plugin received exactly two [navigation callbacks](LOCAL_PLUGINS.md#navigation-events) on Home → Discover → Home. This check did not switch channels within a server.

Version 0.1.47 adds [preference imports](GETTING_STARTED.md#import-plugin-settings) and a separate Quick CSS preview for Vencord backups. A test plugin read back the reviewed value through `BdApi.Data` after activation. The original Vencord TextReplace editor showed the imported rule after a fresh launch while disabled. These checks use test data. The extracted Windows build found Phoenix 2.0.101321 without relaunching it. When Discord was in the background, opening User Settings alone did not show the entry. Reopening the test host while Settings was visible attached all eight pages. The saved Quick CSS survived another restart. Foreground activation and physical drag latency remain unverified in this run. See the [large form measurements](PERFORMANCE.md#large-plugin-settings-forms).

Version 0.1.48 listens for window-open notifications on the selected Phoenix window, then verifies the dialog controls and geometry. On Stable 2.0.101321 at 96 DPI, the first background opening showed the entry while both processes stayed running. All eight pages fit the 1,144 × 787 px content area. **Back to Discord** hid the pane and closing User Settings removed the entry. This used a fresh portable profile and the Windows accessibility action on the settings button. See the [five paired idle measurements](PERFORMANCE.md#idle-tray-host) for the earlier tray build.

## Shared plugin and theme coverage

### Server choices in plugin settings

In the development build after v0.1.56, 91 of the 221 pinned BetterDiscord scripts opened a settings window with controls before activation. The [full run](research/BETTERDISCORD_RUNTIME.tsv) added StartUpPage and MoreDoubleClicks. KeywordPing also opened its panel after startup. None of these gains changed the count of successful plugin lifecycles or [saved switches](research/COMMUNITY_COVERAGE.md#test-a-setting).

An isolated Windows test opened the original StartUpPage dropdown with the keyboard, changed **Friends** to **Quests** through its accessible option and verified **Quests** in a fresh worker. Live startup navigation remains unverified. MoreDoubleClicks still needs a connection on startup. KeywordPing still needs initialization to open its settings.

The [worker tests](../tests/server-stores.test.mjs) supply ordered guilds and bounded emoji records. A picker can read an empty list and display an availability notice when these data are absent. The worker still reports a disconnected account. Counts and membership require a connection. The [native tests](../native/plugins/compat/bd_settings_tests.hpp) cover missing choices, a failed settings callback, a worker-local shortcut layer, dismissal and saved selection. Neither test reads the signed-in user's server list.

### Server order and folders

Vencord's `@webpack/common` and BetterDiscord's `BdApi.Webpack.getStore("SortedGuildStore")` share the same store. The worker reads ordered folders, standalone servers and expanded folder IDs from a supplied snapshot. A later layout can regroup servers without mutating an older view. Logout or a new account removes the old view. Tests reject duplicate membership and invalid colors, and confirm that expanding a folder leaves the server order intact.

These interfaces cover reads in the worker. Importing BetterFolders still requires native sidebar placement, live folder data and working folder actions. The test snapshots do not establish those behaviors.

### Recovered styles and plugin menus

The [repository CSS test](../scripts/check-repository-css.mjs) covers 11 files from five original theme revisions. It matches unchanged entry bytes, uses the same approved hosts and cache as the app, and checks the native CSS output. The original-site measurements in [community coverage](research/COMMUNITY_COVERAGE.md) remain separate.

| Original theme | Verified files | Palette colors | Panel selectors retained |
| --- | ---: | ---: | ---: |
| Spectra | 4 | 7 | 560 |
| NieR: Automata – YoRHa Menu UI | 4 | 7 | 93, limited |
| MinimalImprovement with borders | 1 | 0 | 27, limited |
| MinimalImprovement without borders | 1 | 0 | 26, limited |
| Unity | 1 | 6 | 429 |

These are translation results. They do not establish visual parity. The focused run omitted unrelated sites. The Spectra Windows UI test also canceled the initial import request, approved the GitHub copies, declined three more sites, saved the result and reopened it offline. The entry file stayed unchanged.

After building the desktop tests, run `npm run community:styles -- --fetch` to populate the source cache from the pinned URLs. Run `npm run community:styles` to replay offline. Add `--live 296` for the opt-in Spectra desktop check. It contacts only the GitHub raw file host for the linked CSS.

The [Vencord test](../native/plugins/compat/composer_tests.hpp) opens and dismisses the original selection menu on a multiline Unicode draft. The [BetterDiscord test](../native/plugins/compat/bd_library_menu_tests.hpp) uses keyboard navigation and captures the original plugin’s search URL locally. Both use the native text range and the plugin’s registered callbacks. Nothing is sent or searched automatically.

DateViewer and MemberCount resolve the shared utility module. They still fail while evaluating Discord member-list selectors. Neither counts as started.

The native [mode comparison](GETTING_STARTED.md#choose-a-theme-mode) opened inside Phoenix 2.0.101321 at 96 DPI. Using an isolated profile, the check compared four eight-color palettes, previewed Light, returned to Quick CSS and closed the pane. Its bounds matched the detected settings area. The [mode matrix](research/COMMUNITY_MODES.tsv) records a separate compiler check with the pinned community styles.

Version 0.1.49 adds **Find** inside the Windows settings pane. On Phoenix 2.0.101321 at 96 DPI, a fresh profile showed the eight pages, narrowed the results for CSS, handled a search with no matches and opened Quick CSS within the detected bounds. This check used Windows controls attached to the settings area. It did not add a row to Discord’s Rust sidebar.

In the v0.1.51 development build, **Find** also searched a local index of 221 BetterDiscord plugins, 112 themes and 168 Vencord entries. On native Phoenix 2.0.101321 at 96 DPI, the Win32 pane returned four matches for **status**, one for **radial-status** and one for **vc copy user urls**. The host returned to Discord and closed. A separate test opened the selected folder from the verified offline archive, checked the original name and confirmed that no worker started. The BetterDiscord tests exercised renamed, missing and type-changed catalog entries locally.

In v0.1.53 the **Find** list includes actions advertised by running plugins. The desktop test opened a local command list from another page, entered arguments, invoked the selected command once and confirmed that disabling the plugin removed the search result. A separate check covers setup without settings or plugin workers.

In v0.1.54, [local Vencord imports](GETTING_STARTED.md#import-custom-vencord-plugins) share Discover’s review with BetterDiscord scripts. The [Windows test](../native/desktop/ui_tests.cpp) covered a standalone TSX file with a Unicode name, an original package, local helpers and CSS, a TypeScript error, duplicate names, cancellation, replacement of two files after review and a second launch. Only the reviewed bytes were installed and no worker started. An additional extracted-app check used the unchanged CopyUserURLs entry. It rejected a modified Vencord cache, recovered with a verified copy, preserved an exclusion and kept the originally reviewed BetterDiscord script even after its source changed. See the [complete package comparison](VENCORD_COMPAT.md#local-vencord-imports).

The [migration tests](GETTING_STARTED.md#find-your-existing-add-ons) used separate Windows profiles with generated settings. They verified cancellation, a missing file, a second scan, a Quick CSS preview and a saved edit. The original Vencord archive matched a plugin whose exported name differs from its folder, excluded an unknown name and installed two selected originals disabled. Changing the backup after review did not change what was installed. A second review skipped both installed plugins.

The [BetterDiscord worker results](research/BETTERDISCORD_RUNTIME.tsv) separate 221 original plugins by observed behavior. Of 70 ordinary start and stop cycles, six sources mention a library. Another 15 registered and released a draft command. Six changed a native menu and one changed typed text in the sample draft. Eight registered with no observed action. Seventeen waited for a dependency or event, 47 failed during evaluation, 69 during startup and three during shutdown.

On main after v0.1.56, AutoScroll creates its closed shadow root and completes startup and shutdown. Its [settings switch](research/BETTERDISCORD_SETTINGS.tsv) persisted both while disabled and while running. Scrolling a live Phoenix conversation with the middle mouse button remains unverified. TranscribeVoiceNotes got past the missing cancellation method and still failed during startup. The [worker API notes](LOCAL_PLUGINS.md#isolated-widget-styles-and-cancellation) describe the supported boundaries.

The BDFDB adapter supports local text fields, previews and [selection actions](LOCAL_PLUGINS.md#actions-on-a-selection). Separate interaction checks created an alias in ChatAliases, previewed a case-sensitive substitution and checked sentence capitalization with WriteUppercase. They also captured a search request before it left the worker, then saved a note, read it in a fresh worker and removed it. These tests used synthetic text and IDs. SpellCheck registered a draft without a demonstrated correction.

The disabled editor check found native controls in 59 ordinary editors and 30 library-backed editors. Each worker presented an accessible target beyond Close and dismissed the dialog. Of the 55 [running switch trials](research/COMMUNITY_COVERAGE.md#test-a-setting), 15 lacked tested controls while off. Two of those saved a switch when running.

The shared Canvas 2D implementation draws local bitmaps, pixels and text. With two local test events, the original pinned MusicTheme plugin generated a green palette and a blue palette from different images. Four native palette slots changed, and stopping the plugin removed its style. This exercises the plugin and color translation with fixture data. It does not test real Spotify presence, artwork downloads or live account events.

The worker supports grouped and keyed module queries, shared event listeners, local menu patches and read-only server snapshots. Original server-list add-ons drew their controls, reacted to local updates and reconnected in an isolated fixture. Live guild data and message history remain unavailable. The [Vencord results](research/VENCORD_RUNTIME.tsv) and [theme checks](research/COMMUNITY_COVERAGE.md) track separate capabilities.

## Editing CSS in a separate app

The [file watcher](../native/desktop/css_watch.hpp) uses one Windows directory notification for the selected file’s parent folder. It listens while the manager is running, filters by filename, and opens the file on a worker after saves settle. Opening the picker alone grants no access. The [native tests](../native/desktop/core_tests.cpp) check atomic replacement, sibling files, folder changes, stale callbacks, invalid text and 100 cancellation cycles.

Run `npm run package:check -- --live-watch-css` on an interactive Windows desktop after packaging. The [picker test](../native/desktop/css_watch_tests.inc) uses a disposable profile. It declines and then accepts the named file, exercises a writer lock and a broken edit, and checks that a manual edit wins. Restarting must keep the last saved CSS and leave watching off.

## Text fields and reviewed selections

On Phoenix 2.0.101321 at 96 DPI, [the portable test](../scripts/check-portable.mjs) checked a visible edit control and the current page link at the same time. It sampled the border and interior, checked that pointer input still reached Phoenix and verified removal. The [field reader](../native/desktop/navigation_fields.hpp) requests [cached control properties](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationclient/nf-uiautomationclient-iuiautomationelement-getcachedpropertyvalueex) for visible [edit controls](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-supporteditcontroltype). It does not request their values for styling. This verifies decoration at existing bounds. Changing Phoenix layout and reserving space for plugin panels remain open.

A separate [test window](../native/desktop/selection_tests.hpp) supplied the selection for a [packaged draft worker](../native/plugins/compat/selection_worker_tests.hpp). The test opened the original CharacterCounter draft with only the reviewed text. It covered line breaks and rejected password fields. With Phoenix visible, the manager tested shortcut approval, refusal and removal for both plugin families without reading the user’s text. The same worker offered one changed draft for review after an explicit action and exposed the draft again after restart, before opening Plugins.

On Windows with Phoenix 2.0.101321 at 96 DPI, a separate clean profile loaded the [pinned BetterDiscord source](research/community-sources.json) for WriteUpperCase (ID 111) unchanged. Starting with an empty search field, the test selected `ab` and reviewed the selection. In the plugin editor it supplied `xy` and pressed Tab. The second native confirmation showed `Xy`. Both confirmations took focus. After approval the test read `Xy` in the original Phoenix field, used its Clear button, checked it was empty and closed the temporary manager. The check used no chat text and sent no message. Chat composition and behavior in other fields remain unverified.

To repeat the checks, leave the Friends page and its search box visible. Run these commands from a built and packaged checkout. Use the [pinned plugin sources](#local-text-actions) and leave the desktop idle while the tests operate disposable profiles.

~~~powershell
npm run package:check -- --live-text-fields
npm run package:check -- --live-plugins --inspect-runtime --vencord-zip .\Vencord.zip --bd-selection .\ADifferentSearch.plugin.js
~~~

## Native title bar

On Phoenix 2.0.101321 at 96 DPI the [original toolbar](LOCAL_PLUGINS.md#use-vencord-toolbox) occupied a 24 × 24 px gap just left of Inbox. The [reader](../native/plugins/compat/titlebar_anchor.hpp) checks the visible caption controls and rejects duplicate labels, occupied space and inconsistent bounds. The [geometry cases](../native/plugins/compat/titlebar_tests.hpp) cover 100%, 125%, 150% and 200% scaling. Only the 100% case has been observed on this real client.

The [Windows app test](../native/desktop/toolbar_tests.inc) imported four original entries disabled from the pinned ZIP, then enabled each in its own worker. It checked the final item in a 32-theme library, independent Quick CSS state, preserved editor text, the native theme and Quick CSS pages, and unchanged source files. The original menu changed SpotifyControls’ Hover Controls switch, GifProviderSwitcher’s provider choice and FixSpotifyEmbeds’ numeric setting. The test reopened each owner’s editor to read the value. The switch survived a manager restart. This measures settings and placement. It does not test the web GIF picker or embed playback.

In a separate test a drag from 10 to 50 changed the preview. Capture loss restored the first frame byte for byte and left the original setting at 10. A second drag saved 50 on release, then a right arrow saved 51 after the pointer left. The [input tests](../tests/panel-motion.test.mjs) also replace the selected control and check that its successor does not receive an arrow meant for it.

The [notification test](../native/plugins/compat/notification_tests.hpp) opened the original log with 16 local entries, changed pages, opened preferences, canceled a clear request and then confirmed it. It checked the empty state and dismissal. The log and preferences belong to the worker that opened them.

## Pressed controls and shadows

The [panel tests](../native/plugins/compat/panel_shadow_tests.hpp) check premultiplied alpha, outer and inset paint order, a rounded corner, parent clipping, group opacity, viewport spread, work limits and a reset to the original frame. A point in a visible ring still hits the control below it. The test compares straight edges with a discrete Gaussian at 12 blur sizes and limits the absolute difference in coverage to 0.001.

The [input tests](../native/plugins/compat/panel_press_tests.hpp) hold a real Windows capture while a React button is replaced at identical coordinates. Neither callback runs on release. One subsequent click invokes the new callback once. A BetterDiscord menu item returns to its original color after losing capture and leaves its action unused. The [original player test](../native/plugins/compat/spotify_js_live_tests.cpp) checks the play button’s ring, unchanged icon and neighboring pixels, and exact frame restoration. The [settings test](../native/plugins/compat/vencord_settings_tests.hpp) toggles a switch through its control, its label and the keyboard. Both pointer targets share one tab stop.

On Phoenix 2.0.101321 at 96 DPI, the [extracted app test](../native/probe/music_tests.cpp) applied the [Quick CSS example](GETTING_STARTED.md#show-a-pressed-button) to the original component. A held press changed the mint ring to an amber inset. Cancelling the press restored all 317 × 156 pixels and left the muted local player paused at the same position. The [portable check](../scripts/check-portable.mjs) retains all nine frames with `--phoenix-panel --capture-panel`.

## Deferred plugin lookups

The [registry tests](../tests/server-stores.test.mjs) exercise live aliases, optional exports that throw, a provider that returns data during subscription, a failed subscription, aborts during initial search and teardown with a pending request. They check both the component and menu callbacks on patch and unpatch.

The [Windows manager test](../native/desktop/ui_tests.cpp) enables a disposable BetterDiscord plugin with two unresolved requests. It checks the accessible list row and details, cancels both requests through the plugin’s command and checks the status again. The list keeps the search, selection and active worker. No Discord data is needed.

## Local text actions

[ReplaceGoogleSearch and ADifferentSearch](LOCAL_PLUGINS.md#search-selected-text) both ran from unchanged source. Each add-on supplies its own labels, changes the menu and chooses the destination. The [shared menu renderer](../native/plugins/compat/vencord/menu-root.jsx) draws the results and restores focus on dismissal. These actions are available only in a worker’s own draft.

In a Windows test with a visible native client, the manager enabled each installed plugin, opened its draft, selected sample text, opened a menu with the keyboard and right mouse button and verified the selection after Escape. Disabling a plugin with its second menu open removed the menu, field and worker. The test verified the original bytes before and after.

Separate [Vencord](../native/plugins/compat/composer_tests.hpp) and [BetterDiscord](../native/plugins/compat/bd_selection_tests.hpp) checks captured requests at the desktop boundary. They verified the original callbacks without opening a browser. The BetterDiscord test also checked 100 openings, the number of live patches, cleanup, an explicit preset retry and two manual settings across a restart. No plugin received a Discord message, account or channel.

To repeat the original add-on checks, build and package BetterPhoenix, save [the reviewed script](https://github.com/AceLikesGhosts/bd-plugins/blob/73bfba8eb578c8b0ed9fdcd90156f8a555380e63/dist/ADifferentSearch/ADifferentSearch.plugin.js) and use the [tested Vencord ZIP](LOCAL_PLUGINS.md#browse-vencord).

```powershell
npm run package:check -- --vencord-zip .\Vencord.zip --inspect-runtime --vencord-files --bd-selection .\ADifferentSearch.plugin.js
```

The runner requires SHA-256 `80665e525e3c6921b27b479174ac64f029a7ddd711f04c964aef53589d6ef2e8` for the script. For the window and focus checks, open a single supported Phoenix client and add `--live-plugins`. Leave the desktop idle while the test operates the disposable manager.

## Voice panel checks

[CallTimer](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/callTimer) ran from the pinned Vencord archive and as a standalone source folder. [CallTimeCounter](https://github.com/KingGamingYT/CallTimeCounter/blob/204b6a3dbec25d227c0f47f13cb85be9c8612ff1/CallTimeCounter.plugin.js) ran through the BetterDiscord importer. Both plugins render their own elapsed time. The native host supplies the [connection signal and shared layout](VENCORD_COMPAT.md#placement-in-phoenix).

The [Windows test](../native/plugins/compat/voice_status_tests.hpp) uses an independent process with an accessible account group. It changes the leave control, checks actual text and pixels, confirms disconnection and rejoin, and exercises stop and same-turn replacement. A third test runs both timers with the original SpotifyControls, checks movement, resize and removal, and saves [the resulting frame](../assets/screenshots/voice-stack.png). No live Discord call or remote player is involved. Native voice controls and the channel list keep their original Phoenix layout.

After a Windows build and package, provide the [tested archive](LOCAL_PLUGINS.md#browse-vencord) and the original `CallTimeCounter.plugin.js` file. The runner checks both inputs before executing them.

```powershell
npm run package:check -- --vencord-zip .\Vencord.zip --inspect-runtime --vencord-files --check-visuals --bd-voice .\CallTimeCounter.plugin.js
```

## Panel clipping and accessibility

An offscreen test placed a button across the right and bottom of its container. Before the [overflow fix](VENCORD_COMPAT.md#keep-content-inside-a-plugin-panel), all three sample pixels showed the button and all three clicks reached it. With clipping enabled, the two points outside the container showed the control beneath and clicked that control. A visible portion of a cropped slider returned 45 at the expected point on a 0–100 track. [Repeat these checks](../native/plugins/compat/panel_clip_tests.hpp) with the normal Windows test build.

The [worker shutdown test](PERFORMANCE.md#worker-accessibility-cleanup) also checks the lifetime of the controls exposed to screen readers. The tests cover plugin content only. [Native layout limitations](VENCORD_COMPAT.md#placement-in-phoenix) still apply.

## Keyboard listeners and delayed menus

The [original listener test](../native/plugins/compat/vencord_shortcut_tests.hpp) installs the pinned WebKeybinds source through the ordinary ZIP importer. It sends approved and unapproved chords to the packaged worker. Only Ctrl+Comma produces a settings request, exactly once. The test disables the plugin and repeats after restart. A separate desktop test verifies the confirmation, refusal, saved file digest and removal.

The native action uses [Windows UI Automation on a separate thread](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-threading). The worker can request only the top-level settings page during a permitted keypress. The manager checks the original foreground window and process again before invoking a single enabled, visible `user-panel-settings` button. The request expires after 750 ms. An [isolated provider](../native/desktop/foreground_shortcut_tests.hpp) tests successful invocation, duplicates, cancellation, wrong process, disabled and hidden controls, and a missing [Invoke pattern](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationclient/nf-uiautomationclient-iuiautomationinvokepattern-invoke). Phoenix 2.0.101321 exposed the button and its pattern. Physical activation in a signed-in client remains unverified.

The [menu regression](../native/probe/account_focus_test.hpp) deliberately stalls a native popup lookup for 1.8 seconds. A fresh account-row measurement now reaches the renderer before that search finishes. If the group, viewport or scale changes, a full layout update is still required. The two-second expiry uses the time of the verified measurement.

## Keyboard, wallpaper and high-resolution checks

The [shortcut permission](LOCAL_PLUGINS.md#switch-themes-and-plugins-with-a-shortcut) is specific to a key, plugin identifier and SHA-256 digest of the installed BetterDiscord file or compiled Vencord source graph. The manager compares the installed file with the worker’s evaluated bytes. Selecting a key alone grants nothing. The default confirmation is **No**. [Windows hotkey registration](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey) follows the selected foreground Phoenix window. The worker receives only the requested shortcut. Registration ends on focus loss, removal or shutdown.

The live check uses an unmodified plugin in a separate portable profile. It verifies refusal, source replacement, approval, restart and F24 ownership while Phoenix has focus. It checks release when the permission is removed. Two controlled windows exercise conflict handling, foreground changes, stale messages and teardown. The original theme switcher receives F8 and F9 through the focused manager test. This coverage does not establish physical key delivery across every keyboard layout.

Two SQLite connections reproduce a last settings write overlapping a plugin switch. The manager waits during schema access as well as writer acquisition. The native suite checks recovery from an exclusive lock and a reserved writer, along with rollback on a rejected group change. Startup feedback and queued shortcuts are held until commit.

The [wallpaper filter compiler](../native/desktop/wallpaper_filters.hpp) applies supported CSS operations to the imported image in source order. Color matrices follow [Filter Effects Level 1](https://www.w3.org/TR/filter-effects-1/). The test suite covers approval, original file identity, the saved PNG, restart and removal. The glyph renderer handles passive text decorations up to 4096 pixels per edge and 8,847,360 pixels total. Tests cover 2560 × 1440, 3840 × 2160, 2160 × 3840, an over-limit surface, return to a supported size and unchanged-frame suppression. These are render-target checks. Physical multi-monitor DPI transitions require a separate test.

## What works in the current checkout

- The Win32 manager detects completed native installations and prefers a running client. Advanced selection remains available. No browser runtime is bundled.
- The [local theme loader](../native/desktop/theme_source.hpp) resolves nested CSS imports in source order. The desktop test previews a folder, checks the saved native accent, breaks a referenced file and verifies that the last good CSS survives restart and can be cleared. The command-line compiler checks [Dusk](../examples/Dusk/Dusk.theme.css) against all eight palette slots. The [linked CSS loader](../native/desktop/linked_css.hpp) resolves approved HTTPS styles separately in the Windows manager. Version 0.1.6 preserves screen and color-scheme conditions in local imports and approved linked snapshots. Other conditional imports stay inactive.
- Appearance and Quick CSS produce one native palette. The editor and developer tools use the same compiler. Eight color slots, root variables, aliases and nested RGB, HSL, OKLab and OKLCH channel references are available. The desktop test checks the generated accent color and reopens the original CSS. The original player test compares the entire rendered frame for equivalent hex, RGB, OKLab and OKLCH overrides. The BetterDiscord test checks translucent HSL, OKLab, OKLCH, a nested fallback, a cycle and restoration after removing the style. [Plugin panels and menus](VENCORD_COMPAT.md#quick-css-on-plugin-panels) accept a separate subset of selectors and declarations. Arbitrary Phoenix selectors and layout changes to Discord remain unsupported.
- The Background page accepts files and pasted images. It normalizes images on a worker and can undo the last replacement or removal. Fill, Fit, drag, keyboard nudging and 100–400% zoom use the same placement math as the renderer. Old themes default to centered Fill.
- Oneko ships inside the manager, including its license. User packages take precedence over bundled IDs. Use **Plugins → Add plugin...** for a [single-file script](LOCAL_PLUGINS.md) or a [folder package](LOCAL_PLUGINS.md#try-a-folder). Each enabled script uses a separate worker. Only install trusted packages. Native DLLs share the manager process.
- [Reactive hooks](VENCORD_COMPAT.md#reactive-hooks) cover local store updates, per-key data and explicit redraw. [FocusTimer](LOCAL_PLUGINS.md#try-a-live-react-panel) is a development example. It carries no upstream plugin compatibility credit.
- [Module discovery](VENCORD_COMPAT.md#module-discovery) covers local dispatcher, React and renderer exports, including lazy Vencord and keyed BetterDiscord lookups. The [media store](VENCORD_COMPAT.md#media-store-and-share-commands) reads Windows media events. Internal Discord stores and general Webpack patching remain open.
- [BetterDiscord method patches](VENCORD_COMPAT.md#betterdiscord-method-patches) cover worker-local JavaScript functions. The fixture exercises chained callbacks on an owned prototype and the local dispatcher. Native Discord methods remain unavailable.
- The [event tests](VENCORD_COMPAT.md#check-event-delivery-from-the-portable-zip) cover declared Vencord handlers and BetterDiscord dispatcher lookup against the same Windows media session. They establish the dispatcher and media source only.
- Isolated tests exercise overlapping independent probes, stale output rejection, JS timers and lifecycle, package reloads, GPU readback, file transactions, native desktop controls and updater rollback. A green run establishes those behaviors only.

### Notification placement

Two independent plugin documents displayed simultaneous top and bottom toasts. The [native test](../native/plugins/compat/toast_tests.hpp) reads the passive window rectangles and the published frame bounds. At 800 × 600, four stacks fit with a 10 pixel gap between workers. At 800 × 280, the newest top stack yielded to the existing bottom rows. Expanding the client restored the same stack. Increasing the first worker’s toast height from 56 to 72 pixels moved the second one. Closing the first worker let the second return to both original edges. A window move produced no extra frame upload. These are test-owned windows.

### Enabled plugin colors

Two [native tests](../native/plugins/compat/vencord_settings_tests.hpp) use the unmodified ClientTheme entry from the pinned Vencord ZIP. The first cancels one choice and saves another while the plugin stays disabled. Its worker publishes no active colors. The second starts the plugin with that saved value and edits the original picker again while the same worker stays alive. The [theme compiler](../native/desktop/theme_compiler.cpp) produced these results on Windows at 96 DPI.

| Color | Saved choice | After editing the enabled plugin |
| --- | --- | --- |
| Server rail | `#121813` | `#16100F` |
| Sidebar | `#172019` | `#1E1514` |
| Chat | `#1B251D` | `#231918` |
| Cards | `#1D2920` | `#271B1A` |
| Text | `#D3E0D6` | `#DFD1CF` |
| Muted text | `#83A68B` | `#A8817C` |

The accent and border stayed unchanged. A [separate portable test](../native/desktop/ui_tests.cpp) starts the imported plugin beside a BetterDiscord script. It reads the same temporary values as the renderer. Quick CSS and personal overrides win, a mode preview leaves the applied color alone, disabling each worker restores its underlying colors and a different workspace sees no plugin colors. Updating the plugin layer leaves saved theme, Quick CSS, native CSS and configuration bytes unchanged.

The [manager screenshot](../assets/screenshots/plugin-colors.png) shows the first saved choice with a personal rail and Quick CSS text. These checks cover the original callback, native editor, compiler and cross-process color delivery. They do not measure when a physical display shows the result or establish a pixel match across every Discord surface.

### Inspecting selectors in open panels

**Quick CSS → Details** and **Themes → Details** request a one-time count from each running script worker. The [worker exchange](../native/plugins/panel_inspection.hpp) is separate from the settings, command and log requests. Each reply identifies a particular request and compiled stylesheet. It contains one bounded count per selector and no element names, field contents or plugin text. The manager checks the revision, length and every count before adding a panel to the report. It stops waiting after one second. A missing or stale reply never becomes evidence of zero matches.

The [native selector test](../native/plugins/compat/bd_package_tests.cpp) opened three buttons in a separate BetterDiscord worker. A 1,024-selector stylesheet returned 1,023 zeros followed by a three. The same test rejected a stale request and applied a burst of Quick CSS changes on the original window. [Manager tests](../native/desktop/core_tests.cpp) cover matched rules after 1,023 unrelated entries, nested selectors, inactive conditions, aggregation, malformed replies and file order. The list keeps matches first and displays at most 48 selector rows.

A Windows x64 [portable test](../native/desktop/ui_tests.cpp) loaded the original SpotifyControls plugin on Phoenix 2.0.101321 with two muted test players. One rule resized the existing player. **Details** showed one matching element and zero for the other selector. **Go to line** selected the declaration on line 3 without editing the source. Clearing the preview restored the original bounds on the same worker and window. Playback on the second test player continued.

These are matches in mounted plugin documents. The count does not guarantee a declaration won the cascade, made visible pixels or changed native Discord layout. [Read a report](GETTING_STARTED.md#check-plugin-selectors).

### Plugin panel selectors

In v0.1.22, the native [original player test](../native/plugins/compat/spotify_js_live_tests.cpp) applies nested CSS to an unmodified slider. It requires at least 360 mint pixels in the track sample and zero after substituting a nonmatching input type or disabling the container query. The [BetterDiscord fixture](../native/plugins/compat/bd_package_tests.cpp) checks live queries. [Try the slider rule](GETTING_STARTED.md#style-a-plugin-slider).

The same three local stylesheets compiled with `theme-compiler.exe --panel` produced the following counts. These measure preserved selectors. A rule can still target an element Phoenix does not expose.

| Stylesheet | v0.1.21 | v0.1.22 | Compiled bytes in v0.1.22 |
| --- | ---: | ---: | ---: |
| ClearVision main | 843 | 844 | 66,115 |
| Frosted Glass | 465 | 480 | 40,724 |
| Midnight | 137 | 146 | 9,091 |

A Windows QuickJS probe measured one indexed matching pass over 64 five-element panels and 640 rules, changing one class each pass. After 40 warmups, 200 passes took 0.182 ms median for `.panel > .row > .active` and 0.370 ms for `.panel:has(> .row > .active)` (p95 0.190 and 0.388 ms). A separate 480-row miss for `.row:has(~ .absent)` took 1.302 ms median with sibling results shared within the pass. These timings exclude layout, painting and window movement.

### Settings without activation

In v0.1.20, [Configure](LOCAL_PLUGINS.md#configure-a-disabled-plugin) opens an installed plugin’s own editor over the desktop manager. The [process test](../native/plugins/compat/bd_config_tests.hpp) records the entire lifecycle across two workers. Only evaluation and settings ran. Neither commands nor shortcuts were exposed. Windows desktop tests check that declining starts no worker, a TextReplace rule survives a fresh process, and the BetterDiscord demo switch changes without running its startup changelog. They compare the imported files before and after.

The [inactive editor check](VENCORD_COMPAT.md#configure-without-activating) opened **97 editors with controls** and two partial editors from the pinned Vencord archive. Of the 97, **79 failed the independent startup check**. CustomRPC and FakeProfileThemes still have incomplete settings.

The [original settings tests](../native/plugins/compat/vencord_settings_tests.hpp) select both colors in FakeProfileThemes. They check Cancel, Save and the original copy handler using a private clipboard substitute. CustomRPC displays its local presence toggle and profile selector. Neither plugin starts. The tests also check that the slider handle reaches both ends, and that switching away from EditUsers and back returns keyboard focus to the selected tab.

In v0.1.30, the original EditUsers editor imports and exports a generated avatar and banner backup. The test confirms the same JSON after a fresh worker opens, including after failed replacements. The original ShikiCodeblocks preview shows 13 numbered rows. A native regression check caught truncated glyphs even when all the original text nodes were present. Both [settings checks](VENCORD_COMPAT.md#local-files-and-code-previews) run without a live Discord connection. The user context menu and message highlighter remain unavailable.

- TextReplace received native drag events. Its own code handled cancellation, reordering and storage. The tests compare the order after reopening and run the rule against local text. Live messages are outside this check.
- ConsoleJanitor persisted a nested checkbox after label activation. SendTimestamps rendered six examples through the shared parser. The [original picker](VENCORD_COMPAT.md#local-date-and-time-controls) now also opens from the original toolbar button, accepts a native edit and inserts its selected format into an isolated local draft. Live message composition remains disconnected.
- The [BetterDiscord React utilities](VENCORD_COMPAT.md#betterdiscord-react-utilities) resolve ownership and target updates inside a worker. Unrelated components keep their state.

On 13 December 2026 the extracted Windows x64 v0.1.21 candidate passed the original player, Oneko, settings, local command and theme shortcut checks on Phoenix 2.0.101321 at 96 DPI. The [color and voice settings checks](LOCAL_PLUGINS.md#try-the-original-color-and-voice-editors) used the original Vencord components. The picker discarded a draft and saved a new color across restart. The voice list used installed Windows voices without playing audio. Neither check establishes live Discord account access.

The extracted v0.1.21 candidate passed 102 portable checks on Phoenix 2.0.101321 at 96 DPI. Across 100 fresh JavaScript runtimes in one test process, startup took 31.77 ms median and 38.83 ms p95. Opening settings took 21.23 ms median and 25.08 ms p95. The initial and final counts matched at 155 handles, seven USER objects and three GDI objects. Private memory after cleanup went from 6.15 to 6.21 MiB with a peak of 6.21 MiB. This measures the test process, excluding Discord.

In a separate 20 s sample, the disconnected manager peaked at 2.66 MiB private memory and an 18.34 MiB working set. Windows recorded no CPU time or bytes written in that interval. This excludes the client and workers. Upgrade rehearsals from v0.1.20 and v0.1.4 both restarted with all eight hashes verified. The recent upgrade preserved 17 profile items, including plugin data.

![Original SendTimestamps examples in the Windows settings worker](../assets/screenshots/time-examples.png)

### Plugin animation timing

In a Windows native panel test, a 400 ms BetterDiscord animation received four callbacks and painted four frames when it used only the 100 ms idle timer. With the shared 16 ms timer, two runs each delivered 19 callbacks and 18 changed frames. Both runs checked a custom timing curve, cancellation before and during playback, no animation callbacks while hidden, and a return to the slower idle cadence. The test counts worker updates. Display refresh timing requires a separate measurement. See [scripted animations and observer limits](VENCORD_COMPAT.md#betterdiscord-markup).

### Local commands and folder import

In v0.1.19, [the command registry](VENCORD_COMPAT.md#local-commands) is available to Vencord and BetterDiscord workers. **Browse Vencord → Commands found** filters the pinned archive by observed registrations. A running plugin exposes its current list through **Commands**. The native form takes names, options and choices from the worker. Execution calls the original plugin.

The [Windows tests](../native/desktop/ui_tests.cpp) use the untouched CustomCommands entry from the repository ZIP. The plugin opens its own create dialog over Phoenix, registers a new command, expands the typed argument and default value and deletes the command without a reload. The result stays in BetterPhoenix. Discord channel context, autocomplete and message delivery are unverified. Registration by the other three plugins is tracked separately from functional success.

The [folder importer](LOCAL_PLUGINS.md#bring-your-betterdiscord-folder) reads local scripts and styles on a background thread. The reviewed bytes survive changes to the originals. Tests cover mixed drops, Explorer file lists, cancellation, duplicate IDs, a conflicting file created after review, disabled plugin state, preserved Quick CSS and a saved, disabled theme surviving restart. Enabling or styling arbitrary add-ons still depends on the APIs they call.

The extracted v0.1.19 Windows x64 candidate passed the live editor, command registration, draft and deletion checks on Phoenix 2.0.101321 at 96 DPI. Both a fresh ZIP import and an installed v0.1.18 script passed. The previous script's SHA-256 stayed unchanged. The [native editor frame](../assets/screenshots/custom-commands-editor.png) comes from the render test. The [draft](../assets/screenshots/local-commands.png) comes from the extracted app. An existing v0.1.16 player also opened its cached settings. The published v0.1.18 and v0.1.4 managers upgraded to the candidate and restarted in disposable profiles.

Across 100 fresh SpotifyControls runtimes in one test process after five warmups, startup took 28.01 ms median and 31.23 ms p95. The settings panel took 15.66 ms median and 21.20 ms p95. After cleanup, process handles remained at 155, USER objects at 7 and GDI objects at 3. Private bytes rose from 7.23 MiB to 13.80 MiB with a peak of 13.95 MiB. This measures worker setup and cleanup, excluding the running client, compositor and any long-session behavior.

### Results before installation

**v0.1.18** adds [offline results in Browse Vencord](LOCAL_PLUGINS.md#browse-vencord) and a [theme report](GETTING_STARTED.md#find-the-rule-behind-a-color). The catalog is generated from the measured inventory of the verified archive and is read only by the manager. It does not change installation or plugin code. The importer now resolves more shared modules, including lazy utilities, enum exports and circular API imports. Loading improved from 153 to 167 entries. At that release, WebPWA still needed a document address to evaluate. The [current tests](#original-vencord-settings) separate module evaluation from startup.

The theme report is built on demand using the compiler’s own cascade. It tracks the source of a winning declaration and up to 48 skipped items. The [model tests](../native/desktop/core_tests.cpp) cover importance, imported sheets, ordering, disabling, invalid syntax and sampled gradients. The [Windows tests](../native/desktop/ui_tests.cpp) select an imported theme and jump to a wrapped Unicode declaration without altering Quick CSS.

The extracted Windows x64 candidate passed the original Vencord settings, BetterDiscord settings, theme shortcut, Oneko and account-row alignment checks on Phoenix 2.0.101321 at 96 DPI. The original player paused, sought and resumed an owned silent Windows media session. An unchanged v0.1.16 import opened its cached settings. The published v0.1.17 ZIP and v0.1.4 legacy updaters both restarted the candidate in disposable profiles. The ZIP check retained 17 data files and verified all eight installed hashes and the plugin settings.

Across 100 fresh JavaScript runtimes in one test process, startup took 27.97 ms median and 31.24 ms p95. Panel preparation took 16.49 ms median and 21.05 ms p95. All 155 process handles, seven USER objects and three GDI objects stayed constant at the sampling points. Private memory fluctuated and ended at its sampled peak of 14.21 MiB, up from a 6.91 MiB baseline. This run measures repeated settings workers. It excludes the rest of the client.

Over 20.02 s with the manager open and disconnected, the sampled manager used 2.74 MiB of private memory, an 18.35 MiB working set and 15.63 ms of CPU time. The process wrote zero bytes during that interval.

The published [v0.1.18 ZIP](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.18) passed an independent update from the published v0.1.17 manager. All eight installed files matched the downloaded ZIP, 17 user files survived, and the previous Vencord setting and BetterDiscord plugin data were verified after restart.

### Original Vencord settings

**v0.1.17** adds [Open in Phoenix](LOCAL_PLUGINS.md#vencord-settings-in-phoenix) for enabled Vencord plugins. The player exposes its own three switches. Existing imports can request the shared UI from a verified cache. The [native tests](../native/plugins/compat/vencord_settings_tests.hpp) cover fresh and cached controls, tampering, disabled fields, checkbox and selection callbacks, multiline edits, numeric ranges, large integers, slider steps and reloading.

The [runtime inventory](research/VENCORD_RUNTIME.tsv) uses the [same source snapshot](VENCORD_COMPAT.md#check-the-isolated-runtime-inventory) as the compiler check. Each entry runs alone, without a Discord account, media session, live service providers or plugin dependencies supplied by another worker.

| Test | Result | What it measures |
| --- | ---: | --- |
| Compile source | 168 / 168 | The original entry and its resolved modules passed the importer. |
| Evaluate entry | 168 / 168 | The worker loaded the module. |
| Ordinary start and stop | 24 / 168 | The worker completed its lifecycle without registering a local draft, keyboard listener, voice panel or title bar button. |
| Key listener | 2 / 168 | WebKeybinds and F8Break registered and removed listeners. F8Break needs browser DevTools. |
| Local draft | 14 / 168 | Additional entries with a local action or editor and a clean shutdown. |
| Menu registration only | 3 / 168 | The worker registered a listener. The reference examples produced no additional enabled item. |
| Voice panel | 1 / 168 | CallTimer registered a [conditional panel](#voice-panel-checks) and shut down. |
| Title bar | 1 / 168 | VencordToolbox registered a [conditional button](#native-title-bar). |
| Settings available | 29 / 168 | Ten draft entries, two entries with a menu registration and 17 other running entries offered settings. |
| Commands available | 4 / 168 | Four workers registered ten local command paths. |
| Configure before activation | 97 / 168 | The isolated editor rendered controls. Two more editors rendered partially. |

The image menu test opened both the original submenu on selected text and the action for a whole link. It captured the encoded search URL and verified that the original Square Lens preference survived a fresh worker. These checks cover menu actions and storage. They do not cover zooming a live Discord image.

The [draft walkthrough](LOCAL_PLUGINS.md#use-a-local-draft) covers CharacterCounter, CopyEmojiMarkdown, CopyUserURLs, EditUsers, ImageZoom, PreviewMessage, ReplaceGoogleSearch, ReverseImageSearch, ReviewDB, SendTimestamps, SilentMessageToggle, TextReplace, Unindent and ViewRaw. In a separate profile with a verified rules file, ClearURLs removed a tracking parameter while preserving a second parameter and the original input. Its offline start remains blocked.

The [reference menu checks](../native/plugins/compat/composer_tests.hpp) exercise both original copy plugins. Keyboard selection and Enter produced the expected copy request for two forms of a user mention and both static and animated custom emoji. The test captured the requested string in memory. It also opened the menu from a whole draft, dismissed it with Esc and checked that plain text hid the button. Separate BetterDiscord tests exercised selection, pointer and keyboard menus, including server and channel references. These checks apply to the local editor only.

The same tests saved a display name in EditUsers and opened ViewRaw for a user, server, channel and role. The captured JSON contained only the supplied ID and optional username. For ReviewDB the test opened and dismissed the plugin’s menu on two references. It made no requests and provides no evidence of network review support. The worker report counts an enabled menu item separately from these interaction tests. The **Menu registered** filter covers listeners with no additional enabled item for the examples.

On December 15 the Windows manager imported PreviewMessage from the pinned repository. One click on **Open draft** brought up the worker’s form on Phoenix. The original eye button displayed a response to sample text. The test closed and reopened the form, then disabled the worker with the form open. A separate pixel check verified both lines of a multiline reply. A stale callback could not write to a new dialog. Unindent’s original callbacks produced the same corrected code block for a proposed message and a proposed edit. Its Discord display patches remain unavailable. None of these tests read a conversation or submitted text to Discord.

The [BetterDiscord visual checks](LOCAL_PLUGINS.md#plugin-documents-and-animation) use independently supplied, byte-preserved scripts. They verify visible pixels and cleanup. The [performance report](PERFORMANCE.md#animated-plugin-documents) covers the same decoration on an offscreen test client.

The native worker now supplies a read-only document address. The original WebPWA entry evaluates, then fails at startup because a required subscription is unavailable. A local worker has no browser navigation or web app installation service.

These checks do not establish that a plugin can affect Discord. An entry may register a callback for an event that Phoenix never delivers. Conversely, a working plugin can need a provider unavailable in this isolated test. The manager never runs this inventory when it opens the catalog.

The Windows x64 v0.1.17 candidate opened the original SpotifyControls settings on Phoenix 2.0.101321 at 96 DPI from both a new ZIP import and an installation created by v0.1.16. The UI test changed a switch, verified the manager reflected it, restored the value and compared the installed script bytes. The same run opened the original BetterDiscord Demo Plugin settings. A separate player test paused, sought and resumed a silent Windows media session. These tests do not establish Spotify account playback or exact visual parity.

The [100-worker test](VENCORD_COMPAT.md#check-the-isolated-runtime-inventory) measured 27.73 ms median and 41.13 ms p95 from worker creation to startup, then 16.78 ms median and 21.07 ms p95 to prepare the original settings panel. After each teardown, Windows reported 155 handles, seven USER objects and three GDI objects. Test-process private memory was 7.08 MiB after warmup, peaked at 14.41 MiB and ended at 13.62 MiB. The result covers one local run. It excludes live playback, display composition and the manager. A longer memory comparison remains open.

The published [v0.1.17 ZIP](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.17) also passed 100 JavaScript runtime restarts in one test process. Startup p95 was 34.18 ms and panel preparation p95 was 20.62 ms. Handle, USER and GDI counts ended at their starting values. The published v0.1.16 manager used the default update channel to install it. All eight updated files matched the ZIP, 17 data files survived, and an earlier import opened settings without rewriting its source.

In an offscreen worker, the original [TextReplace](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/textReplace) editor saved a rule and previewed the result. [CustomCommands](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/customCommands) displayed a nested form, rejected a reserved argument, created and invoked a local command, restored it after restart and removed it. Neither test sends a message. A live composer, activity filters, account settings and arbitrary Discord patches remain unavailable.

![TextReplace rule editor and local preview rendered by the native worker](../assets/screenshots/vencord-rule-preview.png)

### Original plugin browser

**v0.1.16** adds [Browse Vencord](LOCAL_PLUGINS.md#browse-vencord). The native [source reader](../native/desktop/plugin_repository.hpp) checks the length and SHA-256 of the complete pinned repository before indexing it. An explicit visit reads names and descriptions from original source literals. It never runs a module to build the list. The checked archive stays in memory until you leave the picker.

The [Windows tests](../native/desktop/repository_tests.inc) verify all 168 descriptions, reject changed bytes, cancel a fetch, replace a damaged cache, and reopen without a second network call. The separate live download test opens GitHub’s repository ZIP from a clean portable profile. It checks a description query, ranked matches, keyboard navigation, cancel, restart and a disabled install. The resulting SpotifyControls module matched the manual import byte for byte. These tests cover the installer. Actual activation depends on each plugin's APIs.

### Preview while a plugin saves themes

In eight fresh profiles, the original Toggle Your Stuff plugin switched a test theme on, off and on again with an unrelated unsaved edit. Across 24 observations, the median time to the manager’s selected layer state was 31 ms, the 95th percentile was 32 ms and the maximum was 46 ms. The test polls at 15 ms intervals. Reading back the intended saved selection took up to 516 ms on this machine. Only the first two switches in each profile are persisted. The separate outline check verifies the selected Phoenix link and its neighbor, with no display timing claim.

In each profile a locked destination showed the pending preview and then restored the previous layer and unchanged file. Four additional runs delivered a second shortcut during the first save and checked the final selection on disk. The manager serializes writes and skips superseded intermediate selections. It still flushes the changed files and handles rollback.

### Asynchronous plugins and local workers

The Windows importer compiles all 168 pinned entries. The original Shiki entry reaches its external resource request and rolls back when that resource is unavailable. The [worker tests](VENCORD_COMPAT.md#dedicated-workers-and-async-startup) cover local IPC separately. An isolated development run completed 100 create, reply and shutdown cycles in 969 ms. The process held 166 Windows handles before and after. This measures the local test process only.

### BetterDiscord startup

The [single-file worker](LOCAL_PLUGINS.md#betterdiscord-entry-points) resolves constructor, factory, static and default exports. The [native tests](../native/plugins/compat/bd_export_tests.hpp) exercise metadata, module scope, instance identity, activation failures and teardown. The optional published-plugin check covers a local reply action only. The live Phoenix reply target remains unavailable.

### User settings

The Windows [compiler report](research/VENCORD_IMPORT.tsv) records **168 of 168** original entries compiling in v0.1.15, up from 167 in v0.1.12 through v0.1.14. The [worker module](VENCORD_COMPAT.md#dedicated-workers-and-async-startup) lets ShikiCodeblocks compile. Its startup test reaches the unsupported download and verifies rollback. The count measures compilation only. MusicRichPresence and DevCompanion now compile from the original repository ZIP. The desktop test installs MusicRichPresence disabled and checks its source metadata. Neither entry has a verified live integration. Version 0.1.11 compiled 148 entries. Loading the [original settings API](VENCORD_COMPAT.md#user-settings) adds AutoDNDWhilePlaying, BetterRoleContext, CustomRPC, IgnoreActivities, PermissionsViewer and UserMessagesPronouns. The Windows test exercises AutoDNDWhilePlaying with local events. Live account settings and game events are still unavailable.

### Imports from other plugins

[Repository imports](VENCORD_COMPAT.md#imports-from-other-plugins) add MentionAvatars, MessageClickActions, QuickReply, RoleColorEverywhere, TypingIndicator, TypingTweaks and WhoReacted. Their native message, shortcut and Webpack integrations remain incomplete.

The [component probe](../scripts/lib/vencord-component-probe.mjs) imports the original ImageFilename, FixImagesQuality and NoBlockedMessages definitions by their repository paths. It checks the image helpers, a setting rename, isolated preferences and module identity in one worker. The [manager check](../native/desktop/ui_tests.cpp) also exercises two plugins that cannot activate without client events.

### Server list extensions

Version 0.1.10 compiled **135 of 168** Vencord entries. The two additions are [ServerListIndicators and ReadAllNotificationsButton](VENCORD_COMPAT.md#server-list-extensions). Both still need a live Phoenix data connection. The desktop picker test checks that each stays disabled with an explanation. In an isolated worker the original components react to local store events and the button emits a local read action. The test does not connect to a Discord account.

### Plugin notices

The extracted source build displayed a [BetterDiscord toast](VENCORD_COMPAT.md#toast-messages) on Phoenix 2.0.101321 at 96 DPI after the test worker's notice was dismissed. The test checked its bottom-center position, click-through window flags, expiry and worker cleanup. A separate isolated test invokes ViewRaw's original empty-message action. The shared renderer now handles the SVG arcs and even-odd fills in Vencord's ClockIcon.

Version 0.1.8 loads Vencord's [in-app notification code and stylesheet](VENCORD_COMPAT.md#in-app-notifications) from the original ZIP. In a local test window, RelationshipNotifier's unchanged helper displayed a notification, its click callback ran and the next queued item appeared. This test does not supply Discord relationship or session events.

The extracted Windows app displayed a BetterDiscord test notice on Phoenix 2.0.101321 at 96 DPI. The test checked client-relative placement, sent a click to the worker-owned button and confirmed that the notice disappeared while the worker stayed running. Separate offscreen tests verified the original [Vencord notice queue and CustomIdle callback](VENCORD_COMPAT.md#notices). Exact appearance, other DPI settings and automatic Discord idle events remain open.

### Plugin dialogs

The [native dialog check](VENCORD_COMPAT.md#plugin-dialogs) showed a BetterDiscord confirmation over Phoenix 2.0.101321 at 96 DPI. A notice opened a centered React dialog, a click invoked the plugin's confirmation callback, and the dialog and backdrop disappeared. The desktop probe sent input only to its own worker. Isolated tests covered 150% scaling, sibling panels, nested React state, focus return, scrolling, dismissal, shutdown and the original Vencord modal utility.

[ViewRaw's original action](VENCORD_COMPAT.md#example-from-the-original-viewraw-plugin) rendered the synthetic message, its JSON and both copy buttons. The test captured the plugin's outgoing text in memory. Live Discord message menus are still unavailable.

### Native text selection

The [shared text selection path](VENCORD_COMPAT.md#text-selection-and-editor-components) runs in plugin-owned text fields. Windows handles selection and the worker delivers the latest range on the next input frame. The [BetterDiscord settings test](../native/plugins/compat/bd_settings_tests.hpp) verifies event coalescing, a collapsed range, UTF-16 emoji after a newline, cancellation and listener removal. No change callback runs for selection alone.

On December 14, the original CharacterCounter displayed `3/7/137` with three characters selected in a seven-character local draft. A second draft updated the count to `5/13/137` before committing. Escape restored `7/137`. The rendered element stayed 11 pixels from the right and 4 pixels from the bottom of its test container with and without a selection. The test catches a previous error where a group of inline spans took the full parent width and painted on the wrong edge. The [catalogue](research/VENCORD_RUNTIME.tsv) still records a failed start in the absence of a connected composer.

### Custom settings pages

Enable an imported plugin and choose **Settings**. A plugin that registers only a custom page opens it directly in Phoenix. Plugins with editable rows keep the manager controls and **Open in Phoenix**. Entries come from the original Settings module in that worker.

On December 14 the original StartupTimings entry from the pinned archive opened twice on Windows at 560 × 354 pixels and 96 DPI. Each close removed the page and backdrop. Disabling the plugin retired the worker and left its installed modules unchanged. A separate deterministic test checks four grid columns, known event intervals and Escape.

The eight events cover BetterPhoenix from application entry through the first window update. Discord startup and network timings are unavailable. The page lives in the plugin settings dialog. It does not add an item to Discord’s own settings sidebar.

### BetterDiscord settings

On 13 December 2026 a disposable Windows installation loaded the [original BetterDiscord Demo Plugin 0.1.0](LOCAL_PLUGINS.md#betterdiscord-settings-in-phoenix) on native Phoenix 2.0.101321 at 96 DPI. The live test enabled the file through the manager, dismissed the changelog, opened **Settings**, toggled its root switch, and read `grandOverride true` from the original callback in **View log**. Re-enabling skipped the first-run dialog. Disabling the worker with settings open removed the panel and backdrop. The source hash was identical after installation and shutdown.

A separate [isolated Windows check](../native/plugins/compat/bd_settings_tests.hpp) opened all three groups. It exercised the root and category callbacks, color normalization, numeric choices, a shortcut, decimal input, a slider, radio selection, Unicode text, cancellation, a step of five and a six-character limit. It compared switch pixels with the checked state reported by Windows. The 17 disabled rows stayed outside the tab order. The optional picker test cancelled once and selected a test-generated PNG. The portable check never changes Discord account settings.

A second fixture checks frozen exports with private fields, object-valued options, grouped dependencies, callbacks in order, detached DOM listeners and recovery from unsupported formats. Windows edit controls are created only during active edits. These tests establish specific [settings behaviors](VENCORD_COMPAT.md#betterdiscord-settings). A side-by-side visual comparison with the reference client and wider addon coverage remain open.

### Plugin and navigation checks

On Phoenix 2.0.101321 at 96 DPI the [extracted Windows test](../native/desktop/ui_tests.cpp) placed a pink left border and blue right border on one current-page link. A second rule set a common border and cleared just the left side. The right side stayed blue. The link bounds, interior sample and a second link's sample stayed unchanged. The pointer still reached Phoenix. Clearing Quick CSS restored the original edge. This test covers decoration inside the existing link bounds.

A separate manager exercise opened and closed the native plugin inspector 180 times in a fresh profile. The counts at every 30th close stayed at 226 process handles, 140 USER objects and 50 GDI objects. The inspector returned to the original filter and left no report control behind. The [plugin walkthrough](LOCAL_PLUGINS.md#review-a-plugin-before-enabling-it) uses the unchanged example file and no active plugin windows.

Two different workers shared a rounding preference, then restored the previous behavior when its owner stopped. The [original picker test](VENCORD_COMPAT.md#relative-time-in-plugin-panels) exercised a fixed local draft. This supports timestamps displayed inside compatible plugin views. It cannot change dates in Discord's message history.

## Unmodified theme entry files

### Theme and plugin shortcuts

On December 13, 2026, [Toggle Your Stuff 1.2.4](LOCAL_PLUGINS.md#switch-themes-and-plugins-with-a-shortcut) ran unchanged in a separate worker against Windows Phoenix 2.0.101321. The test used the plugin’s HTML form to bind F8 to a local theme and F9 to a test plugin. The first F8 press saved a change and displayed an outline on the current navigation link. After restart, the same key removed it. The test sampled the link edge, interior and a neighboring link and verified that the edge still belonged to the Phoenix window. A third launch with an unsaved name kept the change in the preview. The original plugin and theme files matched their initial bytes.

F9 submitted a request. Declining left the companion disabled. Approving the next request created one additional worker and a subsequent approved toggle stopped it. [Contract tests](../native/plugins/compat/bd_theme_tests.hpp) cover name and filename aliases, reload requests, deduplication and a change in the installed catalog while a request is pending.

This verifies shortcuts in the focused BetterPhoenix plugin list. Global keyboard input, exact visual parity, arbitrary HTML and immediate cross-plugin activation are outside the verified behavior. [Reproduce the check](LOCAL_PLUGINS.md#switch-themes-and-plugins-with-a-shortcut).

### Theme library checks

The [Windows library](GETTING_STARTED.md#install-and-manage-themes) keeps original entries and approved offline copies separate from Quick CSS. [Model tests](../native/desktop/core_tests.cpp) cover byte identity including UTF-8 BOM and mixed line endings, variable inheritance between sheets, importance, panel order, import ranges, failed saves and legacy profiles. [Window tests](../native/desktop/ui_tests.cpp) verify ZIP selection, undo, duplicate imports, disabled themes, explicit site prompts and restart after moving the source folder.

The live navigation probe on Phoenix 2.0.101321 at 96 DPI loaded two different CSS files and a Quick CSS rule. It observed the expected color after clearing the last rule, moving the first theme down, disabling it, removing both themes and undoing the last removal. The interior and a neighboring link retained their original colors. Mouse hit testing still reached Phoenix. This verifies the supported current-page outline only.

For a live network check after a desktop test build, run the command below. It contacts the original entry sites and verifies the actual Windows approval dialogs against hosts from the pinned fixtures. The default test path uses local files. The live check also declines an additional site during a refresh, then verifies the saved theme and editor after reopening the app.

```powershell
node scripts/check-theme-sources.mjs --wallpapers --linked-palettes --zip-preview --live-urls --download
```

The v0.1.18 optimized build verified the original ZIP and direct HTTPS entries, separate domain approvals, cancelled refresh and offline reopening. With all eleven linked stylesheets available, 2,000 in-memory compilations per theme produced the following results. Timings exclude downloads and rendering.

| Unmodified entry | Palette roles | Median | p95 | Accepted plugin selectors |
| --- | ---: | ---: | ---: | ---: |
| ClearVision | 6/8 | 2.19 ms | 3.39 ms | 793 |
| Frosted Glass | 8/8 | 1.50 ms | 1.84 ms | 438 |
| midnight | 8/8 | 1.53 ms | 1.78 ms | 126 |

Frosted Glass gained its eighth role from the `#5346b6` midpoint of a resolved button gradient. The accent is an approximation. These checks verify emitted values and the preserved entry file. An accepted selector still needs a matching native element.

In the earlier v0.1.17 check on December 13, 2026, the original entry bytes matched for ClearVision, Frosted Glass and midnight via ZIP and direct HTTPS. Their live downloads used two, five and two approved sites respectively. The eight emitted palette values matched the offline check in each case. Coverage was 6/8, 7/8 and 8/8 native palette roles. Those counts do not establish full layout or visual parity. Frosted Glass now follows an additional nested title-bar stylesheet after separate approval. The earlier timing comparison below used the original ten dependencies.

With the eleven linked dependencies, the optimized Windows compiler ran 2,000 iterations per theme. Median compile times were 2.11 ms for ClearVision, 1.50 ms for Frosted Glass and 1.45 ms for midnight. The corresponding 95th percentiles were 3.34, 1.84 and 1.71 ms. These are in-memory single-theme measurements. Network time and drawing are excluded.

The [pinned source check](../scripts/check-theme-sources.mjs) verifies SHA-256 before running the palette compiler. The Windows manager also opened, saved and reopened each entry in a separate profile. All three retained the original CSS text after line ending normalization. These entry-only results use the default offline path. The manager can also [load linked styles](GETTING_STARTED.md#load-linked-css) on request.

| Original entry | Palette colors mapped | Accent after restart | Unverified or missing |
| --- | --- | --- | --- |
| [ClearVision 7.0.1](https://github.com/ClearVision/ClearVision-v7/blob/81822515a91db4b821e2573f635e80fec3e763a0/ClearVision-v7-BetterDiscord.theme.css) | 3 of 8 | `#2780e6` from `--main-color` | Two remote stylesheets and layout |
| [Frosted Glass 2.0.0](https://github.com/DiscordStyles/FrostedGlass/blob/c87ce3498268bdb3757f20858365c1f4f505cec3/dist/FrostedGlass.theme.css) | 0 of 8 | Existing accent retained | Three remote stylesheets and blur |
| [midnight 2.1.1](https://github.com/refact0r/midnight-discord/blob/fe87a21144207852cdfe382af32bdf05eda1cfb8/themes/midnight.theme.css) | 1 of 8 | `#58bed5` from `--accent-1` via `--blue-1` | Remote stylesheet and layout |

These measurements cover the original files only. Adapted copies and visual comparisons against Discord remain open. Frosted Glass is an expected gap in the palette check. Its original file can still be edited and saved in the manager.

After `npm run build:desktop`, run `node scripts/check-theme-sources.mjs --download` to fetch just the three pinned files. For an offline check, replace `--download` with a directory containing the three unchanged files under their original names.

### Theme ZIPs

Versions 0.1.11 and later read [theme ZIPs](GETTING_STARTED.md#open-a-theme-zip) through the [native archive adapter](../native/desktop/theme_archive.hpp). The picker reads only the selected CSS graph. An approved local background is read on a worker after verifying the ZIP against its preview hash. The [desktop test](../native/desktop/ui_tests.cpp) covers a mixed collection, missing and circular imports, limits, a changed archive, declined and approved images, the saved native accent and offline restart.

The native editor matched all three original entry stylesheets in individual ZIPs after Windows line ending normalization. Run `node scripts/check-theme-sources.mjs --zip-preview --download` after a desktop build to repeat the comparison. It covers source loading and preview. Layout parity and linked styles require separate checks.

### Theme backgrounds

Versions 0.1.8 and later resolve local and HTTPS image paths against the stylesheet that contains them. The [Windows model checks](../native/desktop/core_tests.cpp) cover duplicate names in light and dark subfolders, local path boundaries, nested HTTPS bases, CSS shorthand, priority and native crop coordinates. The [desktop test](../native/desktop/ui_tests.cpp) declines then approves a nested local image, verifies both original files, saves the top-right Fit placement and reopens the saved image after the source PNG is removed. The editor forgets the imported folder on restart.

These checks use controlled fixtures. The linked image test verifies URL resolution without downloading a picture. A full visual comparison of positioned backgrounds inside Phoenix remains open. See [relative images and placement](GETTING_STARTED.md#relative-images-and-placement).

In v0.1.7 the desktop app can [import a wallpaper](GETTING_STARTED.md#use-a-theme-background) from the original CSS. Both pinned entry files below were tested in fresh Windows profiles, first alone and then with their linked stylesheets. Each test declined the initial image request, approved the exact URL on a second attempt, verified the preview controls and saved and reopened the local PNG. The original files kept their SHA-256 hashes.

| Theme | Image size | With linked stylesheets |
| --- | --- | --- |
| ClearVision | 1920 × 1080 | Same PNG, 3 of 8 palette colors |
| Frosted Glass | 3840 × 2160 | Same PNG, 2 of 8 palette colors |

On one Windows machine the native compiler processed the linked snapshots in 1.32 ms median for ClearVision and 1.95 ms for Frosted Glass. The 95th percentiles were 1.53 ms and 2.22 ms. Each run used 50 warmups and 2,000 measured compilations from memory. These timings exclude downloads, image decoding and rendering.

Midnight's default configuration offers no wallpaper. These results cover native image import and persistence. Multi-layer composition and a visual match inside Phoenix remain unverified.

In v0.1.10, the [wallpaper importer](../native/desktop/wallpaper_blur.hpp) resolves a single blur on the image or a matching generated backdrop. It approximates a Gaussian using three box averages per axis and premultiplied alpha. This runs on the image import worker before PNG encoding. There is no per-frame blur pass. The saved result covers the full normalized image. An inset, rounded or translucent panel can look different from the reference client.

The original Frosted Glass entry and seven linked stylesheets produced a centered cover image and a 5 px blur. In a fresh profile, declining the download left the wallpaper empty. Approving it produced a 3840 × 2160 PNG that survived restart. A second fresh profile used the same entry without linked styles and saved the sharp image. Applying a 5 px blur to that saved image through the native importer reproduced the linked result byte for byte. Both profiles used the extracted preview ZIP. The [desktop UI check](../native/desktop/ui_tests.cpp) separately compares the saved image hash with a filtered local fixture and checks that the source image and CSS are unchanged. The [core tests](../native/desktop/core_tests.cpp) check hidden and unrelated layers, alpha edges, color preservation and local and linked import equivalence.

To repeat the CSS check after a desktop build, run `node scripts/check-theme-sources.mjs --wallpapers --download`. The [script](../scripts/check-theme-sources.mjs) verifies the SHA-256 hashes of three entries and seven linked CSS files. The native compiler resolves imports from those exact local snapshots. This command never requests a wallpaper. It fails if an upstream file changes.

On this machine, five synthetic 5 px blur runs per size took a median 45.3 ms at 1920 × 1080 and 183.7 ms at 3840 × 2160. The two scanline buffers used 60 KiB and 120 KiB respectively. These measurements cover the blur alone and exclude network, decoding, encoding, saving and display. On a black-to-white edge the largest rounded difference from the analytic Gaussian was 2 of 255 at that radius.

### Linked stylesheet check

Versions 0.1.8 and later track the leading imports of each local file while combining the theme. The [desktop test](../native/desktop/ui_tests.cpp) checks that the site prompt still appears after a local palette and that declining leaves the editor unchanged. The [compiler test](../native/desktop/core_tests.cpp) uses an in-memory download fixture to check nested imports, media conditions, ordering, repeated URLs and limits. Import positions stay in memory until the links are loaded or the editor is cleared. The saved result is a flat stylesheet.

With [Load linked CSS](GETTING_STARTED.md#load-linked-css), the Windows manager fetched two stylesheets for ClearVision, seven for Frosted Glass and one for midnight. Each saved snapshot reopened offline. The nested title bar and font imports pointed outside the approved sites or supported URL format and were skipped. The live dependencies can change independently of their pinned entry files.

The v0.1.8 selector budget left ClearVision and Frosted Glass with root rules only. Versions 0.1.9 and later index required classes, IDs and tags. This keeps the full set of eligible selectors from all three linked snapshots. The [compiler](../native/desktop/quick_css.hpp) still skips unsupported styles. These counts describe the tested snapshots, not the percentage of each theme reproduced.

| Theme | Compiled selectors | Compiled bytes | Skipped items | Mapped palette colors |
| --- | ---: | ---: | ---: | ---: |
| ClearVision | 718 | 49,677 | 627 | 3 of 8 |
| Frosted Glass | 434 | 35,351 | 395 | 2 of 8 |
| midnight | 100 | 18,498 | 495 | 7 of 8 |

In v0.1.10 each panel caches the parsed Quick CSS rules independently of the plugin’s own styles. A new Quick CSS revision has up to 200 ms to parse in its worker. Normal layout retains its 50 ms limit. Clearing Quick CSS releases the previous rules on the next paint.

In a Windows QuickJS timing run, one button used a 1,024-selector sheet with the matching rule last. Changing the plugin’s own width rule 24 times averaged 32.2–32.3 ms per layout before caching and 1.9 ms afterward. The first layout still took about 30–32 ms. The test alternated the old and new implementations in four fresh runtimes, checked the button height each time and excluded native drawing and IPC. These numbers describe a synthetic large stylesheet. [Related regression tests](../tests/panel-motion.test.mjs) check isolation, cascade order and clearing.

In v0.1.9 the same midnight snapshot produced 13 additional computed color variables, including feedback and reaction colors. Gradients still fall outside the supported subset. The [BetterDiscord pixel checks](../native/plugins/compat/bd_package_tests.cpp) cover translucent sRGB and OKLab mixes plus hue interpolation.

The [portable component test](../scripts/lib/vencord-component-probe.mjs) imports the original PlainFolderIcon and ReviewDB stylesheets from the pinned Vencord archive into an isolated test panel. [Pixel checks](../native/plugins/compat/component_tests.hpp) verify a fallback variable and both vote tints, including the unhovered sibling and restoration. This tests the CSS with local rows. The test does not load either plugin’s logic or use Discord data.

The [native notification check](../native/plugins/compat/notification_tests.hpp) loaded the original Vencord notification component with a local test event. Frosted Glass changed its background pixel at (10, 10) from `#242429ff` to the theme's `#0000004d`. Clearing the theme restored `#242429ff`. This verifies a single component on a test surface. Full Discord styling and visual parity across the three themes remain open.

To repeat the pixel check, save the linked theme's offline CSS snapshot as `build/linked.css`. Follow [Verify the repository ZIP](VENCORD_COMPAT.md#verify-the-repository-zip) and add `--notification-theme build/linked.css` to the portable check. The test requires a background change and restoration. It prints the premultiplied RGBA values and writes three PNGs under the test build directory. It does not fetch additional styles or read Discord messages.

### Palette comparison for v0.1.13

On 13 December 2026 the same three entry files and ten linked CSS files were compiled on Windows x64 before and after adding [relative colors and module selectors](GETTING_STARTED.md#relative-colors-and-surface-selectors). The baseline was [07389fb](https://github.com/Ludoonus/BetterPhoenix/commit/07389fb7d5c877797906808326e01c94a3afbe93). Each row shows how many of the eight native palette roles come from the original theme. The counts exclude layout changes and unsupported rules.

| Linked theme | Roles before → after | Median before → after | 95th percentile before → after | New plugin CSS |
| --- | --- | --- | --- | --- |
| ClearVision | 3 → 6 | 2.02 → 2.10 ms | 3.01 → 3.36 ms | 775 selectors, 59,318 bytes |
| Frosted Glass | 7 → 7 | 1.38 → 1.48 ms | 1.60 → 1.70 ms | 434 selectors, 35,351 bytes |
| midnight | 8 → 8 | 1.38 → 1.44 ms | 1.57 → 1.65 ms | 100 selectors, 23,916 bytes |

With a wallpaper, ClearVision supplies a transparent sidebar, 40% black chat background and 60% black popovers. Without one, the same colors blend over the base palette. The check compares every role in both cases.

Both optimized builds used the same timer, 50 warmups and 2,000 measured compilations per theme. Each output was checked against its first compilation. Times cover the in-memory compiler when applying a theme and exclude downloading, opening files, decoding images, drawing and input. To repeat the current measurement after a desktop build, run the following command.

```sh
node scripts/check-theme-sources.mjs --wallpapers --linked-palettes --benchmark --zip-preview --download
```

The profile tests also save, replace, reopen and export from a long portable folder. Temporary file names generated during a save can push an otherwise usable folder beyond the legacy Windows path limit.

### Native text and control checks

The [font test](../native/plugins/compat/panel_font_tests.hpp) renders adjacent buttons with a missing first choice and a local fallback. On this machine the first button grew from 61 to 132 pixels. Clicking the same point reached the newly widened button. Restoring the original styles restored both the pixels and the previous click target.

The [settings test](../native/plugins/compat/bd_settings_tests.hpp) checks the font on the focused Windows editor itself. A hint can use different text styling from a typed value. The compiled ClearVision, Frosted Glass and midnight styles retain their original font declarations.

### Original player and theme check

The muted [Windows media fixture](../native/probe/media_fixture.hpp) supplies distinct title, artist and album fields. The [player test](../native/probe/music_tests.cpp) checks the original component’s store, text nodes, three separate rows of visible glyphs, cover, track and controls. This is a local playback check. Spotify account playback and voice-call layout need separate verification.

Two different tests used to share Windows playback events. During a native playback run, the offline component could receive a session change and drop its simulated track. An overlapping run produced empty frames. The [local host](../native/plugins/host.cpp) now offers a disconnected media transport. Both [offline fixtures](../native/plugins/compat/spotify_js_live_tests.cpp) require it before sending events. With independent test players starting and stopping, 24 consecutive rounds of the original component's palette, selector and reset checks passed.

The [native playback test](../native/probe/music_tests.cpp) uses a muted Windows player owned by the probe. It seeks by clicking and dragging the original control at 150% scale, returns to 100% and checks 01:30 of 02:00. The [pinned stylesheet check](../scripts/check-theme-sources.mjs) samples the card, the track at two positions and the thumb. It requires a visible difference and exact restoration of the resting and hovered pixels for each theme. Font rasterization can vary across Windows installations, so whole-frame comparison happens within the run.

[View the three captures](GETTING_STARTED.md#original-themes-on-a-plugin). The screenshots use the original source import. The command below uses the repository fixture. Both rendered the same hovered midnight frame in the local check. Replace `--download` with a folder of the pinned files to repeat the test offline.

```sh
node scripts/check-theme-sources.mjs --linked-palettes --plugin-preview --download
```

To check [Vencord's original settings switches](GETTING_STARTED.md#style-plugin-icons), pass the pinned source archive to the same tool. It launches the original component in a disposable test profile and checks both states against each compiled sheet. The test compares the track, thumb, mark and top corner. It clicks the themed control and samples the moving disc and mark at 0, 50, 100 and 200 ms on a controlled frame clock. It requires intermediate uploads, a stable hit box, no further uploads over 120 ms at rest, immediate changes in both directions with reduced motion, and a byte-for-byte return to the original frame after each reset. ClearVision and Frosted Glass retain the original mark colors. Midnight overrides them with its own rules.

~~~sh
node scripts/check-theme-sources.mjs --linked-palettes --plugin-preview --settings-preview Vencord.zip --download
~~~

Add `--save-previews` immediately before `--download` or the local source folder to keep the verified PNGs. The command prints the new folder under the build directory. It saves only the test player's normal and hover frames and the settings control's two states, according to the preview options you enable.

### CSS modes and palette coverage

The [component reader](../native/desktop/css_rules.hpp) keeps quoted delimiters, comments, balanced function arguments and selector lists separate. The [native compiler](../native/desktop/quick_css.hpp) projects a document element and its body. It applies importance, specificity and source order per custom property before resolving aliases for the eight native roles. The body inherits root values in their original scope.

[Choose a mode](GETTING_STARTED.md#choose-a-theme-mode) to match one of `.theme-dark`, `.theme-light`, `.theme-darker` or `.theme-midnight`. The latter two use dark media queries. The selector subset includes `html`, `:root`, `body`, single mode classes, simple `:is()` and `:where()` lists and direct `prefers-color-scheme` tests.

Named containers on `html` and `body` accept a single equality test such as `@container page style(--enabled: yes)`. The [keyword reader](../native/desktop/css_properties.hpp) handles a subset of the [CSS property registration syntax](https://www.w3.org/TR/css-properties-values-api-1/#at-property-rule). It supports quoted literal lists such as `'off | on'`, `inherits` and a matching `initial-value`. The last valid registration in the enabled sheets and Quick CSS wins. An unset non-inheriting option uses its initial keyword on the body. Other grammar types, nested conditions and combined queries remain outside this subset. The parser limits registrations to 256 names with up to 16 choices each.

The [pinned import check](../scripts/check-theme-sources.mjs) also compiles `midnight.css` by itself. The full stylesheet supplies a default `--colors` switch. Reading its registration raises standalone coverage from one role to eight, including `#53607933` for the border. The small `midnight.theme.css` entry is a different file. By itself it still maps one role. Approve its linked CSS or import the complete local stylesheet to get all eight.

The [native player test](../native/plugins/compat/spotify_js_live_tests.cpp) now uses the same grouped selector for a plugin query and Quick CSS. It requires exactly one result, checks the original play icon against a reference frame and verifies that adjacent controls retain their pixels. The [BetterDiscord test](../native/plugins/compat/bd_package_tests.cpp) checks class changes, ancestor changes and updated React attributes after a native click. These tests establish matching inside plugin panels only.

In v0.1.11, a theme can define `--ink: var(--optional)` and use `color: var(--ink, #18db82)`. If the optional variable is missing, the plugin receives the fallback. The palette and panel resolvers also accept a fallback outside a cycle encountered during expansion. A fallback within the cycle cannot repair it. A defined value of the wrong type, such as a length used as a color, still fails color validation. The resolvers follow selected references only and do not analyze cycles through unused fallback branches.

The reader implements part of [CSS Syntax](https://www.w3.org/TR/css-syntax-3/). Arbitrary selector matching, full CSS nesting, relative color calculations and more complex media or container conditions remain open. Mode selection is local to BetterPhoenix.

The Windows check uses the exact entry files and eleven SHA-256-pinned dependencies. It runs the desktop parser and compares every emitted color, including alpha. After a desktop build, run `node scripts/check-theme-sources.mjs --wallpapers --linked-palettes --zip-preview --download`. Supply a folder of the same snapshots instead of `--download` to repeat it offline.

In v0.1.12 and later, neutral borders retain their opacity. The native tests also cover solid fallback, a wallpaper with different rail, sidebar and chat opacity, the slider cap, saved source, exported CSS, and clearing all overrides. When a background is present, opacity applies to identified panels. Without one, the compiler blends over Appearance. Text and accents still need opaque values. See [panel and border transparency](GETTING_STARTED.md#panel-and-border-transparency).

| Original with linked CSS, Dark mode | v0.1.11 | v0.1.12 | Roles mapped |
| --- | --- | --- | --- |
| ClearVision | 3/8 | 3/8 | Accent, text, muted text |
| Frosted Glass | 2/8 | 7/8 | Four surfaces, border (`#ffffff1a`), text and muted text. A fully transparent panel over a solid color can look unchanged. |
| midnight | 7/8 | 8/8 | All eight roles, including the translucent border (`#53607933`). |

The manager projects supported mode and body variables onto the plugin document root. The original SpotifyControls test compares the complete native frame for a named query and equivalent root variables in two modes. It also checks the original pixels after clearing CSS.

The native regression suite passes the saved file through the renderer’s `ParseThemeCss` function and checks all eight roles. The manager preview shows the effective palette. These checks leave actual Discord pixel placement, contrast, text clipping and layout unverified.

## Current page links

Versions 0.1.8 and later support [a Quick CSS outline](GETTING_STARTED.md#outline-the-current-page-link) on a visible link with `aria-current="page"`. On Phoenix 2.0.101321 at 96 DPI, Windows exposed one such hyperlink among 24 links under the same list. The list items themselves lacked the selection pattern. The [reader](../native/desktop/navigation_target.hpp) checks the current-page attribute, process, list ancestry and viewport without requesting names or URLs. It rejects multiple visible candidates during discovery.

The [reader startup check](../native/plugins/compat/automation_start.hpp) retries a failed Windows automation connection on the existing background thread. The first retry waits 64 ms. Later delays double up to 4,096 ms. Closing the observer interrupts that wait. Account and popup readers use the same recovery path. In three isolated manager restarts on Phoenix, Windows initially failed to provide the control walker. The first successful draw followed 125, 125 and 141 ms later. Each run verified theme order, Quick CSS, undo, pointer transparency and the untouched neighboring link.

The [manager](../native/desktop/navigation_layer.hpp) draws a click-through border inside the link bounds. It refreshes the cached link off the UI thread while enabled. It does not modify Discord layout, infer channel identity or expose the list to plugins. A manager restart can restore a saved rule. The normal isolated tests and `--no-plugin-windows` suppress the layer.

The [outline surface](../native/desktop/navigation_surface.hpp) retains one transparent bitmap. Once the connected renderer confirms the first frame, the outline travels with the Phoenix window below plugin controls and menus. A move keeps the client-relative rectangle. Resizing or changing display scale requests a fresh measurement. The separate click-through window takes over when the connection closes.

The [Windows composition test](../native/probe/composition_test.cpp) moves its own clickable host 100 pixels while the outline’s fallback stays at the original location. It checks the border, clear center, overlapping panel, pointer target, a six-pixel menu cutout, restoration, disconnect, reconnect and removal. The geometry test runs 32 successive translations across negative screen coordinates and rejects expired, cleared and resized bounds. These are controlled tests of the shared presentation code.

The extracted manager on Phoenix 2.0.101321 at 96 DPI applied a 2 px outline through the Quick CSS editor. The [Windows test](../native/desktop/ui_tests.cpp) verified the link’s bounds, its changed edge pixel, an unchanged interior pixel and an unchanged pixel on a neighboring link. The pointer still targeted Phoenix. Clearing the editor restored the original edge. The saved rule reappeared after manager startup, and an isolated launch suppressed it. This was a navigation link check, with no channel switch or message interaction.

For a live check, leave a native Phoenix window visible with a current page link and a peer in the same list. Add `--live-navigation` to the [portable test](../scripts/check-portable.mjs) with the matching `--test-dir`. The test uses a new profile and samples individual screen pixels. A hidden or covered target fails the check. Channel switches, scrolling with recycled controls, multiple monitor scales, same-colored peers and reflow remain open.

## Connecting an open client

The [Client page](GETTING_STARTED.md#2-connect) can wait for a single user-requested restart. [QuitWait](../native/desktop/client_wait.hpp) observes the selected executable's path, process ID and creation time. The manager checks the process handle on its existing one-second status timer. It never sends a quit command. A hidden window is still running. A two-minute timeout, a changed selection or an abnormal exit discards the request. Before saving and reopening, the manager repeats discovery and checks for another open copy of the same channel.

The [desktop tests](../native/desktop/ui_tests.cpp) exercise a clean exit of an owned manager, expiration, a stale identity, cancellation and a replacement process. The live check on Phoenix 2.0.101321 used a fresh manager-only folder without a launcher. Canceling, navigating away and closing the manager all left the original client open. Reopening a real Discord session with this action still needs a live check.

## Plugin windows without a theme connection

On Phoenix 2.0.101321 at 96 DPI, a fresh manager profile displayed one click-through Oneko window inside Phoenix. Rescanning retained the same window. A missing manual selection kept the sprite hidden. **Find again** restored it in the existing worker. Manager restart and disabling Oneko both passed. The [opt-in portable test](LOCAL_PLUGINS.md#verify-changes) checks these cases with no renderer status in the test profile.

A separate BetterDiscord plugin showed a 320 × 39 panel and a 115 × 33 text tooltip through the manager. The Windows pointer entered and left the panel with the manager minimized. No explicit test-host binding was used. These tests used the already running client. They do not establish that the client process itself was an unmodified stock launch.

A local probe called the visible-window enumerator 120 times, 25 ms apart. Median time was 0.154 ms, p95 was 0.262 ms and the maximum was 0.451 ms. The manager normally runs this check on its one-second status timer when a plugin is running or the Client or Plugins page is open. This sample excludes disk inventory, worker costs, GPU activity and presentation latency.

## Live observations on 12 December 2026

These checks used a fresh extraction of the Windows x64 preview with Phoenix 2.0.101321 at 96 DPI. The manager found the installed client automatically. After a normal exit from the tray, **Connect Phoenix** started a new session. The window measured 1,864 × 1,031 pixels. These observations apply to this build and display configuration.

| Check | Observation |
| --- | --- |
| Original build | The renderer reported activity while the chat stayed black. A two-pixel resize and restore refreshed the colors. Only 1,526 samples matched the original wallpaper check. |
| New background pass | At 0% panel opacity, 11,791 of 15,379 visible samples matched the two test colors exactly. The left, center and right regions had 2,241, 5,463 and 4,087 matches respectively. Text and controls remained visible. |
| Quick CSS and panel opacity | With a blue chat and green sidebar, 50% gave different blends over each half of the image. At 100%, 7,805 samples matched chat color `#293963` and 1,602 matched sidebar color `#386b57`. A narrow area on the left still showed the wallpaper. Remove the image to clear it completely. |
| Image framing | Fit showed the full image with margins. At 300% zoom, dragging to the left crop produced 12,049 exact purple samples and no green. The opposite crop produced 12,047 green and no purple. Reset restored the two-color view. |
| Normal launch | With Discord open the manager asked for a tray exit. After quitting, **Open Discord normally** started the detected Phoenix client with no renderer status file and left the saved configuration unchanged. |
| Restore | Removing the test image and CSS returned 12,769 samples to the original black. The saved theme, configuration and stylesheet matched the originals. |
| Separate workers | A second clean extraction found Phoenix again and started with the saved black theme. Search selected Local clock and Oneko. Both layers passed pointer hits to Phoenix. The clock showed 9,581 background pixels and 66 text pixels alone. Reloading it replaced only its worker. Oneko stayed in the same process and matched all 361 opaque sprite pixels before and after reload. Disabling both removed both workers and left no plugin frame files. |
| Custom package | Copied the [Local clock](LOCAL_PLUGINS.md) source to the extracted data folder. Its 320 × 32 panel appeared with 9,631 background pixels and 67 text pixels in the first sample. Disabling the clock removed all its sampled background pixels while Oneko remained visible. Both layers passed pointer hit testing to Phoenix and left no frame files after disable. The test then removed the example package. |
| Oneko | After enabling it in **Plugins**, a single 32 × 32 native layer followed the pointer. All 18 sampled positions were inside the client, directly above it, with input passing to Phoenix. In 17 samples every opaque pixel matched a frame of the bundled GIF. Disabling removed the layer. No plugin frame files appeared. |

The background sampler counted visible client pixels at 11-pixel intervals. The sprite check compared a 32 × 32 region to the original GIF. Neither check retained chat text or screenshots. **Resources ready** alone cannot establish visible output. The renderer now tracks successful surface resizes independently of damage rectangles and composites the background behind translucent panels. The software and hardware DirectComposition tests each checked 25,614 samples including partial redraws, suspend/resume, resize, Fit margins and aligned zoom.

Oneko uses a passive Windows layer that follows the active client. Coverage includes the original JS engine and GIF. A separate source-import test loads the unchanged Vencord TypeScript wrapper, verifies its pinned sprite and exercises start and stop three times. Arbitrary Discord UI slots remain unverified. The host test also covers hiding, resuming and ten enable/disable cycles. Mixed-DPI transitions, sustained animation cost and input latency remain unmeasured.

The first file-based clock test required a manual redraw to appear and left 52 sampled background pixels after disable. The new manager displays passive JS panels directly. The test above needed no manual redraw.

## Installing original sources

[Direct ZIP import](LOCAL_PLUGINS.md#install-from-a-zip) uses the same offline compiler as folder imports. The pinned Vencord repository contained 168 top-level candidates. The Windows checks compared the installed SpotifyControls bytes from both sources and verified that the original Oneko wrapper could start, stop and be removed independently. These checks establish import and lifecycle behavior. They do not establish compatibility for all entries.

The isolated UI suite checks cancellation, missing imports, duplicate paths, parent directories, oversized modules, duplicate installs, preservation of a standalone BetterDiscord script and its first activation. [Repeat the package check](VENCORD_COMPAT.md#verify-the-repository-zip).

[Source import](LOCAL_PLUGINS.md#install-a-vencord-plugin) accepts a local Vencord entry or folder, compiles the static module graph offline, and stores a disabled copy. The portable UI test imports the original SpotifyControls TSX and verifies activation, [plugin-defined settings](VENCORD_COMPAT.md#shared-runtime-and-settings), worker reload, restart, removal and undo. A second test loads an independent plugin with a nested module and checks that changing the source after installation cannot change the installed copy.

The [managed music test](VENCORD_COMPAT.md#verify-the-managed-music-source) used an extracted manager and its normal JS worker on Phoenix 2.0.101321 at 96 DPI. With two muted Windows media sources open, the manager selected one through the native picker. The original imported SpotifyControls component paused, sought to about 60 seconds and resumed that source. The choice survived manager restart. Closing the selected player hid the panel until the other player was explicitly selected. The installed plugin bytes stayed unchanged. This covers the Windows session provider. Spotify desktop has to expose a media session for automatic mode to work.

The [opt-in placement test](VENCORD_COMPAT.md#placement-in-phoenix) checks the imported component against the live account row and verifies removal after playback ends. In a separate development run, the installed SpotifyControls script from the extracted ZIP rendered over the Phoenix account group. Windows mouse messages reached pause, seek and play against a test-owned silent player. No actual Spotify session was used.

The [folder package tests](../native/plugins/compat/bd_package_tests.cpp) cover cached and circular CommonJS imports, JSON and CSS files, isolated copies, duplicates, settings, removal and recovery. The portable UI test starts a worker with a nested entry, checks its notice, removes it and restores the disabled folder with a user-added file. Dependencies resolve when requested. Importing source alone gives no compatibility credit.

## Original plugin evidence

### Playlist controls

The Windows x64 [playlist test](../native/probe/playlist_controls.inc) imports the original SpotifyControls source through the desktop manager. The test runs the installed component in a native worker fixture against a muted three-track Windows playlist. Starting on track two, it clicks Next, seeks past three seconds and clicks Previous twice. Windows must restart track three and then switch to track two. The test checks the track title in the rendered component and reads the actual player position.

Ten fresh processes each completed twelve commands. The test rejected a seek from a retired track, switched off the restart option, verified that Previous changed tracks mid-song and restored the original setting. The test checked shuffle on and off, then repeat queue, track and off against both the player and the plugin. It compared just the button pixels with the pointer outside the panel, including the visible distinction between the two repeat modes. Both buttons returned to the original pixels. After playback ended the panel disappeared. Stopping the plugin left the document body and head empty. These frames come from the worker surface. They do not establish live Spotify support or Phoenix placement.

| Shuffle on | Repeat one track |
| --- | --- |
| ![Original player with shuffle enabled](../assets/screenshots/player-shuffle.png) | ![Original player showing the repeat-one marker](../assets/screenshots/player-repeat.png) |

### Player colors and pointer exit

The [native player test](../native/probe/music_tests.cpp) uses the component’s own formatter. A paused track stays at 1:30 while the preview shows 1:00, 0:30 and 1:30 at different locations. The check requires the same tooltip window, unchanged panel upload count, click-through behavior and retirement on exit. It also checks opening the original album menu, releasing a captured drag outside the track and clearing Quick CSS. The [theme source check](../scripts/check-theme-sources.mjs) samples the tooltip’s foreground and background before, during and after each original theme.

On December 14, two runs of the [live capture test](VENCORD_COMPAT.md#placement-in-phoenix) used the pinned SpotifyControls import with a silent two-minute track on Phoenix 2.0.101321 at 96 DPI. All six panel captures remained 317 × 156 pixels at the same account row. The hovered thumb faded to the exact pre-hover image. Six legacy colors matched the current names byte for byte. Clearing them restored the original panel. The probe captured its own surface only.

An earlier comparison counted fully opaque pixels. It could accept a partially faded thumb, so the test now waits for the entire frame to match. The [packaged restart test](PERFORMANCE.md#plugin-lifecycles) separately checks real process exits. The settings measurements below use separate JavaScript runtimes in a single test process.

### Panel connection status

When a panel is separate, **Plugins → Sync panels…** opens **Client** and focuses the connection action. It does not quit Discord or schedule a restart. The [desktop UI test](../native/desktop/ui_tests.cpp) checks that the running window and panel survive the shortcut, and that the shortcut disappears when there is no separate panel.

The [first frame comparison](PERFORMANCE.md#first-frame-comparison) measures the interval from starting a new worker until it can hand a visual to the renderer. The worker schedules one paint after a successful start. The first renderer commit can wake the worker without waiting for the next status timer. The worker checks the actual acknowledgement, ownership, size and current interaction before switching the windows. Early, duplicate and stale messages cannot complete a handoff. The older timer path still passed hide, restore, disconnect, reconnect, 64 moves and five button clicks.

The **Plugins** tab reports **Attached to Phoenix**, **Separate windows** or **Some windows separate** for visible panels, sprites, dialogs and toast stacks. Without a visible surface, **Plugins ready** means that a client is available. The [worker](../native/plugins/worker.hpp) reports a window identity and a mode after the first successful handoff and on its existing timer. It never sends frame contents for this status. The [manager](../native/desktop/main.cpp) ignores reports for another window.

The [packaged worker test](../native/probe/packaged_visuals.inc) uses a private offscreen client and the actual portable executable. It holds back the first commit, checks that the separate window remains visible, then verifies the confirmed frame and cloaked fallback across 64 moves, hiding, restoration, disconnect and reconnect. Display latency requires a separate measurement.

With a separate test profile on Phoenix 2.0.101321, a visible sprite and a BetterDiscord notice both reported **Separate windows**. The indicator cleared after disabling the sprite and after the notice, confirmation and toast disappeared. The original player used a muted session. On the 317 × 156 pixel panel, Input Options took 157 × 156 pixels and Output Options took 100 × 156. Both holes matched independent menu measurements, rejected plugin clicks and disappeared when the menus closed. There was no voice call during these checks.

### Native account panel checks

Phoenix 2.0.101321 exposed the account controls through Windows accessibility IDs. Tests on a 96 DPI display used all six original SpotifyControls files from the pinned Vencord archive and a muted Windows player. The following rectangles were measured with the same client size. The left column shows the height of the whole native group, including voice controls when present.

| Native account group | Native list height | Player | Area returned to Input Options | Area returned to Output Options |
| --- | ---: | --- | --- | --- |
| 317 × 58 px | 902 px | 317 × 156 px | 157 × 156 px | 100 × 156 px |
| 317 × 159 px | 801 px | 317 × 156 px | 157 × 156 px | 100 × 72 px |

For both configurations the menu region matched an independent UI Automation reading. The native menu was visible, the worker rejected hits in the cutout and the original panel returned on close. The list check sent a partial wheel delta to the worker and checked the actual Windows target at the corner and center, then confirmed that the same layer and focus returned. No client input was replayed.

A [separate window fixture](../native/probe/account_focus_test.hpp) exercised keyboard focus without touching a Discord account. A list item released the overlapping slot. A link above it, an unrelated button and loss of focus all restored it. The client reported focus for an audio button. Keyboard navigation between actual channel rows still needs a live check.

Two original component instances in separate JS runtimes stacked without overlap. Expanding and collapsing the lower one moved the upper one. Stopping the lower instance reclaimed its space. The independent Windows fixture checked three surfaces, a short viewport, a missing middle panel, overlapping cutouts and 100 repeated menu cycles. The warmed GDI object count did not grow.

| Movement test | Repetitions | Median | p95 | Maximum |
| --- | ---: | ---: | ---: | ---: |
| Original panel | 64 | 0.622 ms | 1.140 ms | 1.223 ms |
| Panel and tooltip | 64 | 1.299 ms | 1.641 ms | 1.825 ms |
| Panel and plugin menu | 64 | 1.419 ms | 1.879 ms | 1.929 ms |
| Separate test process, including resizes | 200 | 1.242 ms | 1.733 ms | 6.431 ms |
| Original sprite and a bottom panel, separate test process | 200 | 2.147 ms | 2.715 ms | 3.201 ms |

The [movement test](../native/plugins/compat/layer_motion_tests.hpp) measures time until the Windows rectangles agree. It withholds plugin timers and checks for zero additional frame uploads. It also moves the client before a late frame arrives, with no subsequent event to correct the position.

For a separate desktop composition check, two small test windows in different processes moved at 800 pixels per second. A probe compared the two colored markers after each composition flush. The control sampled the client every 100 ms, matching the old idle plugin timer. This comparison isolates the positioning strategy and excludes plugin work.

| Positioning | Exact alignment | Median gap | p95 gap | Largest gap |
| --- | ---: | ---: | ---: | ---: |
| 100 ms control | 18 / 535 | 31 px | 79 px | 91 px |
| Window events | 514 / 535 | 0 px | 0 px | 7 px |

On Phoenix 2.0.101321 at 96 DPI, the installed v0.1.20 worker and a v0.1.21 candidate ran side by side against the same client. A local probe moved the window horizontally in 96 steps of 12 pixels, reversing every 12 steps, then verified the original window rectangle. It compared each sprite’s horizontal displacement with the client’s displacement at least 7 ms after each move. The candidate matched all 96 steps. The installed build matched zero, with a median step error of 12 px. This measures change in position between samples, not absolute distance from the intended location.

A separate v0.1.29 development check moved a normal Phoenix window through 96 steps of 10 px horizontally and 3 px vertically. The unmodified player used a muted test track. Its own message loop stayed busy during movement. At both 7 and 16 ms after each step, the window bounds matched the expected offsets in all 96 samples. The first matching sample took a median of 1.28 ms and a maximum of 1.61 ms. A second observer checked the restored window bounds.

Separate windows can still appear a frame apart. These samples do not measure physical display latency or dragging between monitors.

### Dragging while a plugin is busy

The [independent movement observer](../native/plugins/compat/layer_follower.hpp) uses location events to move an existing per-pixel window. It shares one sleeping thread across layers for the same worker and client. The normal listener still handles resizing, unavailable observers and other window types. A [native regression](../native/plugins/compat/layer_motion_tests.hpp) withholds all message processing on the plugin thread for 24 moves and resizes. It checks a bottom-anchored panel and an original sprite, then retires the panel and checks that the sprite keeps following the client.

#### Input during script execution

The client can draw a panel at the new position while its separate input window still points to the old one. In an offscreen Windows test, the previous worker missed the first move for the full 500 ms observation limit while busy running JavaScript. In 0.1.30 the same movement observer signals a change. At its next [execution checkpoint](../native/plugins/compat/js_compat.cpp) the worker positions its input windows on their owning thread. This requires no additional timer or redraw.

Three runs of the [busy-worker test](../native/plugins/compat/layer_motion_tests.hpp) each moved a bottom panel 24 times and a centered menu 16 times. The test replaced one registration and checked that the retired menu stayed put for the last eight moves. No new frames were uploaded. An unrelated queued message stayed pending. Time from a requested move and resize to both expected window rectangles had a p95 of 2.80, 2.79 and 3.19 ms. The slowest observation was 8.93 ms.

The [extracted app check](../native/probe/packaged_visuals.inc) separately installs a [test button](../tests/fixtures/MotionControlFixture.plugin.js) in its temporary profile. It verifies the worker-owned input rectangle across 64 moves and five clicks, including after hiding, restoring, disconnecting and reconnecting. These are scripted geometry and behavior measurements. They exclude physical display latency and time spent in a blocking native operation.

A separate Windows experiment used a no-redirection window with an opaque topmost DirectComposition visual, matching the case where ordinary child windows disappear behind client content. Two markers moved at 800 pixels per second. After each composition flush the probe compared the visible horizontal positions of the two colors. All sampled pairs were recognizable. The busy runs inserted a 90 ms sleep before each message pump. The two pairs ran in opposite order.

| UI thread | Movement code | Aligned frames | Median gap | p95 gap | Maximum gap |
| --- | --- | ---: | ---: | ---: | ---: |
| Responsive | v0.1.22 | 379 / 407 | 0 px | 6 px | 7 px |
| Responsive | v0.1.23 | 406 / 435 | 0 px | 6 px | 7 px |
| Busy, first pair | v0.1.22 | 22 / 398 | 21 px | 72 px | 140 px |
| Busy, first pair | v0.1.23 | 392 / 427 | 0 px | 6 px | 7 px |
| Busy, second pair | v0.1.22 | 16 / 433 | 34 px | 68 px | 74 px |
| Busy, second pair | v0.1.23 | 378 / 405 | 0 px | 6 px | 7 px |

After warmup, each version held 193 process handles before and after 240 attach and detach cycles. A separate 9 × 9 marker on Phoenix 2.0.101321 stayed visible and click-through with unchanged foreground focus. The table measures controlled test windows. It does not measure the delay on a user’s display or establish frame-perfect synchronization. Phoenix still controls the channel list and voice area.

**Native menu priority (v0.1.24).** A Windows region change can synchronously ask the plugin to hit-test a point. Before the fix, a test point inside the cutout still accepted clicks during opening and rejected them during restoration. The host now publishes the matching click area before installing the window region and rolls it back on failure. The [fixture](../native/probe/account_focus_test.hpp) checks both callbacks, the exposed pixels outside the overlap and restoration without a focus change. In 20 isolated Windows runs, all 40 menu and tooltip cycles passed. The fixture observed both open and restore in 15–32 ms. When the fixture moved a popup without another notification, both observers followed in 46–78 ms across the same 40 cycles. A baseline run took 610 ms for the menu and 313 ms for the tooltip. For a tooltip dismissed beside a menu without a Windows hide notification, the same fixture took 282 ms with only one follow-up sample. With the bounded extra samples, dismissal measured 15–32 ms in 20 runs. These timings describe the test provider only.

**Native reflow remains open.** The measured account group and channel list expose geometry without a Windows transform action. The host can stack its own panels and yield to menus. It cannot shorten Phoenix’s list or reposition its voice controls through those properties. A panel can still cover channel rows or sit above the voice controls. See [how to reproduce](VENCORD_COMPAT.md#placement-in-phoenix).

### Expanding account controls

When the same measured account group grows upward, BetterPhoenix reserves the new strip before asking Windows about menus. The screen origin, viewport, DPI, both side edges and bottom edge must still match. A contraction waits for the menu result. The [Windows test](../native/probe/account_focus_test.hpp) stalls the provider for 1.8 seconds and checks that the old panel yields the newly occupied strip while the area above stays usable. Phoenix still owns its voice row and channel list.

### Hidden windows between plugin rows

Two native workers can have a hidden Windows tool window between them in the stacking order. The second worker used to lose the first worker’s reserved height. It could draw in the same place. Slot measurement, voice updates and layer placement now continue past hidden windows. Promotion stops at the first visible unrelated window.

A [native regression test](../native/plugins/compat/layer_motion_tests.hpp) puts a hidden window directly under a row. It checks the next row’s offset, leaves the first row in place and makes the same window visible to check the promotion boundary. It reproduced the lost reservation before the change. Twelve controlled runs after the fix also completed 1,200 menu clipping cycles without increasing GDI object counts. The [dialog check](../native/plugins/compat/modal_tests.hpp) verifies that its simulated peer is visible before it tests the modal and its backdrop.

During one active call on Phoenix 2.0.101321 at 96 DPI, the [account observer](../native/plugins/compat/account_anchor.hpp) found the native group in 31 ms. All 197 readings after startup reported a live connection and the same 317 × 159 pixel group. The window stayed still for this eight-second check. Windows exposed the voice controls and account buttons inside that group, with no move or resize operation on it or its parent. The player still sits above the group and can cover lower channel rows. The test measured detection only. Native row insertion and display latency during a physical drag remain open.

### Account-area changes

Version 0.1.26 watches the verified account group's bounding rectangle on the existing Windows accessibility thread. The [account reader](../native/plugins/compat/account_anchor.hpp) also listens for window size changes. A move without a size change leaves placement to the compositor. If the account area grows, the worker removes the overlapping strip from its input window and shared pixels while the panel moves.

**Live Phoenix 2.0.101321, Windows x64 at 96 DPI.** The native account group measured 317 × 58 px. Four scripted height changes produced no group property events. An isolated observer waiting for the next poll took 594–610 ms. With the viewport listener, four spaced changes took 31–47 ms. Rapid resizes exposed an older rectangle from both cached and fresh accessibility lookups.

For a group identified by its native control IDs, the reader now uses its last measured bottom gap while the provider catches up. It rechecks conflicting readings with increasing intervals for up to about half a second. The normal age and DPI checks still apply. Twelve consecutive height changes returned the expected position in 0–265 ms in a development run. Times include the window operation and clock rounding. They measure availability of the calculated position, not display latency or twelve fresh provider measurements. The test restored the original size.

In a second run, the extracted development build mounted the unchanged player with muted test media in a live Phoenix session using separate worker windows. The same 317 × 156 px panel reached the expected bounds and accepted a Windows hit test on all six height changes (0–16 ms). The plugin file hash and original window bounds were unchanged afterward. This checks geometry and input only.

**Controlled Windows tests.** In the [test provider](../native/probe/account_focus_test.hpp), the native rectangle stays unchanged for 96 ms after a resize. The test checks placement and the protected region during the delay, then changes the actual group height and requires a correction. In ten runs, 40 expansions and collapses took a median of 15 ms and a maximum of 16 ms to reach the reader. The fixture compares every pixel in the worker frame with the Windows input region. A [second process](../native/plugins/compat/spotify_js_live_tests.cpp) changes its group height four times under an original player. The same plugin window must follow the group and continue accepting hits.

Run `npm run build:desktop` on Windows to repeat both controlled checks. The build receipt records the results under `music-selection` and `spotify-js-live-adapter`. For a live check, compare the panel position and click targets while joining and leaving a voice session, then repeat while starting and stopping screen sharing. A real call transition, native list displacement and reference-client ordering remain unverified.

### Client-owned composition experiment

A [two-process Windows test](../native/probe/composition_test.cpp) moves its own DirectComposition window at a target speed of 800 pixels per second. One marker belongs to the client. A worker sends a second marker through shared memory, then blocks for the drag. Both visuals are children of the same root. The client moves the window without uploading new pixels or committing new visual positions during the drag.

On this Windows desktop, three consecutive runs of the same native build each produced 540 recognizable samples after warmup. The maximum horizontal gap was **0 px in all 1,620 samples** with no missing pairs. Each run then verified a smaller frame with different pixels, a clear, a restored frame and removal on worker exit with one last update queued. Twenty separate transport runs passed with 1,000 rapid publications apiece.

### Passive notifications and tooltips

The [toast stack](../native/plugins/compat/toast_layer.hpp) sends visible rows in client coordinates and reuses them while the window moves. The renderer places these notifications above the group containing regular plugin panels. A worker keeps its click-through window available for fallback.

- The [local receiver test](../native/plugins/compat/toast_tests.hpp) checks the BetterDiscord stack against its actual window bounds and confirms an idle tick sends no replacement frame. The extracted-app test runs the original Vencord ViewRaw feedback code and checks the top stack and its expiry.
- The [two-process Windows test](../native/probe/composition_test.cpp) overlaps two markers, moves the client 100 pixels while the worker windows stay put, and samples the visible colors. It checks the input target at the overlap, then disconnects and reconnects the renderer and verifies cleanup. Four consecutive runs passed on this desktop.
- Starting in v0.1.27, the [tooltip renderer](../native/plugins/compat/panel_tooltip.hpp) shares one rounded bitmap between the worker window and the compositor. The hover fixture checked the background, text, transparent corners, idle frame suppression and cleanup. A [menu test](../native/plugins/compat/tooltip_tests.hpp) checked that both paths cut out the same region and restored it after dismissal. Narrowing the viewport switched to the whole fallback label. Widening it resumed composition.
- Three consecutive two-process runs sampled the label background before and after a 100-pixel move and again after reconnection. The test checked that Windows had cloaked the separate tooltip window and that the same label survived the move. These samples establish placement at the tested positions. They do not measure every frame of a physical drag.

Physical dragging in Phoenix during a voice session and transitions between monitors still need live verification.

### Connected plugin menus

The [menu surface](../native/plugins/compat/menu_surface.hpp) keeps the same Windows input target for keyboard commands, pointer capture and dismissal. When its parent is connected, the whole menu fits inside the client and the renderer acknowledges its frame, the client draws the menu above notifications and panels. A menu that extends past the client edge uses its complete window bitmap. Native popup cutouts apply to both display paths and input.

- The [original SpotifyControls test](../native/plugins/compat/spotify_js_live_tests.cpp) opened the song menu at 125%, 150%, 200% and 100% in that order. Its widths were 300, 360, 480 and 240 physical pixels. The original Copy Song Link callback returned the fixture track URL at all four scales, including after a forced renderer disconnect. The test used a private output queue.
- A [BetterDiscord fixture](../native/plugins/compat/bd_package_tests.cpp) expanded a three-column menu and collapsed one column before running its selected callback. The [surface test](../native/plugins/compat/menu_surface_test.hpp) checked transparent gaps, overlapping native popups, idle frame suppression and recovery after crossing the client edge.
- A 640 × 312 panel needs 780 KiB of pixels. When it outgrew the 512 KiB mapping, the same input window survived the change. The [two-process Windows test](../native/probe/composition_test.cpp) verified the new buffer by sampling a different color. In five consecutive runs, menu pixels appeared above a notification and panel, a gap exposed the panel to input, and the menu moved 100 pixels with the test client. The test also disconnected the renderer, restored it and checked for stale windows.

These checks use test-owned Windows clients. They do not establish live mixed-monitor behavior, native channel-list reflow or ordering within a voice call.

### Connected plugin dialogs

Starting in v0.1.28, the [dialog frame](../native/plugins/compat/dialog_frame.hpp) keeps a stable native owner for keyboard focus and editable fields. When the client accepts a frame, the [renderer](../native/plugins/compat/composition_service.hpp) draws the dialog and a black background at 135/255 opacity. The background uses one stretched pixel. No screenshot or client-sized shared bitmap is needed. A separate bitmap and uniform shade remain available during a disconnect.

- The [BetterDiscord dialog fixture](../native/plugins/compat/modal_tests.hpp) compared the connected frame with the worker's original pixels, verified idle suppression and dismissed a nested alert. A forced disconnect between mouse-down and mouse-up preserved capture and fired cancel and close once each.
- The [settings fixture](../native/plugins/compat/bd_settings_tests.hpp) kept the same Windows text field through handoff and fallback. The previous runtime failed a four-move regression without a plugin tick. The corrected runtime kept the field at the same offset, then accepted the typed value.
- Three consecutive [hardware checks](../native/probe/composition_test.cpp) sampled the dialog and opposite corners of the dimmed test client. The checks covered a 100-pixel move, a resize, renderer shutdown, reconnection and cleanup. Using a system shadow brush had produced a gray fallback. Painting black explicitly made the color match within four levels per RGB channel.

The manager’s own settings windows use normal Windows drawing. An active text field is still a native control. The move test checks its position synchronously and makes no claim about physical display latency.

### Add-on discovery and review

[Discover](GETTING_STARTED.md#browse-add-ons) opens without requesting a catalog. A Windows x64 test of the extracted v0.1.39 development ZIP opened the BetterDiscord browser, searched 221 scripts and 112 themes, cancelled the first load and a refresh, reviewed a file, cancelled and returned to the selected result. A duplicate could not be imported again. The test imported Toggle-Your-Stuff and ClearVision disabled. It also opened Vencord from the same page and imported SpotifyControls disabled. These counts describe the [upstream catalog](https://api.betterdiscord.app/v3/store/addons) on December 15. They do not measure working plugins.

The [offline tests](../native/desktop/betterdiscord_catalog_tests.inc) use in-memory responses. They exercise malformed entries, duplicate IDs and URLs, pinned source paths, size limits, metadata from the file, disabled import review and separate approval for linked styles. A source can change between releases. The manager keeps imported bytes and does not automatically replace user scripts.

### Separate-window movement check

The [opt-in movement probe](../native/probe/panel_motion_test.hpp) measures the fallback used when the renderer is disconnected. It creates a silent playback session and loads the same original player bundle as the other music tests. It checks window rectangles only. A camera or compositor capture is still needed to measure what reaches a display.

On a Windows test desktop, use a restored, foreground Phoenix window with at least 80 pixels of space on both sides and 24 pixels above and below. Leave calls and close popups. Run the native test executable with `--phoenix-motion` followed by the absolute path to the player bundle. Schedule it from a hidden terminal after a minute of inactivity so the launcher keeps Phoenix in front. This moves the idle window through 96 small steps and verifies the starting bounds afterward. It stops moving on user input, a focus change or an unexpected placement. No CI or ordinary startup path runs this test.

On December 14, three runs against Phoenix 2.0.101321 at 96 DPI matched the expected bounds at 286 of 288 seven-millisecond samples and 288 of 288 sixteen-millisecond samples. One run failed the stricter check. Three further runs timed the Windows move call separately. All 288 matched at both samples. The p95 time from starting a move to observing alignment ranged from 1.46 to 1.84 ms, with 0.29 to 0.30 ms remaining after the move call returned. The plugin thread did not pump its message queue during each sequence. These measurements cover a 317 × 156 test player. They do not establish a frame deadline for every plugin, hardware configuration or physical drag.

The same check can load a second script with its own GIF. Three runs using the original player and sprite installed by the extracted application kept both rectangles aligned at all 288 seven-millisecond and 288 sixteen-millisecond samples. The p95 time to observe both expected positions was 1.80–3.12 ms. The sprite stayed click-through and retired independently. These are scripted moves with the same busy test thread for both runtimes. The test does not measure a camera, display scanout or asynchronous frame presentation.

### Fallback movement while dragging

The [follower](../native/plugins/compat/layer_follower.hpp) watches the same client as the plugin. It still uses Windows location events. Each worker shares a [bounded observer](PERFORMANCE.md#pauses-during-a-drag) across its layers. It checks for a changed rectangle while the client moves, backs off through short pauses and stops once the drag settles. Duplicate location events cannot keep it active. If Windows cannot create the timer the normal event path remains available.

An early paired probe checked only after the Windows move call returned. One run counted 93 of 96 moves at 7 ms and 94 of 96 at 16 ms. The slowest call took 31.93 ms, so that probe could miss an entire deadline. The [revised probe](../native/probe/panel_motion_test.hpp) samples independently while the call is in progress. It checks alignment from the request time and from the first observed client move. It also checks both layers remain aligned until the last sample. A request miss still fails the test.

In three alternating trials per build on Phoenix 2.0.101321 at 96 DPI, the original player and click-through sprite moved together. Each build had 288 opportunities at each deadline. All runs, including failed request deadlines, are included.

| Observation | Events alone | Events and short movement checks |
| --- | ---: | ---: |
| At 7 ms from the request | 286 / 288 | 285 / 288 |
| At 16 ms from the request | 287 / 288 | 287 / 288 |
| At 7 ms from the observed client move | 288 / 288 | 288 / 288 |
| At 16 ms from the observed client move | 288 / 288 | 288 / 288 |
| Per-run p95 after the client moved | 1.83–2.41 ms | 1.46–1.75 ms |
| Worst observed delay after the client moved | 6.04 ms | 2.24 ms |

The extra checks reduced the observed delay after Phoenix moved. They cannot make Phoenix process a command sooner. These are window rectangle samples from one PC. A physical drag, display timing and multi-monitor changes remain unverified. See [the idle and movement profile](PERFORMANCE.md#movement-observer) for CPU costs.

One subsequent packaged run missed a seven-millisecond sample for the sprite. The player matched all 96 early samples, the sprite matched 95, and both matched at 16 ms. The longest measured lag behind the client was 7.25 ms.

The revised observer requests above-normal scheduling for the position-only thread. The script and painting threads keep their usual scheduling. Three runs of this revision matched both deadlines on both clocks for all 288 scripted moves. The per-run p95 from client movement to joint alignment was 1.22–1.42 ms. The maximum was 1.75 ms. These are separate observations on one machine. They cannot establish the same timing on another installation.

A v0.1.32 candidate later missed the joint seven-millisecond deadline on three of 480 moves. In one sample, the sprite had still not caught up 16 ms after Phoenix moved. The other 479 samples met both deadlines relative to Phoenix. In one of the request misses, Windows first reported the new Phoenix position after 15.27 ms and both layers then followed within 0.89 ms. The test restored the original window bounds in every run.

A separate [late-frame regression](PERFORMANCE.md#a-late-frame-at-the-end-of-a-drag) exposed a case where a panel could return to an old position after the last window event. Version 0.1.32 adds a bounded correction for that case. The timing data alone cannot tell us whether it caused the first miss.

Three live runs of the corrected build on Phoenix 2.0.101321 at 96 DPI measured both layers in place within 7 ms of the observed client movement on all 288 steps. The longest observed delay after Phoenix moved was under 3.08 ms. Measured from the request, 285 of 288 met 7 ms and all 288 met 16 ms. Two runs failed the strict 7 ms requirement. All three restored the starting bounds. These tests use scripted movement and a muted local Windows player.

### Plugin movement in Phoenix 2.0.101321

On December 14, a Windows x64 preview connected to a real Phoenix window. An unchanged SpotifyControls import rendered a 317 × 156 panel using two muted Windows test players. In a stationary sample, all 3,327 opaque, bright plugin pixels matched the displayed pixels within four levels per RGB channel. The worker's old layered window was hidden and its input window stayed available. Pause, seek, resume, source persistence, retirement and explicit reconnect passed. The unselected player kept playing.

In a separate motion run the test moved the window in five-pixel horizontal and three-pixel vertical steps, checked its position, waited for a compositor flush and compared the visible panel with the worker bitmap. **420 of 421 samples** matched at least 90% of the selected pixels. One sample missed during a short sequence around a source transition. The test restored the original window position. This is an engineering measurement on one desktop, with simulated moves and muted media. Physical drag latency, hit targets mid-drag, real Spotify playback and mixed-DPI transitions remain unverified.

The extracted 0.1.25 candidate passed **384 of 384** samples, followed by **333 of 333** after leaving the renderer idle long enough to release its graphics device. Of those 717 samples, 676 were away from the starting position. At least 98% of the selected pixels matched in every sample. A further attempt stopped before sampling because the worker had already disconnected. The final standalone marker test reported 539 samples, none missing and a maximum gap of 0 px.

The [connection test](VENCORD_COMPAT.md#client-owned-directcomposition-test) separately checks automatic fallback and reconnection on a test window. Native voice and channel layout remain unchanged.

### Original player with imported CSS

The [native theme compiler](../native/desktop/theme_compiler.cpp) applied local snapshots of ClearVision, Frosted Glass, midnight and system24 to the same original component in a 320 px window. The worker paused a silent local player and captured the baseline, styled result and reset. Each sheet changed pixels. Reset restored the original image byte for byte in all four trials. The system24 sample changed the height from 156 to 145 px. The other three retained the original height. The [shared Quick CSS example](GETTING_STARTED.md#give-plugin-panels-a-shared-palette) passed the same check.

The compiler forwarded 863 selectors to the ClearVision trial, 471 to Frosted Glass, 280 to midnight and 335 to system24. These counts include selectors that may never match this component. The checks measure the plugin surface only. They cannot establish full-theme compatibility or a visual match against Vencord.

- The [shared playback adapter](VENCORD_COMPAT.md#plugin-input-and-playback) now waits for a player response before completing a command. The source-import gate checks delayed approval, refusal and unsupported commands. The portable playback test checks the original component’s four callbacks against an owned Windows test player. Live Spotify shuffle, volume and repeat remain unverified.

- A fresh SpotifyControls import and the bundled copy both showed the track, artist and album [titles](LOCAL_PLUGINS.md#tooltips) from the upstream component in an isolated native window. Synthetic pointer input checked the delay, exact text, painted pixels and dismissal. An independent BetterDiscord fixture exercised static and bound calls, placement below a button, disabled hover, manual show and hide, detachment and worker shutdown. This does not verify mixed-DPI screens or reference-client appearance.

- In a separate native test window, the original SpotifyControls stylesheet expanded a 320 px wide panel from 124 to 156 px, then collapsed it to 124 px. The test checked an intermediate frame with Windows animations on, plus album artwork brightness and restoration using a muted test session. An independent BetterDiscord fixture checked opacity on overlapping children, reversals and timer shutdown. See [how to repeat the capture](VENCORD_COMPAT.md#panel-motion-and-visual-effects). Live Spotify behavior and a pixel comparison against Vencord remain unverified.

- [OnekoPlugin for BetterDiscord](../tests/fixtures/oneko-betterdiscord/) and the Vencord Oneko wrapper run unchanged in an isolated native window. Each test checks the offline asset, sprite transparency, shutdown and reactivation three times. The BetterDiscord wrapper runs without initializing React.
- The [BetterDiscord React and DOM tests](VENCORD_COMPAT.md#betterdiscord-rendering) use an independent fixture. The Vencord settings test declares its own account-panel wrapper and verifies it can update via a subscription. An undeclared method named `PanelWrapper` is ignored.

- On Phoenix 2.0.101321 at 96 DPI, a portable session showed Oneko at two positions near the window controls and Friends. Both frames belonged to the same JS worker. The installed engine and GIF matched the repo files byte for byte. That live run used the built-in engine. The wrapper test uses an isolated window.
- [SpotifyControls checks](VENCORD_COMPAT.md#reproduce-the-development-fixtures) use the original six upstream files. The native test checks text, cover art, five SVG icons, the timeline, timestamps and Windows mouse input. A second test changed the Pause icon color via CSS. The plugin’s own settings changed the previous-track action and applied its hover stylesheet. With the 320-pixel test width, the native window measured 124 pixels tall at rest and 156 on hover.
- In a separate live run against Phoenix 2.0.101321 at 96 DPI, Windows reported the account group at (6, 967) with size 317 × 58. The panel occupied (6, 812) through (323, 967). The original controls paused an owned silent player, sought to 0:30 of 2:00 and resumed. The layer disappeared after the session ended. This was a development probe with test artwork. Actual Spotify playback, pixel parity against the reference, integration into the sidebar layout, other locales and other scales remain open.
- [Account-panel scaling](VENCORD_COMPAT.md#placement-in-phoenix) was tested with the original SpotifyControls source import and a muted Windows player. The same isolated window rendered at 400 × 195, 480 × 234, 640 × 312 and 320 × 156 pixels. Cover clicks expanded and restored the artwork at every scale. At 150% the paused player confirmed a seek to 30 seconds and a drag to 90 seconds. The live 96 DPI test checked the cover toggle and the account row. Physical multi-monitor scaling remains open.
- [Keyboard input](VENCORD_COMPAT.md#plugin-input-and-playback) was tested with synthetic Windows messages. The original player exposed its SVG button labels and timeline through Windows accessibility. An independent BetterDiscord script canceled Enter and handled Space in a separate worker. A background probe could not obtain foreground focus over Phoenix. A user-initiated focus transfer and screen reader testing remain open.
- Quick CSS changed the background and original SVG colors in an existing SpotifyControls import over Phoenix 2.0.101321. The original Pause callback stopped playback on a muted test session. Clearing the rules restored the background on the same window. A separate worker test applied 30 edits to a BetterDiscord plugin, checked the final height and restored the starting layout. No actual Spotify account was used.
- [Timeline input](VENCORD_COMPAT.md#sliders-and-input-timing) uses the plugin’s own seek callbacks and stylesheet. In six consecutive checks on Phoenix 2.0.101321 at 96 DPI, clicking the original slider at the middle of a 317-pixel panel moved the paused, silent Windows player to 60,205 ms of 120,000 ms. BetterPhoenix reported the same position. A separate check loaded the full repository and verified both clock labels against the original formatting, `01:00` and `02:00`. The handle appeared on hover and the fill changed from light gray to green. Moving the pointer away restored every pixel of the paused frame. This test used synthetic mouse messages. Spotify service playback and a reference-client comparison remain open.
- A separate 100-event run on a 320-pixel test panel measured 2.88 ms median, 3.59 ms p95 and 4.59 ms p99 from hover message to successful layer update. That measurement excludes display composition, hardware input and scanout. It covers a single worker on this machine. The full performance comparison in [PLAN.md](../PLAN.md) remains open.
- [Plugin-owned menus](VENCORD_COMPAT.md#plugin-owned-context-menus) work in the native test host. A separate development probe ran the previous preview’s unchanged SpotifyControls import against Phoenix 2.0.101321 at 96 DPI with an owned silent session. Right-clicking the cover at (27, 26) on the 317 × 155 panel opened a 240 × 141 popup there. The probe verified artwork pixels and dismissal. Song and artist IDs, live link handling and visual comparison with the reference client remain unverified.
- SpotifyCrack is unsupported. Its Webpack patches have no corresponding target in this host.

## Preliminary idle comparison

See [Windows idle measurements](PERFORMANCE.md) for the grouped sampler, its limitations, and the five-minute v0.1.20 observation. The earlier comparison below covered only the main process.

One 45-second run per configuration followed a 12-second warm-up in a freshly opened Phoenix session. The manager was closed. The themed runs used the same test image at 100% background and 0% panel opacity. Counters cover the main client process. CPU is the average percentage of one logical core. Memory is the median of 46 readings in MiB. Process write bytes include unrelated Discord activity and are not a disk trace.

| Configuration | CPU | Private | Working set | Write bytes |
| --- | ---: | ---: | ---: | ---: |
| Open Discord normally | 3.78% | 158.64 | 255.59 | 1,124,096 |
| Wallpaper, original status frequency | 4.27% | 160.28 | 260.12 | 2,117,081 |
| Wallpaper, coalesced status | 4.06% | 157.70 | 257.55 | 1,812,269 |

The status writer went from 20 changes over 7.03 seconds to three over 6.31 seconds between observed timestamps. It still sends new revisions and errors on the next check. The final CPU difference of +0.28 percentage points exceeds the proposed +0.2 target. A single run cannot establish a memory saving, attribute CPU changes to one optimization or pass the [performance gates](../PLAN.md#performance-gates-for-every-milestone). The longer alternating comparison, frame timing, GPU, input latency, wakeups and plugin workloads remain open.

## Plugin process sample

With the black theme, manager minimized and both plugins visible, four concurrent probes sampled 45 seconds after a 12-second warm-up. Both layers were still visible at the end. CPU time stayed below the counter resolution for all three BetterPhoenix processes. The sum of their median private memory readings was 7.63 MiB. Working sets can include shared pages. This does not measure added CPU or memory inside Phoenix.

| Process | CPU, one logical core | Median private MiB | Median working set MiB | Write bytes |
| --- | ---: | ---: | ---: | ---: |
| Manager | Below resolution | 2.98 | 19.69 | 0 |
| Local clock | Below resolution | 2.37 | 12.98 | 0 |
| Oneko | Below resolution | 2.28 | 13.59 | 0 |
| Phoenix | 4.30% | 157.99 | 256.95 | 455,551 |

## Verified public update to v0.1.28

On December 14, 2026, the original v0.1.20 and v0.1.27 managers independently discovered [v0.1.28](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.28) on startup. Both downloaded the single public ZIP and restarted. All eight installed program files matched a separate download. The test profiles kept the wallpaper, Quick CSS, plugin data and Vencord setting. The BetterDiscord plugin started a second time. Both tests used disposable installations.

The [release workflow](https://github.com/Ludoonus/BetterPhoenix/actions/runs/49259277382) produced a 2,524,183-byte ZIP with 11 files. The downloaded SHA-256 matched GitHub and the release notes. The [upgrade rehearsal](../scripts/check-upgrade.mjs) pins the prior release. The additional v0.1.20 check used its published size and digest in an isolated copy of the same rehearsal.

## Verified public update to v0.1.16

On 13 December 2026 the published v0.1.15 manager discovered [v0.1.16](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.16) on startup and restarted into a visible Windows app. All eight installed program files matched the independently downloaded archive. Seventeen profile files retained their hashes, the Vencord setting survived and the BetterDiscord startup count reached two. This used a disposable profile.

## Verified public update to v0.1.15

The published v0.1.14 manager found [v0.1.15](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.15) automatically on startup in an isolated Windows profile. It installed the single ZIP, restarted to a visible window, matched all eight updated files against an independent public download, and preserved 17 files. The pre-existing BetterDiscord plugin started again and the original Vencord setting was retained. The first hosted rehearsal of the legacy v0.1.4 updater timed out. [The full retry on the same tagged source](https://github.com/Ludoonus/BetterPhoenix/actions/runs/49123163304) passed both updater paths before publication.

The public ZIP passed the original plugin checks on Phoenix 2.0.101321. The SpotifyControls component handled pause, seek and resume using a test-owned silent Windows session. Across 100 events the 95th percentile from hover to native layer update was 3.35 ms. In a separate 20-second sample of the disconnected manager, peak private memory was 2.77 MiB and total CPU time was 15.6 ms with zero bytes written. These measurements exclude Discord frame timing and the full plugin workload.

## Verified public update to v0.1.14

The [Windows release](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.14) shipped as one ZIP. The published v0.1.13 manager checked GitHub at startup, downloaded the update and restarted in an isolated installation. All eight installed files matched the independent download. The test verified 17 preserved files, including the theme list, wallpaper, Quick CSS and plugin data. The plugin recovered its data on reactivation.

The first plugin shortcut run against the published ZIP failed during a theme file replacement. A second run passed. A separate test reproduced the failure by briefly keeping the destination open. Version 0.1.15 allows concurrent readers to share file replacement and retries short sharing conflicts. The test still requires an error if the destination remains inaccessible.

## Verified public update to v0.1.13

On December 13, 2026 the published v0.1.12 manager found [v0.1.13](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.13) on startup. The [Windows build](https://github.com/Ludoonus/BetterPhoenix/actions/runs/49108112049) published one ZIP of 2,262,669 bytes with SHA-256 `86b70b0aedc254d0ab5f1c062c1dfef9b2a5b19bf3d1670681b6cb1b39ac7e2c`. The updater restarted the test installation. All eight files matched a separate download. The theme, wallpaper, Quick CSS, Vencord setting and BetterDiscord data survived. The test confirmed the second plugin start and removal of staging files.

The public ZIP ran on Phoenix 2.0.101321 at 96 DPI. The original BetterDiscord demo opened its settings, received a switch change and reopened after restart. A separate worker test used a test-owned PNG to verify file selection and cancellation. Oneko, Quick CSS, dialogs, notices and toasts passed their live checks. The original SpotifyControls panel responded to 100 hover events in 2.58 ms at the median and 3.53 ms at the 95th percentile. Playback, seeking and pause used a silent Windows test player. Spotify service playback and matching every reference pixel remain open.

Over 20 seconds at idle after warmup, the published manager peaked at 2.69 MiB private memory and 18.13 MiB working set. It used 31.25 ms of CPU time and recorded no file writes. This sample covers the manager alone and excludes Phoenix and plugin workers.

## Verified public update to v0.1.12

On December 13, 2026 the published v0.1.11 app automatically downloaded [v0.1.12](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.12) from GitHub in a disposable Windows x64 profile. The [release build](https://github.com/Ludoonus/BetterPhoenix/actions/runs/49098822519) uploaded one ZIP, 2,227,605 bytes. Its SHA-256 was `2bba0d465881f5fcf525167dc3c2bc905c9265ed78d607db01e93fd81abafd57`. The restarted window appeared, all eight installed files matched an independent download, and the profile retained the wallpaper, Quick CSS, plugin data and Vencord setting. The BetterDiscord package started a second time.

The public ZIP ran against Phoenix 2.0.101321 at 96 DPI. Quick CSS applied and cleared, and Oneko stayed active across tray close and reopen. The original SpotifyControls component handled pause, seek and play with the muted Windows test player. For 100 hover events, median time to update the panel was 3.44 ms and p95 was 4.33 ms. Spotify itself and full visual parity remain unverified. The original NoReplyMention factory ran against a local action. Its live Discord connection remains unavailable.

In separate 20-second idle samples the released manager peaked at 2.75 MiB private memory (2.67 MiB on v0.1.11), with no measured file writes or handle growth. The sample excludes Phoenix and plugin workers. It is too short to predict long-session resource use.

## Verified public update to v0.1.11

On December 13, 2026, the published v0.1.10 manager automatically staged [v0.1.11](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.11) from GitHub in a disposable portable profile. The [update check](UPDATES.md#check-the-published-automatic-update) verified a visible desktop window after restart, all eight installed hashes, the saved wallpaper, Quick CSS, plugin data, a Vencord setting and a second BetterDiscord start. The sole uploaded ZIP matched GitHub’s SHA-256 of `045de0ba63c5270f049cf39ad3fa19206deb27120926fbe90ed5fa85a645aa71`.

The extracted app ran on Windows x64 with native Phoenix 2.0.101321 at 96 DPI. The current-page Quick CSS test checked a peer link, click-through and removal. The Oneko test checked placement, rescan, restart and cleanup. The original SpotifyControls component rendered artwork and handled pause, seek and play against a muted Windows test player. This leaves real Spotify playback and exact visual parity unverified. The original BetterDiscord NoReplyMention plugin patched and restored a test action twice. Live Discord replies remain unavailable.

## Verified public update to v0.1.7

The published v0.1.6 manager started with a fresh portable profile, checked GitHub automatically and staged [v0.1.7](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.7) without a manual check. The [Windows test](UPDATES.md#check-the-published-automatic-update) confirmed tamper rejection and used **Restart to update**. All eight installed hashes matched an independent download. The restarted app preserved the wallpaper, Quick CSS, settings and plugin data. The test enabled and disabled the saved plugin, checked its storage and verified updater cleanup.

The release contains one Windows ZIP (2,109,558 bytes). Its SHA-256 is `9177d81f636699b0b0a7775466f80e526db95b68e5292c170ca4207b78116d69`. The [release job](https://github.com/Ludoonus/BetterPhoenix/actions/runs/49045105555) built commit `2f3b7e364`.

## Upgrade rehearsal

The [Windows upgrade test](UPDATES.md#rehearse-an-upgrade-before-release) used the public v0.1.4 archive and a local 0.1.6 candidate. The old helper rejected a changed notice, then installed all eight verified files after restoration. The new manager reopened with the same named theme, background and opt-out. The test also seeded preview-format Quick CSS, a user package with the built-in Oneko ID and a stored value. The user package started disabled, recovered the value through `localStorage`, wrote a new value and stopped. The managed resources refreshed separately.

A regression check found a detached helper left behind on successful restart. The new manager waits on its update worker for the identified process to finish, verifies the completed transaction belongs to the current GUI and removes that temporary executable. A lookalike file survived. This run used local candidate responses. The public release channel was tested separately with v0.1.6 and v0.1.7.

## Build and manager measurements

On December 13, 2026, the [manager probe](../native/probe/manager_idle.cpp) sampled two fresh portable profiles with updates off and no active plugins. Each run settled for four seconds and sampled once per second for 20 seconds.

| Manager | Peak private memory | Peak working set | CPU time | Write bytes |
| --- | ---: | ---: | ---: | ---: |
| Published v0.1.11 | 2.64 MiB | 18.07 MiB | 0 ms | 0 |
| [Installed-plugin registry](https://github.com/Ludoonus/BetterPhoenix/commit/ca7f51376e42c27de13284035c3a0ae167517db0) | 2.71 MiB | 18.17 MiB | 15.625 ms | 0 |

Neither sample gained handles. These short runs measure only the manager. One CPU tick is too little to establish a trend. Measuring total overhead requires Phoenix and active workers under matched workloads.

The earlier panel preview ZIP had SHA-256 `f9111461b631dc75afc602854c76f0850d4586a4925511bd36c8a1de537ba0ec`. It is an unsigned development build with the existing 0.1.4 version. It passed 26 recorded native checks, including 80 GUI checks, hardware and WARP pixel readback, and 240 offline updater transaction assertions. The packaging check verified all 11 files, launched a clean extraction and confirmed the bundled Oneko files. Offline transactions do not establish an upgrade from a published release.

The plugin preview ZIP had SHA-256 `299403fd418defd72c39165b7ad511b227d65105c05e0a675fb42f8096e9673d`. It passed 26 checks including 100 GUI assertions. The portable UI test started WelcomeBack alongside Oneko, terminated the test-owned WelcomeBack worker, verified that Oneko continued and restarted the manager. WelcomeBack remained disabled and its saved start count survived. The bundle still reports 0.1.4 and is an unsigned local build.

An earlier extracted manager build took a separate 30-second idle sample after a five-second warm-up. With updates off, no enabled plugins and no connected client in its disposable workspace, private memory stayed between 2,568 and 2,600 KiB. Working set ranged from 16,756 to 16,776 KiB. The process held 186 handles and recorded zero write bytes. Process CPU time stayed below the counter resolution. This sample cannot establish the incremental cost of themed Discord.

To repeat after a default desktop build, run the following command from the checkout. It opens a fresh instance, writes CSV to standard output and cleans up its own test workspace. The last two numbers specify warm-up and sampling durations in seconds.

```powershell
rtk proxy .\build\desktop\manager-idle.exe .\build\desktop\dist\betterphoenix.exe .\build\desktop 5 30
```

For an already running native client, use the same probe with its process ID. The probe reads Windows process counters and leaves the client running. Collect the stock run after **Open Discord normally** and the themed run after **Connect Phoenix**, closing the manager before each run. Replace the example PID each time.

```powershell
rtk proxy .\build\desktop\manager-idle.exe --client 12345 60 300
```

For a live manager or one of its enabled workers, substitute `--manager` for `--client`. Use the PID of each `betterphoenix.exe` process and collect their counters concurrently.

Calculate percentage of one logical core by dividing the final cumulative CPU ticks in 100 ns units by elapsed milliseconds and then by 100. Repeat longer runs when the counter is too coarse.

The [local plugin example](LOCAL_PLUGINS.md) exercises a real package through the host with a test window. The test suite also interrupts an infinite loop, disables the affected package, verifies removal of the runtime and repeats enable and disable 100 times. Tests of fault recovery do not establish a security sandbox.

## Next acceptance tests

1. Repeat the palette and two-color wallpaper checks across more Phoenix builds. Measure the rail, sidebar and chat separately after scrolling, resizing, restarting and changing scale. Keep the visible check independent of the status file.
2. Verify a selectable, keyboard-accessible native control and a selected-row-only style with a same-colored negative control. Geometry or color alone cannot establish a semantic role.
3. Measure unmodified versus modified Phoenix under identical workloads. Record CPU, private memory, frame latency, input latency, idle wakeups and disk writes. Recheck frame traffic for each new plugin type.
4. Measure long-running JS workers and test recovery after storage failures. Native DLLs remain in process. Check Oneko across displays with different scale factors. Verify the original SpotifyControls layout, placement, pointer input and real provider behavior against the reference.
5. Exercise clean setup, updates, rollback and recovery on a separate Windows profile. Publish a signed-off preview only after the applicable release checks pass.
