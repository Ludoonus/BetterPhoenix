# Community add-on checks

BetterPhoenix checks every entry in a pinned [BetterDiscord store snapshot](https://api.betterdiscord.app/v3/store/addons). The [per-file report](COMMUNITY_COVERAGE.tsv) lists missing imports, compiler limits and empty translations alongside the results. The [source index](community-sources.json) contains public source URLs, immutable plugin and theme revisions, file sizes and hashes. The default source check never executes store plugin code.

Of 112 pinned themes, 89 produced some local styles and 16 more needed linked CSS. Across those runs, 80 themes supplied at least one mapped color and 14 declared a usable image source. These counts overlap. Image approval and the result on screen require separate checks.

## Reading the report

* **Plugins.** `metadata` checks discovery. `syntax` compiles the original CommonJS source with the same QuickJS parser used by the native worker. `mentions` flags literal references to common external libraries for triage. Startup, dependencies, interactions and cleanup need separate runtime tests. See the [Vencord runtime report](VENCORD_RUNTIME.tsv) for the separate pinned Vencord run.
* **Themes.** `local` compiles the original entry file. `linked` runs the same compiler with the available pinned imports. A dash means that path was not tested. `partial` means at least one color, image declaration, link or input treatment, or usable panel rule translated. A translated selector can still match no visible element. A declared wallpaper can still require a download. Compare the actual client before claiming visual parity.
* **Imports.** `missing` counts unavailable files in the captured reference graph, including URLs in inactive rules. `loaded` counts the imports the compiler actually used. If a linked run fails or produces nothing usable, the output columns describe the local version. The app still requires approval to load linked styles.
* **Output.** `colors` lists mapped native roles. `panels` gives the full selector count when the sheet fits. `limited:N` means N explicitly scoped add-on selectors survived alongside shared rules. `limited` means only shared rules fit. `edges` identifies link or text field overrides. `skipped` counts unsupported compiler mappings. A zero here does not imply a complete browser CSS implementation.

## In the app

Open **Discover → Browse BetterDiscord** to view test results. The manager matches the store ID, add-on type, source path and exact Git revision. The **Settings controls** filter excludes known library references. It asks whether Configure displayed a control while the plugin was disabled. A separate startup label stays visible alongside this result. Imports remain disabled until you decide to enable them. A new revision, another source or a local edit needs a separate check.

## Reproduce on Windows

From a source checkout with the [build prerequisites](../../README.md), run

```powershell
npm run build:desktop
npm run community:check -- --fetch
npm run community:check
```

The first check downloads the pinned files into `build/community`. It contacts only the public hosts in the index, refuses redirects and rejects changed bytes. Mutable CSS URLs can change or disappear. Keep a verified cache for repeatable runs. No network is needed to replay it. Pass `--cache PATH` or `--build-dir PATH` after `--` to use different snapshot or native build directories.

The command compares every row with the checked-in baseline. After a deliberate compiler change, run `npm run community:check -- --record`, inspect the table diff for lost mappings or regressions, then rerun the check without `--record`. Never refresh hashes just to pass a changed download. Regular `npm test` validates the pinned index, reports and comparison logic offline. The source cache and test programs are excluded from the desktop app.

## Optional plugin lifecycle run

The [BetterDiscord runtime table](BETTERDISCORD_RUNTIME.tsv) tracks the next step separately. For a trusted local copy of the pinned set, `npm run community:runtime` runs the original scripts in QuickJS. Running third-party code carries risk. Review the pins before opting in. This command never downloads code and is excluded from ordinary tests and releases.

Each original runs in two fresh native processes with separate disposable directories and an offscreen test window. One checks the lifecycle. The other opens settings with the plugin disabled and requests a normal close. There is no connected account, installed plugin library, automatic clipboard permission, network provider or persistent plugin profile. The runtime still enforces its execution and memory limits. A separate process does not constitute a security sandbox.

* `evaluate`, `start` and `stop` identify the first failing stage. `contract` indicates a missing lifecycle. The cause is a broad diagnostic category. The table does not include exception messages, source code or console text.
* `waiting` means startup returned with unresolved Webpack requests or menu subscriptions. A plugin can still run other actions. The isolated probe has no live Discord menus or command window. `pending` records the count before teardown.
* `completed` means the entry evaluated, startup and shutdown returned, and the probe observed no pending module searches or menu subscriptions at the end of startup. This does not test a live message, user action, settings dialog, visual effect or sustained background task. Plugins can swallow errors. `declared` only means a settings callback exists.
* The `panel` column measures **Configure** without calling the plugin’s `start()`. `controls` requires a visible native dialog, a second accessible target beyond Close and successful dismissal. `text` and `empty` distinguish windows without that second target. `evaluate` means the module failed to load. `absent` means the worker found no callable settings method. `rejected`, `layout` and `close` indicate failures to obtain a dialog, display it or retire it. No plugin control is activated.
* Treat every row in `mentions` with care. Many plugins run a library installer or diagnostic fallback when the dependency is absent. A callback completing on this path is insufficient evidence that the actual plugin ran.

Use `--cache`, `--build-dir` and `--record` in the same way as the source check. Each source retains its original bytes. A source filename that cannot safely be used as a single Windows command-line argument is represented by its numeric store ID.
