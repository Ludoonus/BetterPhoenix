# Desktop updates

BetterPhoenix v0.1.6 and newer use the single **BetterPhoenix-windows-x64.zip** on the [official release page](https://github.com/Ludoonus/BetterPhoenix/releases/latest). GitHub also generates source-code archives. The precompiled Windows download is the one with **windows-x64** in its name.

## Upgrade from v0.1.4 or earlier

The earlier updater requires separate release files. It cannot read a ZIP-only release. If it reports a missing asset, use these steps once.

1. Save your work and quit both BetterPhoenix and themed Discord. If BetterPhoenix is in the notification area, right-click its icon and choose **Quit BetterPhoenix**.
2. Back up the complete app folder, including **data**. Keep the backup separate.
3. [Download and verify the new ZIP](GETTING_STARTED.md#verify-the-download). Extract it into a new writable folder.
4. Copy your old **data** folder beside the new **betterphoenix.exe** before opening it. Leave old binaries in the backup.
5. Open the new app, check your saved theme and save it again to update any absolute background path. Review trusted third-party plugins before re-enabling them. Once satisfied, use this copy for future updates.

## Behavior

The first update from an older desktop editor opens Setup. Choose **Install and open** once to select your channel. Your existing profile stays in **data**. On future starts, BetterPhoenix uses the same channel and finds its current version.

Open **Discord → User Settings → BetterPhoenix → Updates**. Automatic checks are enabled by default. The host checks at startup when the saved check time is at least a day old. From v0.1.51, a failed automatic check or download can retry the next time you start BetterPhoenix after an hour. A completed check keeps the daily schedule. **Check now** checks immediately. Turn off **Check automatically** to use manual checks only. No release means **No published updates yet**, rather than a claimed successful upgrade.

A newer stable release is downloaded into the workspace's `.local/updates/` directory. Every required file must match the release manifest's length and SHA-256 before the app offers **Restart to update**. Save any theme edits first.

From v0.1.48, the manager stays open until the detached updater confirms the app identity and staged files. If the helper exits early or takes too long, the manager stays open and keeps the pending update. Older versions can occasionally exit before verification finishes. If that happens, reopen BetterPhoenix and retry **Restart to update**.

The helper waits for the manager to exit, replaces the eight program and notice files, checks their hashes and starts the new manager. If a replacement fails, the helper rolls back completed replacements and reports an error. If the renderer is in use, close themed Discord and retry. BetterPhoenix never force-closes Discord.

The new manager identifies the temporary updater before it loads your profile. After the helper exits, the manager checks the completion record and file identity before removing that one copy. If the file has changed or the record belongs to another process, it leaves the file alone. A leftover helper is never a reason to delete your data folder.

After updating, [reconnect from the updated app](GETTING_STARTED.md#2-connect) to load the new renderer. If Discord is still open, choose **Client → Reconnect on quit** or **Connect after quit**, then quit Discord from the tray. If Discord is closed, choose **Connect Phoenix**.

Theme documents, images, source files and Discord's installation are outside the replacement list. The workspace and installed app must be on the same physical volume so staging and rollback stay on the chosen project drive.

### Check your installed version

Open **Updates** in BetterPhoenix to see the running version. Older releases can leave the original ZIP version in `README-PORTABLE.txt` and `betterphoenix-update.json` after all eight program and notice files have updated.

Starting with v0.1.43, a verified restart after a ZIP update also refreshes those generated files. The manager checks the installed files against the staged inventory before replacing a recognized older manifest. It updates only recognized, unedited setup guides. An edited guide, a file lock or an unrecognized document may leave an older copy in the folder. Your portable marker, themes, plugins and settings stay in place.

## Release contract

The [release workflow](../.github/workflows/release.yml) verifies the tag, builds the native app, rehearses updates and publishes one ZIP. Its release notes include the SHA-256. A normal push to main does not publish a release.

If publishing fails after tagging, select **Actions → Release desktop → Run workflow** on `main` while the version still matches the tag. Maintainers can also push the checked commit to `release-retry/vX.Y.Z`. Both paths repeat the checks against the exact existing tag. The publisher can resume its own empty draft or confirm its previous upload against the tagged notes and GitHub digest. It stops on conflicting files, changed notes, an unexpected author, or a newer public version. A successful retry never replaces a public ZIP.

The manager checks the official repository, tag, platform, asset URL and size. It verifies the entire ZIP against the SHA-256 from GitHub’s release API before reading its contents. The ZIP contains an eight-file manifest, the eight payloads, a portable marker and a readme. Only the eight fixed application files are staged. Each must match its declared size and SHA-256 before restart. Checksums provide integrity checks. These preview builds are unsigned.

## Back up or roll back a portable install

1. Save your edits. Quit BetterPhoenix and the Discord instance it launched, including any notification area icons. Copy the entire extracted folder, including `data`, to a separate backup before updating.
2. Reopen the original copy and choose **Updates → Check now**. When **Restart to update** becomes available, select it once. Wait for the manager to reopen. If a file is in use, close the themed Discord instance and retry.
3. To return to the previous version after a successful upgrade, quit both apps. Keep the upgraded folder for recovery. Reopen the complete pre-update backup at its original path and turn off automatic checks while testing. If you moved the folder, save the theme again to refresh the absolute background path. Avoid combining executables and DLLs from different releases.

The helper records its last transaction in `data/.local/updates/apply-last.json`. A completed transaction has phase `complete` and the installed version. The manifest and readme in the root of an extracted ZIP describe the original download. Only the eight files in the update contract are replaced. A pre-update backup is needed for a manual downgrade after successful cleanup.

## Rehearse an upgrade before release

Run on Windows from the checkout with the [desktop build prerequisites](GETTING_STARTED.md#build-from-source).

```powershell
npm run build:desktop
npm run package:desktop
npm run package:check
npm run upgrade:check
npm run upgrade:check -- --zip
```

The [upgrade check](../scripts/check-upgrade.mjs) verifies the pinned file size and SHA-256 before extraction. It uses v0.1.4 by default. Both **--zip** and **--published-dist** use v0.1.51, the most recent ZIP in the [pinned release list](../scripts/lib/upgrade-sources.mjs). To use a previously downloaded copy offline, run `npm run upgrade:check -- --previous-zip "D:\Downloads\BetterPhoenix-windows-x64.zip"`. Add **--zip** when supplying the previous public ZIP. The same checks apply. The test opens temporary windows in a unique portable installation under `build/desktop/verification`.

The published app imports a photo, saves a named theme and turns off automatic checks. The test separately adds Quick CSS, an ordered library with a disabled cached theme, a disabled user package sharing the built-in Oneko ID, and a SQLite setting. These formats were added after v0.1.4. The current production staging code reads local candidate files through a test transport. The published helper must reject a changed byte, accept the restored file and apply the update through the published manager's **Restart to update** button.

For an older installation, run `npm run upgrade:check -- --zip --from-version 0.1.20` or `npm run upgrade:check -- --zip --from-version 0.1.31`. The same option works with **--published-dist** after publication. Only versions with a pinned size and checksum are accepted. The receipt name ends in **-from-0.1.20.json**, so you can compare the two upgrades without overwriting either result.

The ZIP checks use the published manager to import the original SpotifyControls source folder and run the WelcomeBack BetterDiscord example in a disposable profile. Before updating, the probe changes a Vencord setting and checks the BetterDiscord start count. After updating, both scripts must have the same file hashes, remain disabled until enabled, and recover the setting and start count. Plugin windows stay hidden during these checks.

The [test-only probe](../native/desktop/upgrade_probe.cpp) checks the visible restarted window and saved controls. It waits for a decoded background with Zoom enabled. A saved file path alone cannot pass this check. The restarted manager must show the saved user package disabled. The test enables that package, checks that it reads and writes its own `localStorage`, then disables it again. It compares all eight installed hashes, user files, plugin data, managed Oneko resources and cleanup results. The check retains failed workspaces for inspection. A passing run writes `build/desktop/releases/upgrade-receipt.json`. The probe stays outside the portable package. This exercise does not test a live download of the candidate through the old manager.

## Verification and remaining scope

Offline tests also cover version ordering, manifest and URL validation, tampering, pending-update retention, locked files and rollback. A delayed-startup test verifies that cleanup retires only the observed helper. It also checks a different manager or helper, a file replaced at the same path and a completed update with no earlier observation. The live test below covers the published update. Recovery after a Discord Phoenix update needs a separate check. Automatic desktop updates leave user-installed plugin source files alone.

## Check the published automatic update

The [published v0.1.15 to v0.1.16 update](IMPLEMENTATION_STATUS.md#verified-public-update-to-v0116) passed on Windows x64. The previous app downloaded the release on startup and restarted with all eight program files verified and the test profile intact.

For v0.1.8 and earlier, choose a short writable installation path. A temporary filename can exceed the Windows path limit even if every installed file fits. Versions 0.1.9 and later use extended Windows paths for these temporary writes. This change does not guarantee support for arbitrary installation depths.

After publication, extract the new official ZIP in a **fresh** directory under this checkout’s build folder. Verify the [ZIP checksum](GETTING_STARTED.md#verify-the-download). On the same Windows build used for the rehearsal, run the command below with the directory containing the new executable and manifest.

~~~powershell
npm run upgrade:check -- --published-dist build/verified-release
~~~

The **--zip** rehearsal runs the previous published manager and helper in a disposable installation. It tests a valid ZIP and rejects missing or wrong digests, an incomplete inventory and an altered payload. The original v0.1.4 binaries only support the legacy rehearsal.

The **--published-dist** test uses the previous published manager with default automatic checks enabled. It waits for the app to download the current GitHub release on startup, compares staged files with the independently extracted distribution and exercises the same tamper, restart and preservation checks. It saves **published-upgrade-receipt.json** beside the local rehearsal receipt. Run this while the latest release matches the checkout version. The test uses a disposable profile and requires an interactive Windows desktop.
