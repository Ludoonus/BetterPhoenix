# Measure Windows performance

The developer build includes a [read-only process sampler](../native/probe/manager_idle.cpp). It measures processes you select. It does not restart Discord, enable a plugin, change the theme or send input. The sampler and these scripts are development tools. Users of the portable ZIP do not need them.

## Idle tray host

The [paired sampler](#compare-five-alternating-pairs) alternated five stock runs with five runs of the v0.1.47 local Windows build in the tray. Stable Phoenix 2.0.101321 stayed visible in the background at 1,864 × 983 pixels and 96 DPI. Each run settled for 60 seconds and sampled for five minutes. The same Discord process stayed open. Settings were closed and no renderer or plugin workers were active.

| Measure | Minimum | Median | Maximum |
| --- | ---: | ---: | ---: |
| Tray host CPU, % of one core | 0.000 | 0.000 | 0.021 |
| Tray host private memory, MiB | 3.14 | 3.27 | 3.30 |
| Combined CPU change, points of one core | −0.177 | +0.510 | +0.937 |
| Combined private memory change, MiB | +2.86 | +3.96 | +7.75 |
| Combined working set change, MiB | +19.88 | +26.20 | +37.99 |
| Combined handle change | +248 | +274 | +297 |

The host recorded zero write bytes in each sample. Zero CPU readings were below the Windows counter resolution. The combined rows subtract each stock interval from its paired interval. Discord’s own CPU time varied, other work continued on the machine, and the biggest sampling delay was 4.741 ms. The combined CPU median exceeds the provisional 0.2 point target for a static theme. This experiment cannot attribute the difference to the host or establish the cost of a connected theme. GPU counters were unavailable. Display timing and foreground editing need separate measurements.

## Discord User Settings

A Windows x64 development build ran against native Phoenix 2.0.101321 with a separate portable profile, Quick CSS and no enabled plugin workers. At 96 DPI the detected content pane measured 1,145 × 788 pixels. Each of the eight tabs fit. Smaller panes were also checked with scripted geometry and scrolling tests.

| Foreground view | Wall time | Host CPU time | Share of one core | Final host private memory |
| --- | ---: | ---: | ---: | ---: |
| Discord chat, Settings closed | 48.044 s | Below counter resolution | Below counter resolution | 4.07 MiB |
| BetterPhoenix settings pane open | 25.043 s | 187.5 ms | 0.749% | 4.51 MiB |

The test moved the real Discord window 48 times and restored its original bounds. From the move request to matching window rectangles, p95 was 1.395 ms for the pane and 1.960 ms for the button. The slowest button result was 19.622 ms, including 19.069 ms in the Windows move call. All 48 pairs matched within 0.83 ms of the call returning.

These short samples cover only the settings host. They exclude the cost of the renderer, Discord and third-party workers. Rectangle agreement cannot establish physical drag smoothness, GPU presentation time or input latency. The [paired whole-process benchmarks](../PLAN.md#performance-gates-for-every-milestone) remain open.

## Measuring text in plugin forms

A Windows build of [the first v0.1.50 candidate](https://github.com/Ludoonus/BetterPhoenix/commit/df6e12cbb927de5dd6094b5fecbccbab868f512a) interrupted layout during the editable-table dependency test. The timing code rounded each native font measurement down to whole milliseconds. The revised renderer accumulates those fractions across the frame and reuses the thread’s GDI+ measurement surface. The 50 ms script deadline and the 300 ms maximum allowance for measured native text work stay in place.

Five local pairs alternated the order of those two builds. Each ran the [editable table test](../native/plugins/compat/bd_settings_tests.hpp) five times on an isolated Windows desktop. Both produced 2,625 frames, 120,450 drawing operations and 250 frames with new text measurements. The figures below are in milliseconds.

| Measurement | Before | After |
| --- | ---: | ---: |
| Complete frame, median | 4.73 | 4.68 |
| Complete frame, p95 | 10.07 | 10.49 |
| Complete frame, p99 | 16.39 | 17.79 |
| Layout with new text measurements, p95 | 3.40 | 2.59 |
| Layout with more than eight new measurements, p95 (50 frames) | 4.53 | 3.11 |

The recorded frame includes the JavaScript layout and native drawing. Other workloads varied and available memory was low during some trials. The text-heavy layout phase improved in this sample. Whole-frame tail times increased. These timings do not establish a speedup for the entire app or measure display latency.

### Slow settings layouts

The [v0.1.50 release run](https://github.com/Ludoonus/BetterPhoenix/actions/runs/49833074145) stopped on the same dependency change even after the text measurement work. The tag has no desktop release. A local trace replayed the full table sequence five times on an isolated Windows desktop. Among the 525 form layouts, the median was 6 QuickJS interrupt checks, p95 was 10 and the maximum was 15. These counts describe engine progress. They vary with the JavaScript engine and the form.

The [first v0.1.51 Windows check](https://github.com/Ludoonus/BetterPhoenix/actions/runs/49840502087) recorded the fifth interrupt 650 ms past the 50 ms deadline with 109 ms of thread CPU time. That shows a large gap between elapsed time and CPU time. It does not identify why the thread stopped making progress.

The [turn guard](../native/plugins/compat/turn_budget.hpp) checks both clocks during the first 16 interrupt checks of a dialog layout, including checks before the normal deadline. Once the deadline passes, a layout stops at 150 ms of thread CPU or 1,100 ms past the deadline, whichever comes first. The previous 100 ms wall-time grace still applies from check 17 onward. The separate allowance for measured native text work is unchanged. Input handlers, timers and other plugin events keep their ordinary limits. Missing or decreasing CPU timestamps fail closed.

In a disposable copy of the table test, the fifth check of the fourth dialog frame was delayed for about 703 ms, including 109 ms of thread CPU. The prior guard failed twice at the same dependency change. The revised guard passed three runs through edits, restart and dismissal. The shipped worker contains no injected delay.

## Large plugin settings forms

A diagnostic Windows x64 build timed the same pinned BetterDiscord settings demo before and after changing the selector index. Three fresh runs per build produced 408 dialog paints each at 560 pixels wide. The measurement starts on entry to the JavaScript panel paint and ends on its return. It excludes opening the file dialog, waiting for user input, presenting the bitmap and moving the Discord window.

| Time in milliseconds | Previous index | Updated index |
| --- | ---: | ---: |
| Median across all paints | 17.01 | 8.04 |
| 95th percentile | 32.61 | 18.76 |
| Median for the form with 35 hit targets | 28.00 | 13.54 |
| Median building the styled tree on that form | 16.87 | 4.78 |

The form had 62 selectors. The old cutoff of 64 caused one paint with 319 elements to test all 19,778 combinations. The updated engine indexes sheets with at least eight rules by required ID, class or tag. It still evaluates attributes, ancestry and interaction state while painting. The execution budget is unchanged.

A first check of the v0.1.46 public ZIP stopped on a layout timeout. A full repeat passed with the same bytes. After the change, ten consecutive uninstrumented runs passed the original file picker, change, restart and shutdown checks. These local timings describe one workload. They do not measure frame rate or establish a latency guarantee.

## Large theme import

The v0.1.46 Windows compiler was tested on the unchanged DTM-16 entry and its 2,968,739-byte linked CSS file from the [source index](research/community-sources.json). After 50 warmups, 2,000 in-memory compilations had a median of 35.60 ms, p95 of 44.76 ms and p99 of 51.12 ms. The compiler checked that mapped colors, opacity, selector count and generated panel CSS stayed identical. This measures parsing and translation. It excludes downloads, disk reads, painting and the time to open Settings. The large file exceeds the panel output budget, so only part of it translates.

## Native field styling

A development build on Phoenix 2.0.101321 used two Quick CSS rules to draw edges on the current page and a text field. All 24 control checks found both targets. The manager averaged 0.129% of one logical core and 3.86 MiB median private memory over 302 seconds after a 60-second warmup. This reading includes the Windows accessibility queries. The sampler counted 5,589,528 bytes of process writes. That counter includes communication between processes and cannot establish how much data reached disk. This run excluded Discord and did not use a paired stock baseline.

## December 16 worker and CSS checks

The v0.1.55 development build at [917ef34](https://github.com/Ludoonus/BetterPhoenix/commit/917ef34f67de6c71297b0bf1bbfc4f13a5ddfe4b) ran 100 fresh original player settings runtimes on a private Windows desktop in 3,600.019 seconds. The test reported zero hidden frames. The first and last samples both had nine USER objects and three GDI objects. Handles moved from 233 to 225 and private bytes from 7,442,432 to 7,364,608. These measurements cover worker teardown before the subsequent editor and scrollbar changes. They leave combined client overhead and display latency open.

For a separate selector comparison, the translated Novum sheet supplied 583 selectors. On 15 representative elements the [class fragment index](../native/plugins/compat/selectors.inc) reduced candidate checks from 6,292 to 453, preserving all six matches in order. These are counts for a synthetic element list. The native test form is different. It matched five selectors in both builds. The [regression test](../tests/dom-mutations.test.mjs) compares indexed results with a complete scan after changing attributes, tag names and native roles.

## Published v0.1.44 settings soak

The native test executable built from the same sources as the [published v0.1.44 archive](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.44) ran 100 fresh JavaScript runtimes with the original player settings in a private Windows desktop. Over 3,600.020 seconds the test opened, hid, restored and dismissed 100 sessions and reported zero frames while hidden. Sample 1 used 233 handles, nine USER objects, three GDI objects and 6,950,912 private bytes. Sample 100 used 225 handles, nine USER objects, three GDI objects and 6,897,664 private bytes.

This is a worker lifecycle test. It does not measure the complete client’s CPU or GPU overhead. A separate 96-step window movement run had 95 requests aligned within 7 ms. All 96 aligned within 16 ms. The request-to-alignment maximum was 9.097 ms, including 8.319 ms before the client moved. The tighter 7 ms request target remains open.

## Windows release check for v0.1.41

The [published Windows ZIP](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.41) updated an extracted v0.1.40 profile through GitHub Releases. All eight replaced files matched their expected hashes and the test checked 17 retained items. The manager alone averaged **0.083% of one logical core** over 302 seconds after a 60-second warmup. Median private memory was **2.44 MiB**. The sampler counted zero read and write bytes.

A local package from the [same commit](https://github.com/Ludoonus/BetterPhoenix/commit/0cbbfc48790fe56db3396847ec661fddd8103571) ran a visible player and sprite on Phoenix 2.0.101321. The manager and both workers averaged 0.194% of one logical core and 21.37 MiB median private memory over a 210-second visible interval. Once the paused player retired, a 45-second hidden interval recorded 0.000% sampled CPU, 21.22 MiB and zero read and write bytes. These totals exclude the Discord process. They do not measure the increase over stock Phoenix.

| Window movement | Aligned by 7 ms | Aligned by 16 ms | p95 from request | Longest wait |
| --- | ---: | ---: | ---: | ---: |
| First run | 96/96 | 96/96 | 2.461 ms | 3.768 ms |
| Second run | 96/96 | 96/96 | 2.565 ms | 3.338 ms |

Both workers had to match the real client window for a sample to count. These times measure Windows coordinates. An independent composition test checked 540 paired frames on its own window. Neither test measures input-to-display latency on a physical monitor.

A separate one-hour test opened 100 fresh player settings runtimes, hid and restored the settings window 100 times and recorded no frames while hidden. The p95 for runtime setup was 62.812 ms. Opening the panel took 53.257 ms at p95.

## Windows release check for v0.1.40

On December 15, 2026, the extracted local build of [b6bf2a9](https://github.com/Ludoonus/BetterPhoenix/commit/b6bf2a917bc281facf61114343216399e22ce5cd) moved a visible Phoenix 2.0.101321 window with two plugin workers active. Each run tested 96 positions and restored the starting bounds. Both the music panel and sprite had to match the reference window at each deadline.

| Run | Aligned by 7 ms | Aligned by 16 ms | p95 from move request | Slowest from request | p95 from observed client movement |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 96/96 | 96/96 | 1.927 ms | 4.096 ms | 1.215 ms |
| 2 | 96/96 | 96/96 | 1.566 ms | 4.525 ms | 1.101 ms |

These times measure Windows coordinates. They cannot tell us when the monitor displayed each frame. A separate composition fixture checked 539 paired images with no missing pairs and zero pixels of horizontal separation. That fixture controls its own client window.

| Workload | Duration | CPU, one core | Median private memory |
| --- | ---: | ---: | ---: |
| Manager alone after warmup | 302 s | 0.057% | 2.48 MiB |
| Manager plus two visible plugin workers | 210 s | 0.119% | 21.30 MiB |
| Same group hidden, after transition | 45 s | 0.069% | 21.11 MiB |

The manager-only and hidden intervals recorded no read or write bytes. These are totals for BetterPhoenix processes. See [paired sampling](#compare-five-alternating-pairs) to measure a difference that includes the Discord process.

A second run repeated the manager-only measurement with the [published ZIP](https://github.com/Ludoonus/BetterPhoenix/releases/tag/v0.1.40). After a 60-second warmup, the manager averaged 0.031% of one logical core over 302 seconds. Median private memory was 2.45 MiB. Windows recorded no file reads or writes in that interval.

The original player settings test ran for one hour with 100 fresh runtimes. All 14 accessibility providers were released. Immediately after the final dialog closed, the process still had ten USER objects. After 85.035 seconds of Windows cleanup it had nine, matching the baseline. GDI objects stayed at three, handles went from 239 to 228 and private memory fell from 7,249,920 to 7,045,120 bytes. No hidden frames were submitted.

## Shadow rendering cost

An isolated Windows test timed 200 calls per blur size for one rounded 80 × 32 px control on a 320 × 156 px surface. The same test covered the initial implementation and the optimized [native renderer](../native/plugins/compat/panel_shadow.hpp) on December 15. These are mean times per layer from a single run. They exclude layout, plugin execution and presentation.

| Blur | Initial implementation | Optimized |
| --- | ---: | ---: |
| None | 6.2 µs | 6.2 µs |
| 4 px | 138.2 µs | 25.6 µs |
| 16 px | 517.7 µs | 91.9 µs |
| 100 px | 4,993.7 µs | 395.3 µs |

The largest absolute difference from a discrete Gaussian on a straight edge was 0.000031 across 15,626 samples. The [Windows regression test](../native/plugins/compat/panel_shadow_tests.hpp) checks a smaller sample and verifies rounded edges, clipping and limits on rendering work.

## Capture one run

1. Follow the [build instructions](GETTING_STARTED.md#build-from-source) and run `npm run build:desktop`. The probe uses the same checked Windows build as the app.
2. Use Task Manager’s **Details** tab to identify the native Phoenix PID and any running BetterPhoenix processes. The manager and workers use the same executable name. Identify the manager before enabling plugins, then record the IDs of the workers that appear. Check again after a restart.
3. Keep the client visible in the same channel and window position. For an idle plugin comparison, pause playback, leave the pointer stationary and close the editor to the tray. Include the tray process in the sample.
4. Run one of the examples with your current process IDs. Change `desk-a` to a label for your test conditions. Each capture waits 60 seconds and measures 300 seconds by default.

```powershell
npm run perf:idle -- --workload stock --fixture desk-a --client 1234
npm run perf:idle -- --workload settings --fixture desk-a --client 1234 --manager 3456
npm run perf:idle -- --workload theme --fixture desk-a --client 5678
npm run perf:idle -- --workload plugins --fixture desk-a --client 9012 --manager 3456 --worker 7890 --worker 4567
```

Use **stock** after starting Phoenix normally with BetterPhoenix closed. Use **settings** for the same client with the tray host running, Settings closed, no renderer and no plugin workers. Use **theme** with only the renderer active and the manager fully closed. Use **plugins** for the whole running set. For a separate editor measurement use `--workload manager --manager 3456`. The default **observe** label is useful for diagnosing an existing setup.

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
npm run package:check -- --check-visuals --restart-controls --restart-workers
~~~

**Separate processes.** The [restart test](../native/probe/packaged_restarts.inc) runs an offscreen composition host in its own process. Use `--restart-controls` for an interactive BetterDiscord button and `--restart-workers` for the bundled sprite. Each option launches five warmups and 100 fresh workers from the extracted app. The harness verifies the executable path, a committed frame, a normal exit and removal of both the window and the visual on each cycle. It rejects duplicate windows. The host releases the cached visual group at both idle boundaries and must exit cleanly.

All four measurements begin before process launch. The probe checks the worker and its windows about every 10 ms.

| Field | Where timing stops |
| --- | --- |
| `ready_ms` | The worker reports successful plugin startup. |
| `first_window_ms` | The observer finds one matching window for this client. |
| `process_first_frame_ms` | The renderer has acknowledged a frame. The sprite's separate window is cloaked or the button has switched to its transparent input window. |
| `status_ms` | The shared worker report confirms attachment. |

The worker stays alive until the independent host also observes the committed visual. This last check happens after timing and before teardown. None of these measurements cover monitor scanout, movement during a physical drag or the manager's next repaint.

The two resource rows separate the manager probe from the graphics host. The manager must end within three handles and 8 MiB of its initial private memory reading, with no increase in USER or GDI objects. Peaks are post-exit samples. Graphics host counts are diagnostic. During calibration, its GUI thread count could increase with the USER count while the same three windows remained. The test checks actual visual retirement independently.

**Settings in one process.** Follow [Verify the repository ZIP](VENCORD_COMPAT.md#verify-the-repository-zip) and include `--inspect-runtime` for the short check or `--soak-runtime` for one hour. Five warmups and 100 separate JavaScript runtimes execute the original SpotifyControls settings code in one probe. `runtime_ms` covers runtime creation and plugin startup. `panel_ms` covers opening the panel. The same resource limits apply to this process. The hour run also rejects a frame produced while the test window is hidden.

A separate test process reads the offscreen dialog through Windows UI Automation and Microsoft Active Accessibility before the baseline and at sessions 50 and 100. The probe checks the reader’s exit and records the initial change in the worker’s resources separately. In a paired 140-second trial with the earlier probe, the untouched process stayed at 155 handles. Reading the test dialog with UI Automation raised the second process from 155 to 210. That late initialization failed the check. Each close must immediately destroy the panel, its backdrop and the worker timer window. The test fails on a GDI increase or private memory growth above 8 MiB at any cleanup sample. It records raw counts at shutdown. When Windows still has additional USER objects or handles, the test keeps processing messages for up to 150 seconds and checks the original limits again. The reported workload time excludes this interval. The worker also counts its own native accessibility providers separately. The external reader must exercise at least four providers and release every one. The portable verifier checks the two counts in the output as well as the process-wide resource limits.

In a 185-second run, all 100 panels resumed after hiding with no hidden frames. At the final close USER objects had risen from nine to eleven. The count returned to nine after 83 seconds. The worker created and released 20 accessibility providers. The separate `windows_idle` line reports the delay and the final Windows counts. This measurement used a development build with the provider counter.

### First frame comparison

On Windows x64, the same test host and observer ran both workloads against three development builds, then repeated the notification build. The builds used identical styling and plugin inputs. Values are median / p95 in milliseconds, 100 measured launches per cell.

| Build | Button frame | Sprite frame | Button status | Sprite status |
| --- | ---: | ---: | ---: | ---: |
| Earlier timing | 260.21 / 285.40 | 257.42 / 282.78 | 694.78 / 713.08 | 697.14 / 731.72 |
| First paint on startup | 149.02 / 162.24 | 151.14 / 166.59 | 149.63 / 163.07 | 151.96 / 167.99 |
| First paint and commit notification | 75.50 / 94.69 | 57.75 / 82.15 | 76.09 / 95.93 | 58.66 / 83.41 |
| Notification repeat | 70.54 / 97.31 | 53.84 / 82.28 | 72.02 / 98.16 | 54.48 / 85.78 |

The first change schedules a paint as soon as plugin startup succeeds. The second lets the worker check the renderer's first commit immediately. A notification alone cannot switch the windows. The worker verifies that the same client and layer still have a current committed frame. Older renderers can use the periodic check. A resize or active input can also defer the switch.

The original observer could miss a short-lived visual when a worker exited between two host checks. Those incomplete runs are excluded. All rows use the corrected observer and the same teardown check.

### Playback position after seeking

In one Windows x64 test, 3.58 seconds after an accepted restart the selected player reported 3,561 ms while the provider still showed 69,451 ms. The next Windows timeline sample arrived about six seconds after the restart. [PlaybackTimeline](../native/plugins/paused_timeline.hpp) now uses the accepted position and the existing monotonic clock until a fresh sample or playback change arrives. This adds no polling timer. Ten new [playlist runs](IMPLEMENTATION_STATUS.md#playlist-controls) checked the actual player position and both Previous actions. The initial delay describes a single local player.

### Range preview timing

A native probe sent 100 alternating pointer entries and exits across a paused component’s timeline. Each entry or exit ended when the worker reported its updated panel frame. The three builds ran five times apiece in alternating order with the compiler idle. Each cell is the median of the five run statistics in milliseconds.

| Windows x64 build | p50 | p95 | p99 |
| --- | ---: | ---: | ---: |
| Previous build without previews | 4.94 | 7.14 | 8.05 |
| Preview window on every entry | 9.12 | 13.26 | 18.07 |
| Short initial wait on the existing worker tick | 5.21 | 6.85 | 8.33 |

The first version created and retired a window even on brief crossings. Waiting at least 40 ms before showing the first hint avoided this work in the crossing test. The measurement covers panel updates. It excludes the deliberate wait for a hint, display composition and scanout. The small differences between the first and last rows do not establish a speedup over the previous build. A separate check verifies label text and movement with no additional panel uploads and no change to the paused track.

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

### Pauses during a drag

A paired live test kept the local v0.1.38 build out of releases. With the original player and a passive sprite, the first run met the seven-millisecond deadline at 96 of 96 positions. In the second run, Phoenix reached position 50 after 6.773 ms and the pair aligned after 10.948 ms. That run met the deadline at 95 of 96 positions. Both layers stayed aligned once they arrived. All 192 placements met the 16 ms deadline and followed within 7 ms of the observed client move. The test restored the original window. These are rectangle timings. They cannot establish display latency or identify what delayed that individual move.

The separate-window fallback previously stopped checking 48 ms after the last change. A controlled two-process experiment delayed completion of a move and exposed a repeatable gap after short pauses. The [observer](../native/plugins/compat/layer_follower.hpp) now requests a 0.5 ms [one-shot timer](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-createwaitabletimerexw) for the first 24 ms after movement and 2 ms through 128 ms. Actual wake times depend on Windows. Only an active [move or resize loop](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-guithreadinfo) on the same window can extend the slow checks while stationary. The worker uses ordinary location events if the high-resolution timer is unavailable.

On December 15, five alternating pairs of instrumented Windows builds moved two real offscreen bitmap windows from a separate process. The plugin thread could not pump messages. The owner window delayed handling its position change by the listed amount. Times start at the first observed change in the owner rectangle and end when both layers match. The table reports the median of each run’s p95 and the total moves over 7 ms.

| Target spacing and delay | Earlier p95 | Revised p95 | Earlier misses | Revised misses |
| --- | ---: | ---: | ---: | ---: |
| 77 ms, 8 ms delay | 9.269 ms | 2.641 ms | 150 / 150 | 5 / 150 |
| 16.67 ms, no delay | 0.664 ms | 0.665 ms | 0 / 1,200 | 0 / 1,200 |
| 16.67 ms, 8 ms delay | 1.603 ms | 1.145 ms | 5 / 1,200 | 5 / 1,200 |
| 6.90 ms, 4 ms delay | 1.608 ms | 1.132 ms | 0 / 1,900 | 0 / 1,900 |

The revised observer can still miss the first move from rest when the initial notification is delayed. In the paused case the worst wait was 9.209 ms. Median observer CPU in the fastest test rose from 3.48% to 4.64% of one logical core. CPU readings in these short runs are coarse. All 40 runs recorded zero observer thread cycles in the half-second idle samples before and after movement. Other processes, rendering, plugin work and display timing are outside this measurement. Use the attached renderer to let the client compositor move the visuals.

### Settings and idle resource checks on December 15

The local v0.1.38 playback settings test ran for 3,600.041 seconds. All 100 fresh runtimes opened, hid, restored and dismissed their dialogs. Hidden panels submitted no frames. The process returned to 9 USER objects, 3 GDI objects and 228 handles after 85.038 seconds of shutdown work and idle time. It released all 18 accessibility objects. Another test failed after the 200 ms switch sample without recording which assertion failed. The [switch check](../native/plugins/compat/vencord_settings_tests.hpp) now reads the last submitted bitmap directly and names the failed phase. It passed 24 isolated runs and the three pinned theme checks in the subsequent development build.

### A late frame at the end of a drag

A separate plugin window could move with Phoenix and then jump back when a frame finished uploading at the previous screen position. If the drag had already stopped, Windows had no reason to send another client movement event.

The [shared movement observer](../native/plugins/compat/layer_follower.hpp) now takes the initial bounds before subscribing on its worker thread. It compares the bounds again after subscribing. During the existing 48 ms movement watch, it checks each visible bitmap against the latest published anchor even when client bounds stay the same. An unchanged client does not notify input windows. The correction reuses the current pixels. Without a Windows movement timer, the event-only fallback still depends on another move or worker update.

The [native regression](../native/plugins/compat/layer_motion_tests.hpp) commits an old position after the layer has followed a real, separate test window. It runs immediately after startup and after 24 moves. It withholds further client moves, plugin ticks and input dispatch. A Windows x64 comparison on December 14 held the old coordinates for the entire 36 ms sample in 32 of 32 attempts on the previous code. The revised observer recovered all 32 within 1.68 ms. Another 24 cold launches and 24 mid-drag cases passed. The measurement covers window bounds. It excludes display timing.

Five runs per build alternated the order of a two-layer test against a separate Windows test client. Each run moved the client 300 times. The measurement covers only the shared position observer. Both builds matched all 1,500 positions and recorded zero thread cycles during the five-second idle intervals before and after each run. Median CPU use during movement was 3.10% of one logical core before the change and 2.35% after it. Median cycle counts were 554 million and 548 million. Individual CPU readings varied substantially, so these results establish no speedup.

### Player and sprite during a Phoenix drag

Six runs of the [portable movement check](VENCORD_COMPAT.md#placement-in-phoenix) used the locally packaged v0.1.32 build at commit `8654a236` on Phoenix 2.0.101321 at 96 DPI. Each run moved the real window 96 times. The observer measured when the original player and the click-through sprite were both aligned. A timer started at the move request includes time that Windows and Phoenix take to move the client itself.

| Clock starts when | Both aligned within 7 ms | Both aligned within 16 ms | Longest wait |
| --- | ---: | ---: | ---: |
| The test requests a move | 574 / 576 | 576 / 576 | 11.727 ms |
| The observer sees the client move | 576 / 576 | 576 / 576 | 2.101 ms |

Four runs passed every deadline. Two failed the 7 ms request deadline once each. Phoenix first reached its position at 10.697 ms and 8.056 ms in those samples. The plugins aligned 1.030 ms and 0.699 ms later. The checks use window coordinates. They cannot tell when a display presented those pixels or guarantee that a physical drag looks synchronized on another computer.

### Movement under sustained CPU load

A seventh 96-step run used the same ZIP while other applications kept the machine busy. The observer saw both plugins aligned within 7 ms of **93 requests** and within 16 ms of **95 requests**. The three late requests took 25.966, 11.641 and 9.404 ms. Phoenix itself first moved at 24.587, 10.150 and 7.839 ms. Both plugins aligned within 3.604 ms of all 96 observed client moves. This run **failed** the release check.

To measure the cost of the window move separately, the test stopped its extra panels and moved the same client five times per observer mode, with 96 steps each. The installed manager and worker were still running. These figures measure the duration of the Windows `SetWindowPos` call. They do not measure display latency.

| Observation method | Calls over 7 ms | Calls over 16 ms | Longest call |
| --- | ---: | ---: | ---: |
| Continuous position checks | 20 / 480 | 11 / 480 | 44.522 ms |
| Paced position checks | 18 / 480 | 5 / 480 | 27.904 ms |
| No position checks | 17 / 480 | 4 / 480 | 27.873 ms |

The delays persisted without position checks. These controls cannot separate the cost of Windows scheduling, Phoenix and the already running plugins. A quiet run uses the same deadlines and requires two consecutive passes. It does not supersede the high-load results.

With the compiler and test apps stopped, nine consecutive ten-second samples of Windows CPU usage ranged from 26.3% to 27.9%. The original 25% scheduling cutoff was below that whole range. The next pair required three successive ten-second intervals at or below 30%, a spread of at most three percentage points, at least 4 GiB of free memory and an idle desktop. Those intervals measured 28.0%, 27.0% and 26.7%. The movement deadlines stayed unchanged.

| v0.1.32 trial | Requests within 7 ms | Requests within 16 ms | Aligned within 7 ms of Phoenix | Longest delay after Phoenix |
| --- | ---: | ---: | ---: | ---: |
| First | 96 / 96 | 96 / 96 | 96 / 96 | 2.923 ms |
| Second | 95 / 96 | 96 / 96 | 96 / 96 | 1.579 ms |

On the final step of the second trial, Phoenix arrived at 10.620 ms and both panels aligned at 11.304 ms. The test restored the original window position. The request missed its deadline, so v0.1.32 was withheld.

### Second candidate and simultaneous panels

For v0.1.33, the first scheduling check measured 30.5%, 29.3% and 29.1%. It exceeded the 30% ceiling and launched no trials. The next check measured 27.2%, 28.7% and 29.8%. The two consecutive tests below used the same verified ZIP as the one-hour resource test. The earlier v0.1.20 manager and one worker were also running.

| v0.1.33 | Paired within 7 ms of request | Within 16 ms of request | Within 7 ms of Phoenix | Longest delay after Phoenix |
| --- | ---: | ---: | ---: | ---: |
| First run | 96 / 96 | 96 / 96 | 96 / 96 | 2.937 ms |
| Second run | 95 / 96 | 95 / 96 | 96 / 96 | 1.786 ms |

On step 44 in the second run, the observer first saw Phoenix at the requested position at 17.267 ms and both plugin windows together at 18.506 ms. All observed placements held and both tests restored the original window. The missed deadlines kept v0.1.33 local. These results describe window coordinates. The measurements do not isolate Windows scheduling, the existing manager or Phoenix itself.

In the one-hour run, 100 fresh JavaScript runtimes opened, hid and restored the settings panel without frames while hidden. The initial and final counts were 225 and 220 process handles, 10 USER objects and 3 GDI objects. All 102 accessibility objects were released.

### Held v0.1.34 candidate

The one-hour run started with nine USER objects. After the 100th settings dialog and the full 150-second cleanup interval, Windows still reported ten. All 104 accessibility objects had been released. Process handles fell from 223 to 220, GDI objects stayed at three and private bytes fell from 7,651,328 to 6,791,168. We withheld this build. Windows counts can outlast a cross-process accessibility query. The resource check still requires a return to baseline.

The worker now retires the per-window UI Automation mapping during destruction of an accessible panel. A 12-minute diagnostic opened, hid, restored and dismissed the original player settings 100 times. USER objects stayed at or below nine, GDI objects stayed at three, all 12 accessibility objects were released and handles fell from 233 to 224. A short diagnostic alone cannot establish a one-hour result.

The same held build also showed a long delay in the plugin switch path. In a traced case, saving the switch took 502 ms of a 564 ms action. The new manager keeps the disk transaction off its window thread and reports a save error without committing the requested switch. An early progress message measures responsiveness only. Completion and the first visible plugin frame are separate events.

### Held v0.1.35 candidate

The portable keyboard test found a gap after approving a plugin change. Its worker could start while the list was disabled and the change was still being saved. A held SQLite transaction reproduced the focus failure. Another test forced the status timer to run in the same interval and reproduced a missing startup notification.

In five fresh portable profiles on December 15, the corrected build kept the list focused. It delayed the shortcut until the enabled-plugin list was committed and discarded the key on rollback. The original BetterDiscord shortcut plugin also passed paired theme changes and restart. For 15 changes, previews took 31–78 ms and the complete response took 31–421 ms. These measurements include app scheduling and disk waits. They do not measure compositor frame time.

### Animated plugin documents

Two offscreen Windows x64 diagnostics used independently imported copies of the same [unmodified animation](https://github.com/Inve1951/BetterDiscordStuff/blob/71dfee1db3fdf9431468329a172c6972f2a882eb/plugins/Snowfall.plugin.js) at 1,280 × 720. The drawing test runs six five-second message-pump intervals. The interval ends once queued Windows work finishes, so an overloaded pump can run longer. The test process includes the JS worker, the native painter and the test client. The workload varies with the plugin’s own randomized timing, text sizes and movement.

| Diagnostic | Elapsed | CPU time | Average of one logical core | Submitted frames |
| --- | ---: | ---: | ---: | ---: |
| Initial implementation | 38.468 s | 30.360 s | 78.9% | 1,304 |
| Cached text and layout, timing probes enabled | 30.109 s | 6.546 s | 21.7% | 1,237 |

The measured improvements came from reusing natural text widths across positions, retaining geometry for clock-only updates and caching the alpha masks of short text. A worker can keep up to 48 masks, each at most 98 × 98 bytes. Longer text, complex subtrees and ineligible surfaces use the general renderer. Hiding the test client stopped frame submissions. Stopping the plugin cleared the tree and animation request. These are engineering samples from different randomized runs. They exclude Discord and physical display latency and cannot establish the paired performance targets in the [plan](../PLAN.md#performance-gates-for-every-milestone).

### Retiring hidden and replaced controls

The v0.1.39 development ZIP stayed local. Its one-hour run completed all 100 hide and restore cycles and released 23 of 23 accessibility providers. The test process still had ten Windows USER objects 150 seconds after shutdown, compared with nine at baseline. It ended with three GDI objects and 232 process handles, down from 239. The unchanged gate requires USER and GDI counts to return to baseline and allows at most three extra process handles.

In a four-minute diagnostic, the USER count rose from nine to ten during reads, dropped to eight, then finished at nine. The same five test-process windows remained at every sample. Two 170-second diagnostics each opened 30 external readers. With Microsoft Active Accessibility (MSAA) alone, counts returned to baseline immediately. With UI Automation and MSAA in the external reader, cleanup took 31 seconds. These runs isolate differences in Windows resource use. They cannot identify a specific operating system allocation from the total count.

Two input failures were independently reproducible. An old reader could activate the new button at the same position. An interface retained across a hide could read four controls when the window reappeared. The [worker](../native/plugins/compat/panel_access.hpp) now retires the interface when the ordering, role or identity of a control changes, and when the panel hides. Label, value, position and focus changes keep the same identity.

The [control test](../native/plugins/compat/panel_identity_tests.hpp) checks the name and screen bounds through both APIs. It activates the original button, changes the label, replaces the button and confirms only a fresh reference can activate the replacement. The [paced settings test](../native/plugins/compat/vencord_settings_tests.hpp) also checks that an interface retained across a hide stays empty after restore. The one-hour run still uses all four reader sessions and the 150-second cleanup limit.

### Worker accessibility cleanup

The local v0.1.37 build failed a second check after the menu test. Its one-hour settings run started with 239 handles and nine USER objects. At the last close Windows counted 259 and 31. After 150 seconds it still counted 247 and 26. All 995 BetterPhoenix accessibility objects had been released. That alone did not satisfy the Windows resource limits.

In two shorter diagnostics, 100 settings cycles took about 111 seconds of additional idle time to return within limits. A separate process inspected four dialogs in one run and every dialog in the other. Both retained the same five test-process windows at each sample. A control without that extra reader also received Windows accessibility requests.

The [panel provider](../native/plugins/compat/panel_access.hpp) now serves repeated requests for a live window from one object. It returns a fresh [marshaled result](https://learn.microsoft.com/en-us/windows/win32/api/oleacc/nf-oleacc-lresultfromobject) for each request. Replacing a window or closing a panel invalidates the previous object. After all plugins and their windows have stopped, the dedicated worker calls [UiaDisconnectAllProviders](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationcoreapi/nf-uiautomationcoreapi-uiadisconnectallproviders) once if it served a provider. The manager and Discord never receive this process-wide call.

The [settings test](../native/plugins/compat/vencord_settings_tests.hpp) reads a live panel twice, checks that the worker created no extra provider and retains an interface through closure. A closed panel must expose zero controls and reject an attempted action. Shutdown time counts toward the existing 150-second retirement limit. All previous handle, USER, GDI and memory limits still apply.

A 95-second development run requested an external read on every dialog, including five warmups. It created and released 105 providers. Windows returned from 239 to 226 handles and nine to eight USER objects after 105.5 seconds of cleanup. A second 110-second run using the usual four test reads created and released 17 providers, with 228 handles and nine USER objects after 91.1 seconds of cleanup. Background accessibility activity can change the counts. Neither short run substitutes for the one-hour check.

### Slow menu providers

A v0.1.37 input-menu check failed while the Phoenix window stayed in place. A controlled reproduction blocked the test window’s popup provider for 1.8 seconds. After 1,625 ms the old observer rejected the last account position. At the same point, the revised observer had already published an unchanged row and kept it available. The native test repeats that stall on every build. New geometry, a different viewport or DPI and results older than two seconds still require fresh measurements.

On Phoenix 2.0.101321 at 96 DPI, the revised build left a 157 × 156 pixel cutout for the input menu and a 100 × 156 pixel cutout for the output menu. The cutouts matched independently measured bounds and let clicks through. Closing each menu restored the entire 317 × 156 player. This test checks geometry and click routing. It does not measure physical display latency or move voice controls.

### Moving panels and changing controls

The [original player test](../native/plugins/compat/spotify_js_live_tests.cpp) runs unmodified SpotifyControls with offline media. It moves a separate Windows test client for 3.6 seconds and expands and collapses the native controls underneath. The player must keep the same visible window, align in each phase and answer a hit test after the drag.

The [account observer](../native/plugins/compat/account_anchor.hpp) keeps the last verified client-relative position when an accessibility read spans two screen positions. A matching group can refresh that position for 250 ms at a time. It can also report a new height. The observer keeps the bottom edge fixed and moves the panel above the new bounds. A different width or an expired position needs a stable measurement. The renderer checks for overlap again before publishing a frame.

In a separate diagnostic, an extra 14 ms inside each position sample reproduced a lost anchor after two seconds. The earlier observer missed 442 of 766 reads over a 4.6-second move. The new observer kept all 611 reads in a repetition with the same delay. A separate run with the controls expanding while the client moved kept all 608 reads. These were controlled delays in a test copy.

Two comparisons on December 14 used five alternating pairs each. Each row combines ten height changes over five runs. The baseline uses the same position fix with the previous event and idle schedule. The alternatives cap extra group-size checks while the window moves. All configurations use the same position follower.

| Schedule | Height change median | Slowest | Aligned samples | Later movement misses | Missing panels | Test CPU median |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| First baseline | 297 ms | 782 ms | 899 / 1098 | 0 | 0 | 578.12 ms |
| 48 ms | 94 ms | 204 ms | 959 / 996 | 0 | 0 | 625 ms |
| Second baseline | 328 ms | 703 ms | 852 / 1080 | 0 | 0 | 515.62 ms |
| 96 ms with recent-read suppression | 110 ms | 250 ms | 961 / 1017 | 0 | 0 | 609.38 ms |

The release uses the 48 ms schedule. It adds no stationary timer. A movement miss counts a misaligned sample after the first aligned position within the current layout. The aligned column also includes the settling time after a height change. CPU time covers the test process, including forced plugin ticks and Windows accessibility work. It excludes the second process. These readings measure window rectangles on an off-screen client. They cannot establish physical input-to-display latency, call layout inside Phoenix or mixed-DPI behavior.

## Extracted v0.1.33 measurements

These Windows x64 runs used separate portable profiles and a 60-second warm-up. Each row counts BetterPhoenix processes only. CPU is a percentage of one logical core, and memory is median private memory. The first two rows are independent runs. The last two show intervals within the second run.

| Workload | Seconds | CPU | Private memory | Handles, first → last | Process write bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| Manager alone | 302 | 0.0103% | 2.32 MiB | 202 → 202 | 0 |
| Manager with player and sprite workers | 300 | 0.1198% | 20.77 MiB | 848 → 820 | 342,576 |
| Both panels visible, first 210 seconds | 210 | 0.1339% | 20.77 MiB | 848 → 836 | 303,853 |
| Player hidden, final 45 seconds | 45 | 0.0694% | 20.26 MiB | 812 → 820 | 0 |

The original SpotifyControls component displayed a paused local track from a muted Windows media session. It hid itself after five minutes of paused playback. The Oneko worker stayed active. The sampler collected 303 manager readings and 301 combined readings. The combined process handle count fell as the player hid. Process writes can include communication between processes. They do not measure disk writes alone.

The runs exclude Phoenix itself. GPU counters were unavailable. A paired comparison with the same workload on stock Phoenix is still needed to measure the incremental cost of the whole setup.

A separate 20-cycle palette test measured time to a reader observing updated colors. Enabling the source took 68.1 ms at the median and 84.1 ms at the 95th percentile. Saving new colors took 38.3 ms and 46.4 ms respectively. These timings stop before display presentation.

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

## Plugin saves and keyboard checks on December 15, 2026

The local v0.1.36 build completed 20 fresh-profile color checks. Median activation was 85 ms and the slowest took 119 ms. A saved CSS mode woke the profile reader in 49 ms at the median. Six saves took over 600 ms. The slowest took 1,027 ms. The measurement ends at the wake signal and excludes presentation.

A follow-up native test held SQLite locks across a two-plugin change. The earlier code failed to disable both plugins under an exclusive lock lasting 320 ms, a reserved writer lasting 840 ms and an exclusive lock lasting 920 ms. The revised switch connection completed all three after release. A persistent writer still caused rollback. Regular plugin reads and writes retain their existing timeout. The desktop suite also checks cancellation of a queued shortcut on rollback.

In a diagnostic build, Windows file flush and replacement accounted for most of the delay on four slow saves. On the UI thread, refreshing controls before starting the save worker cost an additional 24–28 ms in five baseline runs. With a frozen theme snapshot, the worker can start while controls refresh. Across five alternating pairs, median click-to-wake time went from 81 to 36 ms. Slowest times were 835 and 588 ms respectively. Storage load varied. These samples show that dispatch no longer waits for a redraw. They do not establish a tail-latency guarantee. The app still flushes each changed file before replacing it and publishes the configuration last.

The live outline check now waits for three stable reference pixels before the first action. A closing manager window stopped hit testing while its fade still affected those pixels at 16 and 47 ms. Once sampled, the reference stays fixed for the entire test.

In a separate five-minute local run with the tray manager and two workers, the visible 210-second interval averaged 0.156% of one core with 21.13 MiB median combined private memory and 92.43 MiB combined working set. The pointer was stationary and a muted Windows test player was paused. There were 288,726 bytes of process writes, including IPC. A 45-second hidden interval averaged 0.035% of one core and recorded no writes. Phoenix itself was excluded. GPU allocation counters were unavailable. A complete stock-versus-modified comparison is still needed.
