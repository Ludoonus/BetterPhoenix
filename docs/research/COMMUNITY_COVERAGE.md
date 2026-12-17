# Community add-on checks

BetterPhoenix checks every entry in a pinned [BetterDiscord store snapshot](https://api.betterdiscord.app/v3/store/addons). The [per-file report](COMMUNITY_COVERAGE.tsv) lists missing imports, compiler limits and empty translations alongside the results. The [source index](community-sources.json) contains public source URLs, immutable plugin and theme revisions, file sizes and hashes. The default source check never executes store plugin code.

Of 112 pinned themes, 90 produced some local styles and 18 more needed linked CSS. Across those runs, 96 themes supplied 447 mapped color roles in Dark mode and 28 offered a wallpaper. Four produced no translated styles. These counts overlap. Image approval and the result on screen require separate checks. The additional 14 offers came from app-wide backgrounds, including generated boxes. Thirteen supplied an image and one supplied a gradient. The other 14 offers kept their original type.

The [native check](../../native/desktop/theme_compiler.cpp) also turns on each successfully compiled layer, then adds a personal style with three ordinary selectors, including one inside a media query. Each selector must survive exactly once within the worker’s byte and selector limits. This passed for 112 local files and 87 linked copies. Four further linked copies exceeded the size limit. The probe does not contribute to the coverage table.

The development build after v0.1.56 retains **33,666 panel selectors**. Compared with [70bf1b5](https://github.com/Ludoonus/BetterPhoenix/commit/70bf1b50b05a143001e1b4aa05f741121264c2f2), 58 themes gained 411 selectors in total. All 108 translated stylesheets kept their previous rule headers in order. The compiler skipped 703 fewer mappings across 73 themes. The Windows settings form still showed pixel changes for 92 themes and returned to its original pixels after removal.

Of the 108 translated sheets, 74 used WebKit scrollbar selectors and 56 kept at least one in the compiled panel CSS. A separate scrolling-list test comparing the two compilers’ output changed drawing commands for 21 themes. [The panel tests](../../tests/panel-motion.test.mjs) cover both axes, popup menus, clipping and hidden bars. These results apply to plugin surfaces. Phoenix owns the main channel list and chat scrollbars.

The compiler fits imported scrollbar styles after other theme rules within the existing 1,024-selector and 96 KiB limits. This kept all 1,018 ClearVision selectors and 750 Dark Matter selectors. Their extra scrollbar rules did not fit. [Quick CSS](../GETTING_STARTED.md#quick-css-and-plugins-in-the-new-preview) keeps priority.

In v0.1.55 the panel compiler retained 33,255 selectors, up by 1,787 across 56 themes from v0.1.54. No theme lost selectors. Across 81 themes it skipped 1,851 fewer mappings. The test form below gives a separate measure of visible changes.

In v0.1.54 the panel compiler retained 31,468 selectors, up by 185 across 24 themes from v0.1.53. No theme lost selectors. Across 75 themes it skipped 1,437 fewer mappings. The original settings-panel fixture matched rules from 107 of the 108 translated sheets and changed pixels for 91. Those results cover the test panel alone.

In v0.1.53 the same 112 pinned themes retained 31,283 panel selectors compared with 31,232 in v0.1.52. Eighteen themes gained selectors and none lost any. The compiler skipped 649 fewer mappings across 63 themes. The comparison includes the selectors retained in limited sheets. Counts of selectors and rule blocks differ because a rule can contain a list of selectors.

In the v0.1.52 comparison, 48 themes retained more rule blocks for plugin panels. The 108 translated stylesheets kept all 21,259 blocks from v0.1.51 in order and added 195. This comparison counts a selector once per comma-separated list and preserves repeated rules elsewhere in the cascade. The raw selector count can fall when the same selector appeared twice in one list. Of those 108 stylesheets, 75 fit and 33 reached the panel limit. The [pixel test](../../native/desktop/core_tests.cpp) checks generated labels, click delivery, theme ordering, pausing and restoring personal styles on a local plugin.

The [four-mode report](COMMUNITY_MODES.tsv) compares the same sources under Dark, Light, Darker and Midnight. Of 108 translated sheets, 42 produced different palettes between modes. The modes mapped 447, 398, 441 and 441 color roles respectively. A role counts once per theme and mode, with a maximum of eight. Comparing modes does not show whether the panel layout matches the original.

The optional `--paint` check applies each translated stylesheet to the same native plugin settings form. Of 108 sheets, 107 matched an element and 92 changed visible pixels. The original pixels returned after removal. A theme can target elements absent from the form, or set a value the form already uses. These results cannot predict the look of the rest of Discord.

## Reading the report

* **Plugins.** `metadata` checks discovery. `syntax` compiles the original CommonJS source with the same QuickJS parser used by the native worker. `mentions` flags literal references to common external libraries for triage. Startup, dependencies, interactions and cleanup need separate runtime tests. See the [Vencord runtime report](VENCORD_RUNTIME.tsv) for the separate pinned Vencord run.
* **Themes.** `local` compiles the original entry file. `linked` runs the same compiler with the available pinned imports. A dash means that path was not tested. `partial` means at least one color, image declaration, link or input treatment, or usable panel rule translated. A translated selector can still match no visible element. A declared wallpaper can still require a download. Compare the actual client before claiming visual parity.
* **Imports.** `missing` counts unavailable files in the captured reference graph, including URLs in inactive rules. `loaded` counts the imports the compiler actually used. If a linked run fails or produces nothing usable, the output columns describe the local version. The app still requires approval to load linked styles.
* **Output.** `colors` lists mapped native roles. `panels` gives the full selector count when the sheet fits. `limited:N` means N selectors targeting add-ons or standard controls survived alongside shared rules. `limited` means only shared rules fit. `edges` identifies link or text field overrides. `skipped` counts unsupported compiler mappings. A zero here does not imply a complete browser CSS implementation.

## In the app

Open **Discover → Browse BetterDiscord** to view test results. The manager matches the store ID, add-on type, source path and exact Git revision. The **Settings controls** filter includes 59 ordinary editors and 30 verified library-backed editors. The latter require the settings provider to initialize the original plugin class and render its panel. An installer prompt cannot qualify on its own. A separate startup label stays visible alongside this result. Imports remain disabled until you decide to enable them. A new revision, another source or a local edit needs a separate check.

## Reproduce on Windows

From a source checkout with the [build prerequisites](../../README.md), run

```powershell
npm run build:desktop
npm run community:check -- --fetch
npm run community:check
npm run community:check -- --modes --paint
```

The first check downloads the pinned files into `build/community`. It contacts only the public hosts in the index, refuses redirects and rejects changed bytes. Mutable CSS URLs can change or disappear. Keep a verified cache for repeatable runs. No network is needed to replay it. Pass `--cache PATH` or `--build-dir PATH` after `--` to use different snapshot or native build directories.

The index records 344 stylesheet links. The cache holds 315 verified responses. The other entries cover 25 missing files and four unavailable HTTP responses. The checker runs the native `theme-compiler --imports` reader to compare the original local and linked stylesheets against their recorded links, including relative URLs. A changed link requires review.

The command compares every row with the checked-in baseline. After a deliberate compiler change, run `npm run community:check -- --modes --record`, inspect the table diff for lost mappings or regressions, then rerun the check without `--record`. Never refresh hashes just to pass a changed download. Regular `npm test` validates the pinned index, reports and comparison logic offline. The source cache and test programs are excluded from the desktop app.

## Optional plugin lifecycle run

The [BetterDiscord runtime table](BETTERDISCORD_RUNTIME.tsv) tracks the next step separately. For a trusted local copy of the pinned set, `npm run community:runtime` runs the original scripts in QuickJS. Running third-party code carries risk. Review the pins before opting in. This command never downloads code and is excluded from ordinary tests and releases.

Each original gets a separate process for the lifecycle and another for its disabled editor. A local command provider can record a draft registration. When that happens, a fresh native worker tests eight synthetic selections and, if no menu action appeared, a typing example. These checks use a disposable directory and an offscreen window without a connected account, installed library, automatic clipboard permission, network provider or persistent profile. Execution and memory limits still apply. A separate process does not constitute a security sandbox.

* `evaluate`, `start` and `stop` identify the first failing stage. `contract` indicates a missing lifecycle. The cause is a broad diagnostic category. The table does not include exception messages, source code or console text.
* `waiting` means startup returned with unresolved Webpack requests or menu subscriptions. `pending` records the count before teardown.
* `draft` means the worker registered and removed a local draft command and either added an enabled item to a sample menu or changed the text committed in a fresh field. Each menu must show a visible native popup and a nonempty item with measurable bounds and a different label or ID from the defaults. `registered` means the draft registration succeeded without either result. The visibility test never selects a menu command.
* `completed` means the entry evaluated, startup and shutdown returned, and the probe observed no pending module searches or menu subscriptions at the end of startup. This does not test a live message, user action, settings dialog, visual effect or sustained background task. Plugins can swallow errors. `declared` only means a settings callback exists.
* The `panel` column measures **Configure** without calling the plugin’s `start()`. `controls` requires a visible native dialog, a second accessible target beyond Close and successful dismissal. `switch-controls` also requires a named, enabled switch with a unique label in that panel. This lets an editor qualify for a switch trial even when release notes mention a former library. The startup label still records the reference. `library-controls` adds verification that the library settings provider initialized the original editor. `text` and `empty` distinguish windows without that second target. `evaluate` means the module failed to load. `absent` means the worker found no callable settings method. `rejected`, `layout` and `close` indicate failures to obtain a dialog, display it or retire it. No plugin control is activated.
* A literal library reference in `mentions` can also appear in a changelog. The built-in provider implements a subset of [BDFDB menu helpers](https://github.com/mwittrien/BetterDiscordAddons/blob/master/Library/0BDFDB.plugin.js#L4289-L4346) and settings APIs. Live workers that require unavailable component patches report a missing connection.

The samples cover ordinary text, a user mention, an emoji, a server link, a channel link, an image URL, a web link and a role mention. ChatAliases, GoogleSearchReplace and LinkConverter changed the menu for all eight. UserNotes added an action for a user. foreignCopyHandler and StreamingChannels changed the channel menu. WriteUppercase changed text on commit. Run `npm run community:runtime -- --library-menus` separately to check the original search request, note save and removal, alias creation and preview, and capitalization in a fresh draft. The checks capture links locally and leave the original sources unchanged.

Use `--cache`, `--build-dir` and `--record` in the same way as the source check. Each source retains its original bytes. A source filename that cannot safely be used as a single Windows command-line argument is represented by its numeric store ID.

## Test a setting

The [settings report](BETTERDISCORD_SETTINGS.tsv) records the store ID, name, source SHA-256 and outcome. The optional trial focuses the first enabled switch with a unique accessible name in a fresh profile, presses Enter, checks the new state, closes the window and starts a new worker with the same data. A second trial tests running plugins with a declared settings method and a completed ordinary or draft lifecycle. Fourteen of those lacked tested controls while disabled. Two of them retained a change while running.

| One switch per eligible editor | Disabled | Running |
| --- | ---: | ---: |
| Retained the change | 41 | 20 |
| No eligible switch | 32 | 23 |
| Reset after reopening | 12 | 3 |
| Did not show the change | 6 | 1 |
| Startup dialog remained open | 0 | 3 |
| Could not start in the switch trial | 0 | 1 |
| Editor rejected | 0 | 4 |
| Total | 91 | 55 |

A dash means that mode was ineligible. The columns overlap. A reset can mean that a plugin loads data only on startup or exits early when a Discord service is missing. A passed switch tells you about one interaction on that revision. Other controls and live behavior require independent verification.

To reproduce after reviewing the pinned plugins, run `npm run community:runtime -- --switches`. Adding `--artwork-plugin 1573` exercises the original artwork-to-palette path with two locally generated images. No account is connected. To refresh both tables intentionally, add `--record`, review the changes and replay without that flag.
