# Community add-on checks

BetterPhoenix checks every entry in a pinned [BetterDiscord store snapshot](https://api.betterdiscord.app/v3/store/addons). The [per-file report](COMMUNITY_COVERAGE.tsv) lists missing imports, compiler limits and empty translations alongside the results. The [source index](community-sources.json) contains public source URLs, immutable plugin and theme revisions, file sizes and hashes. The default source check never executes store plugin code.

Of 112 pinned themes, 90 produced some local styles and 18 more needed linked CSS. Across those runs, 96 themes supplied 447 mapped color roles in Dark mode and 28 offered a wallpaper. Four produced no translated styles. These counts overlap. Image approval and the result on screen require separate checks. The additional 14 offers came from app-wide backgrounds, including generated boxes. Thirteen supplied an image and one supplied a gradient. The other 14 offers kept their original type.

The [native check](../../native/desktop/theme_compiler.cpp) also turns on each successfully compiled layer, then adds a personal style with three ordinary selectors, including one inside a media query. Each selector must survive exactly once within the worker’s byte and selector limits. This passed for 112 local files and 87 linked copies. Four further linked copies exceeded the size limit. The probe does not contribute to the coverage table.

In the v0.1.52 comparison, 48 themes retained more rule blocks for plugin panels. The 108 translated stylesheets kept all 21,259 blocks from v0.1.51 in order and added 195. This comparison counts a selector once per comma-separated list and preserves repeated rules elsewhere in the cascade. The raw selector count can fall when the same selector appeared twice in one list. Of those 108 stylesheets, 75 fit and 33 reached the panel limit. The [pixel test](../../native/desktop/core_tests.cpp) checks generated labels, click delivery, theme ordering, pausing and restoring personal styles on a local plugin.

The [four-mode report](COMMUNITY_MODES.tsv) compares the same sources under Dark, Light, Darker and Midnight. Of 108 translated sheets, 42 produced different palettes between modes. The modes mapped 447, 398, 441 and 441 color roles respectively. A role counts once per theme and mode, with a maximum of eight. Comparing modes does not show whether the panel layout matches the original.

The optional `--paint` check applies each translated stylesheet to the same native plugin settings form. Of 108 sheets, 107 matched an element and 91 changed visible pixels. The original pixels returned after removal. A theme can target elements absent from the form, or set a value the form already uses. These results cannot predict the look of the rest of Discord.

## Reading the report

* **Plugins.** `metadata` checks discovery. `syntax` compiles the original CommonJS source with the same QuickJS parser used by the native worker. `mentions` flags literal references to common external libraries for triage. Startup, dependencies, interactions and cleanup need separate runtime tests. See the [Vencord runtime report](VENCORD_RUNTIME.tsv) for the separate pinned Vencord run.
* **Themes.** `local` compiles the original entry file. `linked` runs the same compiler with the available pinned imports. A dash means that path was not tested. `partial` means at least one color, image declaration, link or input treatment, or usable panel rule translated. A translated selector can still match no visible element. A declared wallpaper can still require a download. Compare the actual client before claiming visual parity.
* **Imports.** `missing` counts unavailable files in the captured reference graph, including URLs in inactive rules. `loaded` counts the imports the compiler actually used. If a linked run fails or produces nothing usable, the output columns describe the local version. The app still requires approval to load linked styles.
* **Output.** `colors` lists mapped native roles. `panels` gives the full selector count when the sheet fits. `limited:N` means N selectors targeting add-ons or standard controls survived alongside shared rules. `limited` means only shared rules fit. `edges` identifies link or text field overrides. `skipped` counts unsupported compiler mappings. A zero here does not imply a complete browser CSS implementation.

## In the app

Open **Discover → Browse BetterDiscord** to view test results. The manager matches the store ID, add-on type, source path and exact Git revision. The **Settings controls** filter includes 54 ordinary editors and 28 verified library-backed editors. The latter require the settings provider to initialize the original plugin class and render its panel. An installer prompt cannot qualify on its own. A separate startup label stays visible alongside this result. Imports remain disabled until you decide to enable them. A new revision, another source or a local edit needs a separate check.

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

Each original runs in two fresh native processes with separate disposable directories and an offscreen test window. One checks the lifecycle. The other opens settings with the plugin disabled and requests a normal close. There is no connected account, installed plugin library, automatic clipboard permission, network provider or persistent plugin profile. The runtime still enforces its execution and memory limits. A separate process does not constitute a security sandbox.

* `evaluate`, `start` and `stop` identify the first failing stage. `contract` indicates a missing lifecycle. The cause is a broad diagnostic category. The table does not include exception messages, source code or console text.
* `waiting` means startup returned with unresolved Webpack requests or menu subscriptions. A plugin can still run other actions. The isolated probe has no live Discord menus or command window. `pending` records the count before teardown.
* `completed` means the entry evaluated, startup and shutdown returned, and the probe observed no pending module searches or menu subscriptions at the end of startup. This does not test a live message, user action, settings dialog, visual effect or sustained background task. Plugins can swallow errors. `declared` only means a settings callback exists.
* The `panel` column measures **Configure** without calling the plugin’s `start()`. `controls` requires a visible native dialog, a second accessible target beyond Close and successful dismissal. `library-controls` adds verification that the library settings provider initialized the original editor. `text` and `empty` distinguish windows without that second target. `evaluate` means the module failed to load. `absent` means the worker found no callable settings method. `rejected`, `layout` and `close` indicate failures to obtain a dialog, display it or retire it. No plugin control is activated.
* Treat every row in `mentions` with care. Many plugins run a library installer or diagnostic fallback when the dependency is absent. A callback completing on this path is insufficient evidence that the actual plugin ran.

Use `--cache`, `--build-dir` and `--record` in the same way as the source check. Each source retains its original bytes. A source filename that cannot safely be used as a single Windows command-line argument is represented by its numeric store ID.

## Test a setting

The [settings report](BETTERDISCORD_SETTINGS.tsv) records the store ID, name, source SHA-256 and result for each eligible plugin. The optional test opens a fresh profile, focuses the first enabled switch with a unique accessible name, presses Enter, verifies that the state changed, closes the window and starts a new worker with the same temporary data. It checks that the same switch reopens with the new value. A separate trial starts and stops each plugin that declared settings and completed its ordinary lifecycle without a known library reference. It includes 14 whose disabled editors lacked controls. Two of those retained a change while running.

| One switch per eligible editor | Disabled | Running |
| --- | ---: | ---: |
| Retained the change | 39 | 11 |
| No eligible switch | 30 | 20 |
| Reset after reopening | 11 | 3 |
| Did not show the change | 4 | 1 |
| Startup dialog remained open | 0 | 2 |
| Editor rejected | 0 | 5 |
| Total | 84 | 42 |

A dash means that mode was ineligible. The columns overlap. A reset can mean that a plugin loads data only on startup or exits early when a Discord service is missing. A passed switch tells you about one interaction on that revision. Other controls and live behavior require independent verification.

To reproduce after reviewing the pinned plugins, run `npm run community:runtime -- --switches`. Adding `--artwork-plugin 1573` exercises the original artwork-to-palette path with two locally generated images. No account is connected. To refresh both tables intentionally, add `--record`, review the changes and replay without that flag.
