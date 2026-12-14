# Measure Windows performance

The developer build includes a [read-only process sampler](../native/probe/manager_idle.cpp). It measures processes you select. It does not restart Discord, enable a plugin, change the theme or send input. The sampler and these scripts are development tools. Users of the portable ZIP do not need them.

## Capture one run

1. Follow the [build instructions](GETTING_STARTED.md#build-from-source) and run `npm run build:desktop`. The probe uses the same checked Windows build as the app.
2. Use Task Manager’s **Details** tab to identify the native Phoenix PID and any running BetterPhoenix processes. The manager and workers use the same executable name. Identify the manager before enabling plugins, then record the IDs of the workers that appear. Check again after a restart.
3. Keep the client visible in the same channel and window position. For an idle plugin comparison, pause playback, leave the pointer stationary and close the editor to the tray. Include the tray process in the sample.
4. Run one of the examples with your current process IDs. Change `desk-a` to a label for your test conditions. Each capture waits 60 seconds and measures 300 seconds by default.

```powershell
npm run perf:idle -- --workload stock --fixture desk-a --client 1234
npm run perf:idle -- --workload theme --fixture desk-a --client 5678
npm run perf:idle -- --workload plugins --fixture desk-a --client 9012 --manager 3456 --worker 7890 --worker 4567
```

Use **stock** after starting Phoenix normally with BetterPhoenix closed. Use **theme** with only the renderer active and the manager fully closed. Use **plugins** for the whole running set. For a separate editor measurement use `--workload manager --manager 3456`. The default **observe** label is useful for diagnosing an existing setup.

Use `--warmup 2 --seconds 30` for a short diagnostic run. Use `--test-dir build/native/your-build` if the probe is in a separate project build. The command samples up to 32 processes for up to one hour. A disappearing process, an unrelated executable or a duplicate PID invalidates the run.

## Read the result

The command prints a summary and creates a new `build/desktop/measurements/idle-XXXXXX` folder. Keep `request.json`, `samples.csv` and `result.json` together. A failure leaves `failure.json` and may include partial samples. Reports include process IDs and timing information. They contain no Discord messages, clipboard contents or account identifiers.

- CPU is the change in kernel and user time divided by elapsed time, as a percentage of one logical core. A short zero reading can reflect timer resolution. Cycle counts are separate and do not convert directly into seconds.
- Private memory, working set, handles and GDI and USER object counts are summed per sample before computing medians and peaks. Summing working sets can double-count shared pages.
- The sampler collects dedicated and shared GPU memory for the selected PIDs when Windows publishes them. A missing reading appears as `-1` in the CSV and `null` in the summary. If any member is missing a reading, the group total for that counter is unavailable.
- Process I/O includes transfers that do not reach disk. Use a separate trace for physical writes, wakeups or presentation latency. The maximum collection span and scheduling error describe the timing of the sampler.
- The sampler verifies executable names and the native Phoenix folder. It cannot confirm the active theme, identify unlisted workers, distinguish worker roles automatically or prove that all test conditions match.

## Compare five alternating pairs

Use the same machine, client build, driver, power profile, display, refresh rate, channel fixture, image and startup conditions. Record these details alongside the receipts. Keep cold and warm starts separate. Alternate five stock runs with five runs of one modified configuration. Supply the ten generated folder names in chronological order.

```powershell
npm run perf:compare -- idle-000001 idle-000002 idle-000003 idle-000004 idle-000005 idle-000006 idle-000007 idle-000008 idle-000009 idle-000010
```

The comparison checks the raw CSV hashes, process sets, fixture label, probe hash, OS, architecture, durations, order and timing. It recomputes the metrics and prints each modified-minus-stock difference and the range and median of the five differences. The output does not automatically certify any [performance gate](../PLAN.md#performance-gates-for-every-milestone). Review outliers and missing data before drawing conclusions.

## Repository imports

Each Vencord ZIP keeps up to 2 MiB of translated source for shared modules while the archive is open. Closing it releases those strings. Folders are always read again so edits take effect immediately. Every import still reads and checks the source, resolves its dependencies and computes its permissions separately. Workers never share JavaScript state.

On December 14, 2026, a Windows x64 compile-only run of all 168 pinned entries took 53.49 seconds before reuse and 19.24 seconds with reuse. All 168 generated scripts had identical SHA-256 hashes across the two runs. This single comparison measures batch compilation. It does not measure plugin startup or display latency.

Small imports retain the 1.8-second compiler limit. Graphs that load at least 32 files and more than 256 KiB can take up to 3.6 seconds, depending on the amount read. The limit on code running inside a plugin is unchanged.

## Plugin lifecycles

Build and package the Windows app from one checkout. Use the matching probes and a desktop with hardware D3D11. These checks create their own test windows and portable profiles. They do not need a Discord account.

~~~powershell
npm run build:desktop
npm run package:desktop
npm run package:check -- --check-visuals --restart-workers
~~~

**Separate processes.** The [restart test](../native/probe/packaged_restarts.inc) keeps an offscreen composition host alive while the manager test launches five warmups and 100 fresh workers from the extracted executable. Each runs the bundled sprite. The probe checks the executable path, a committed frame, a normal exit code and removal of the worker window and visual before continuing. A second matching window fails the test. The host must release the cached visual group at both idle boundaries and exit cleanly at the end.

The timing starts before launch. `process_first_frame_ms` ends when the test sees the separate window hidden after the renderer acknowledges a frame. `status_ms` ends when the worker reports attachment on its existing timer. The probe checks about every 10 ms. Neither timing measures monitor scanout, physical drag latency or the manager’s next repaint.

The two resource rows separate the manager probe from the graphics host. The manager must end within three handles and 8 MiB of its initial private memory reading, with no increase in USER or GDI objects. Peaks are post-exit samples. Graphics host counts are diagnostic. During calibration, its GUI thread count could increase with the USER count while the same three windows remained. The test checks actual visual retirement independently.

**Settings in one process.** Follow [Verify the repository ZIP](VENCORD_COMPAT.md#verify-the-repository-zip) and include `--inspect-runtime` for the short check or `--soak-runtime` for one hour. Five warmups and 100 separate JavaScript runtimes execute the original SpotifyControls settings code in one probe. `runtime_ms` covers runtime creation and plugin startup. `panel_ms` covers opening the panel. The same resource limits apply to this process. The hour run also rejects a frame produced while the test window is hidden.

A separate test process reads the offscreen dialog through Windows UI Automation and Microsoft Active Accessibility before the baseline and at sessions 50 and 100. The probe checks the reader’s exit and records the initial change in the worker’s resources separately. In a paired 140-second trial with the earlier probe, the untouched process stayed at 155 handles. Reading the test dialog with UI Automation raised the second process from 155 to 210. That late initialization failed the check. Each close must immediately destroy the panel, its backdrop and the worker timer window. The test fails on a GDI increase or private memory growth above 8 MiB at any cleanup sample. It records raw counts at shutdown. When Windows still has additional USER objects or handles, the test keeps processing messages for up to 150 seconds and checks the original limits again. The reported workload time excludes this interval. The worker also counts its own native accessibility providers separately. The external reader must exercise at least four providers and release every one. The portable verifier checks the two counts in the output as well as the process-wide resource limits.

In a 185-second run, all 100 panels resumed after hiding with no hidden frames. At the final close USER objects had risen from nine to eleven. The count returned to nine after 83 seconds. The worker created and released 20 accessibility providers. The separate `windows_idle` line reports the delay and the final Windows counts. This measurement used a development build with the provider counter.

## Movement observer

The [separate-window movement results](IMPLEMENTATION_STATUS.md#fallback-movement-while-dragging) compare Windows event delivery with short position checks during movement. One diagnostic fixture used two per-pixel windows, a separate offscreen client process and 300 position changes per run. It sampled just the worker thread with Windows thread times and cycle counters. The windows never re-rendered their contents.

| Measurement | Events alone | Events and one-shot timer |
| --- | ---: | ---: |
| Aligned at the end of each scripted step | 300 / 300 | 300 / 300 |
| Follower CPU during movement, one logical core | 1.40% | 2.46% |
| Measured thread cycles in 5 s before movement | 0 | 0 |
| Measured thread cycles in 5 s after settling | 0 | 0 |

A separate run of the revision that raises the sleeping observer thread's scheduling priority measured 3.45% of one logical core during 300 moves over 4.53 seconds. Both five-second idle periods recorded zero thread cycles. Every scripted step ended with both windows aligned. Windows thread CPU time has coarse resolution in a short run.

These short tests isolate the movement thread. Total application CPU, power usage, animated plugin work and the cost of moving Phoenix itself require separate measurements. The [native cutoff test](../native/plugins/compat/layer_motion_tests.hpp) deliberately misses a notification, checks that the timer catches the move, and then verifies that duplicate events leave the timer stopped.

## Observed on December 14, 2026

An installed v0.1.20 preview with one worker and Phoenix 2.0.101321 ran for a 60-second warm-up and five minutes of sampling. Three concurrent copies of the earlier counter probe collected 301 readings each. Their maximum elapsed-time skew was 16 ms. The combined median used aligned samples.

| Processes | CPU, one core | Median private memory | Median summed working set | Handles, first → last | Process write bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| Phoenix | 4.0135% | 212.02 MiB | 187.33 MiB | 1,528 → 1,439 | 2,125,492 |
| Manager and worker | 0.0833% | 8.06 MiB | 52.14 MiB | 592 → 592 | 0 |
| All three | 4.0968% | 220.09 MiB | 239.50 MiB | 2,120 → 2,031 | 2,125,492 |

The installed version predates the connected plugin compositor. This observation has no matched stock run and includes normal Discord activity. It cannot establish incremental renderer cost or predict the overhead of a later release.

The new grouped probe subsequently collected 31 complete readings in a 30-second smoke test. The maximum collection span was 445 microseconds. A separate two-minute prototype run collected 121 aligned readings. Both showed unavailable GPU counters for the manager and worker. A deliberate attempt to label Phoenix as a manager produced a failure receipt without a result.

A separate run used the manager from the public v0.1.28 ZIP in a fresh profile with no plugins. After 60 seconds of warm-up, 301 readings over 300.157 seconds gave 0.1301% of one core, median private memory of 2.52 MiB and median working set of 18.20 MiB. The handle count remained at 189. The process wrote zero bytes. The desktop had other activity. These figures describe the manager only and do not measure the incremental cost of the renderer.
