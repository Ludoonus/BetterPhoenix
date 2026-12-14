# Measure idle overhead on Windows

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
