# Troubleshooting

Start with [Getting started](GETTING_STARTED.md) and [Current support](COMPATIBILITY.md). When reporting a problem, include the source commit, Phoenix build, selected values and the relevant error text.

## The desktop executable is missing

Download **BetterPhoenix-windows-x64.zip** from the [official release](https://github.com/Ludoonus/BetterPhoenix/releases/latest), extract the entire ZIP and open betterphoenix.exe. Keep the renderer, launcher, helper, notices and portable.flag beside it. Developer builds use npm run build:desktop.

## I cannot find BetterPhoenix in Discord

Open **betterphoenix.exe** from the extracted folder and finish Setup. Open Discord’s **User Settings** gear, then look beside the close button for **BetterPhoenix**. Restore the main desktop window if it is minimized. If several Discord channels are installed, right-click the tray icon, choose **Manage installation…** and check the selected channel.

If the button is still missing, quit the tray host and open `betterphoenix.exe --page appearance` from the extracted folder. The recovery editor gives access to the same profile. Include your Phoenix build and Windows display scale when reporting an unsupported layout. See [the setup guide](GETTING_STARTED.md#download-and-first-launch) for details.

## First launch or the data folder fails

Extract into a folder you can write to. Portable mode creates adjacent data and rejects redirected data folders; move the app and its data together when changing location. The --workspace option deliberately overrides portable discovery. See [first launch](GETTING_STARTED.md#download-and-first-launch) for setup.

## The development studio port is busy

Another process may already be using port 4317. Choose an available port rather than stopping an unknown process:

```sh
npm run studio -- --port 4318
```

Then open the URL printed by the studio.

## Node or npm is missing during a source build

The precompiled app does not need Node.js. For source tools, install Node.js 22 or newer from [the official download page](https://nodejs.org/en/download), open a new terminal and check `node --version`. npm is included with the standard Node.js installation. There is no dependency-install step for this repository.

## The native build cannot find MSVC or a Windows SDK

Install or modify [Visual Studio / Build Tools](https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio) with **Desktop development with C++**, x64 MSVC tools and a Windows SDK. The builder discovers the installed tools; it does not install them.

Run `node scripts/build-native.mjs --help` for supported options. Build logs and the receipt stay under the selected project-local output directory.

## A native output is locked

A running themed instance can hold its DLL open. Close that instance before rebuilding the default output. To run compilation checks without replacing an in-use DLL:

```sh
node scripts/build-native.mjs --desktop --test --out-dir build/desktop/validation
```

`npm start` opens `build/desktop/dist/betterphoenix.exe`. An alternate check directory does not automatically replace it; launch that executable explicitly. The renderer-only CLI uses `build/native/dist/`.

## The selected executable is Electron or an installation bootstrap

Choose **Find again** in Setup. For manual selection, close Setup, run `betterphoenix.exe --page client` and select **Browse**. Source users can also run `npm run inspect`. The small executable at the installation root launches/updates Discord; `app-*` directories can contain Electron. Native payloads use a separate versioned `phoenix-*` directory in the tested installation.

The installed app finds the current version of your selected channel each time you launch. A manually copied path may change after updates. BetterPhoenix does not download a mirror client or force Phoenix access.

## Phoenix is unavailable on this account or device

Confirm the client is available through Discord's own access flow. A native executable on disk, a successful dry-run or mobile Phoenix access does not establish Windows account access. You can still edit and export themes with `betterphoenix.exe --page appearance`.

## A saved control does not change native Discord

Check whether it is [preview-only or limited](COMPATIBILITY.md#controls), that the selected native process was started through BetterPhoenix, and that `.local/native/phoenix-themes.log` records the intended theme.

Read the desktop footer and `.local/native/status.json`. Offline means no fresh compatible session; applying/resources-ready means the exact revision has not reached a visible frame yet. Bring the themed client into view if minimized or occluded. An error retains its diagnostic message. The receipt establishes presentation, while palette heuristics and eligible rounding still have limited scope.

## A background loads in the preview but fails natively

Use the desktop picker or drop a local image. It fully decodes sources up to 20 MiB / 32 megapixels, handles supported EXIF orientation and normalizes to PNG with a longest edge of 4096 pixels. Try PNG/JPEG if a Windows codec is unavailable. Animated images use their first frame. A decode log alone does not prove correct native compositing.

A failed replacement keeps the prior valid selection/resources. Re-select the same file after fixing it, or remove the background and save. Do not submit personal photos in bug reports—format, dimensions, settings and an error are usually enough to begin diagnosing the issue.

## A theme wallpaper looks sharp

In v0.1.10 or later, reopen the original theme and choose **Quick CSS → Load linked CSS** if it uses imports. Review the sites before approving. Then choose **Use background…** again. The prompt lists the blur amount if BetterPhoenix can apply it. Check [supported wallpaper effects](GETTING_STARTED.md#wallpaper-blur) if the amount is missing. Changing the CSS alone leaves your existing saved PNG unchanged.

## A theme ZIP opens the wrong list

In v0.1.11 or later, open **Quick CSS → Import CSS** and select the ZIP there to see only stylesheets. The picker prefers `.theme.css` entries. If an import is missing, check its spelling and capitalization inside the archive. If the ZIP changed after preview, reopen it before approving a background. See [theme ZIPs](GETTING_STARTED.md#open-a-theme-zip).

## The editor closes but BetterPhoenix is still running

Closing User Settings leaves plugins running. Reopen **Discord → User Settings → BetterPhoenix** to make changes.

To exit, right-click the BetterPhoenix tray icon and choose **Quit BetterPhoenix**. Quit before copying your profile or replacing files manually.

## BetterPhoenix closes during plugin startup

Quit any copy still running in the notification area. Hold **Shift** while you open the app, or run this command from its extracted folder in PowerShell.

~~~powershell
.\betterphoenix.exe --safe-mode
~~~

**Plugins paused** means the manager skipped plugin startup. Select a suspect plugin and choose **Disable**, then **Resume plugins**. Keep the plugin disabled if the problem returns. A disabled plugin can still have a working settings editor when you leave safe mode.

Two interrupted plugin starts trigger the same recovery screen. A normal quit or ten seconds with a responsive manager clears the startup record. Closing a recovery session without resuming keeps the automatic pause in place while enabled plugins remain.

If **Resume plugins** reports a data-folder error, check write access and free space. Back up **data** before changing anything. The manager refuses to overwrite an unexpected file at `data/.local/plugin-startup.bph`. Keep your plugin settings in `data/.local/plugins.sqlite3`. The developer switch `--no-plugin-windows` hides windows and still allows scripts to run.

## A plugin imports but stays disabled

A plugin can load its source and still need a connection the client lacks. **No Phoenix user settings connection** means the plugin cannot read or change real account preferences. A plugin that needs Discord’s internal reply actions also cannot run yet. [BetterDiscord entry points](LOCAL_PLUGINS.md#betterdiscord-entry-points) describes what the worker can load.

Check the message under **Plugins**. If it says **No Phoenix server list connection**, BetterPhoenix can read the plugin but cannot connect it to the live server rail. Reinstalling the plugin or downloading a separate API file will not fix that limitation. See [server list support](VENCORD_COMPAT.md#server-list-extensions).

## Where are settings and logs?

| Location | Contents |
| --- | --- |
| `.local/theme.json` | Saved appearance document |
| `.local/assets/` | Imported personal images |
| `.local/native/` | Native configuration, generated CSS and renderer log |
| `.local/reports/` | Client inventory and optional verification reports |
| `build/desktop/` | Desktop/renderer output, tests and receipt |
| `build/native/` | Renderer-only output and receipt |
| `exports/` | Generated native bundles |

These locations are ignored by git. Share only the relevant diagnostic lines and remove personal content from screenshots or paths.

## Return to an ordinary Discord session

Quit the themed instance and launch Discord through its normal shortcut. The launcher does not replace that shortcut or patch the installed executable. To stop a foreground studio, use Ctrl+C in its terminal.
