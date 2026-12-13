<div align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/brand/banner-dark.svg">
    <source media="(prefers-color-scheme: light)" srcset="assets/brand/banner-light.svg">
    <img src="assets/brand/banner-dark.svg" alt="BetterPhoenix — Make Phoenix yours." width="100%">
  </picture>

  <p><strong>Themes, backgrounds and plugins for the native Windows Discord Phoenix client.</strong></p>
  <p>
    <a href="https://github.com/Ludoonus/BetterPhoenix/releases/latest/download/BetterPhoenix-windows-x64.zip"><img src="https://img.shields.io/badge/Download_for_Windows_x64-Portable_ZIP-f4b18b?style=for-the-badge&amp;labelColor=302738" alt="Download BetterPhoenix for Windows x64"></a>
  </p>
  <p>
    <a href="https://github.com/Ludoonus/BetterPhoenix/releases/latest"><img src="https://img.shields.io/github/v/release/Ludoonus/BetterPhoenix?style=flat-square&amp;labelColor=302738&amp;color=c2adf4" alt="Latest release"></a>
    <a href="https://github.com/Ludoonus/BetterPhoenix/actions/workflows/checks.yml"><img src="https://github.com/Ludoonus/BetterPhoenix/actions/workflows/checks.yml/badge.svg?branch=main" alt="Build and tests"></a>
    <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache_2.0-c2adf4?style=flat-square&amp;labelColor=302738" alt="Apache 2.0"></a>
  </p>
  <p><a href="docs/GETTING_STARTED.md">Setup</a> · <a href="docs/LOCAL_PLUGINS.md">Plugins</a> · <a href="docs/COMPATIBILITY.md">Compatibility</a> · <a href="docs/UPDATES.md">Updates</a> · <a href="https://github.com/Ludoonus/BetterPhoenix/releases">Release notes</a></p>
</div>

BetterPhoenix is a portable Windows app for customizing Discord Phoenix. Set a wallpaper, adjust the palette, edit Quick CSS or run a plugin alongside Discord. The manager uses native Windows controls and runs without Electron, a WebView or a Node.js installation.

## Download and run

1. **[Download the Windows x64 ZIP](https://github.com/Ludoonus/BetterPhoenix/releases/latest/download/BetterPhoenix-windows-x64.zip)** and extract the entire archive to a writable folder.
2. Open **betterphoenix.exe**. Keep the adjacent **data** folder with your app. It contains your settings, images and plugins.
3. Pick a starting point below. BetterPhoenix finds your installed native Phoenix client automatically.

| I want to… | First steps |
| --- | --- |
| Change the background | Quit Discord from the tray. Choose **Client → Connect Phoenix**, then paste or drop a photo in **Background**. Choose **Fill** or **Fit**, position the image and select **Save and apply**. [Setup guide](docs/GETTING_STARTED.md#make-it-yours) |
| Use a CSS gradient | Open **Quick CSS** and [try a linear gradient](docs/GETTING_STARTED.md#use-a-css-gradient). Choose **Use background…** and preview it under **Background** before saving. |
| Layer themes | Open **[Themes](docs/GETTING_STARTED.md#install-and-manage-themes)** to add a file, folder, ZIP or HTTPS link. Move or disable a theme while keeping your Quick CSS separate. |
| Try a theme | Open **Quick CSS** and drop a [theme ZIP](docs/GETTING_STARTED.md#open-a-theme-zip), [folder](docs/GETTING_STARTED.md#import-a-theme-folder) or [Lagoon.theme.css](examples/Lagoon.theme.css) into the editor. For a [theme wallpaper](docs/GETTING_STARTED.md#use-a-theme-background), review **Load linked CSS** and **Use background…** before saving. |
| Try Oneko | Open Phoenix normally. In **Plugins**, wait for **Plugins ready**, then select **Oneko → Enable**. You can close the editor to the [system tray](docs/GETTING_STARTED.md#start-a-plugin). |
| Browse Vencord | Open **[Plugins → Browse Vencord](docs/LOCAL_PLUGINS.md#browse-vencord)**, search or filter by startup result, and choose **Install plugin**. New plugins start disabled. |
| Import a collection | Choose **[Plugins → Import folder](docs/LOCAL_PLUGINS.md#bring-your-betterdiscord-folder)** or drop multiple scripts and themes together. Review the selection before copying. |
| Run a local command | With Phoenix open, enable **CustomCommands** and try [creating a command](docs/LOCAL_PLUGINS.md#run-a-plugin-command-locally). You can copy its result into a draft. |
| Use your own plugin | Drop a trusted [BetterDiscord script](docs/LOCAL_PLUGINS.md#try-a-single-file), [Vencord ZIP](docs/LOCAL_PLUGINS.md#install-from-a-zip) or [source folder](docs/LOCAL_PLUGINS.md#install-a-vencord-plugin) on **Plugins**. Review permissions before enabling. |
| Update an existing copy | From v0.1.4 or earlier, [move to the new ZIP once](docs/UPDATES.md#upgrade-from-v014-or-earlier). For later updates, use **Updates → Check now** and **Restart to update**. |

> [!IMPORTANT]
> **Windows 10/11 x64 preview.** You need Discord’s native Phoenix desktop client to apply themes and use plugin panels. Mobile access alone is insufficient. Binaries are unsigned. [Check the download](docs/GETTING_STARTED.md#verify-the-download) before running it.

## Plugin compatibility

The goal is to run original Vencord and BetterDiscord plugins with their own UI, styles and behavior. A repository ZIP lets the importer include shared Vencord components directly. Each enabled JavaScript plugin has its own QuickJS worker.

- **Oneko** followed the pointer on Phoenix 2.0.101321. The bundled version is available immediately.
- **[SpotifyControls](docs/LOCAL_PLUGINS.md#choose-a-music-source)** rendered above the account controls. Pause, seek and resume were tested with a local Windows player. [Native placement](docs/VENCORD_COMPAT.md#placement-in-phoenix) follows window movement, stacks plugin panels and lets Phoenix device menus open in front. The player can still cover the bottom of the channel list. Real Spotify playback and a pixel match with Vencord remain unverified.
- **[Quick CSS](docs/GETTING_STARTED.md#outline-the-current-page-link)** can outline the current navigation link, style supported plugin panels and apply [translucent panel colors](docs/GETTING_STARTED.md#panel-and-border-transparency). [Theme folders](docs/GETTING_STARTED.md#import-a-theme-folder) can mix local files and approved HTTPS imports. Most Discord layout selectors remain unsupported.
- **[BetterDiscord plugins](docs/LOCAL_PLUGINS.md#betterdiscord-entry-points)** can export a class or factory that receives its original header metadata. Plugins that need Discord’s internal modules may still fail to start.
- **Plugin notices** support buttons and dismissal through [BetterDiscord and Vencord APIs](docs/VENCORD_COMPAT.md#notices). Vencord’s own module handles its queue. [Toasts](docs/VENCORD_COMPAT.md#toast-messages) and [in-app notifications](docs/VENCORD_COMPAT.md#in-app-notifications) also work on supported surfaces.
- **[Try the original color and voice editors](docs/LOCAL_PLUGINS.md#try-the-original-color-and-voice-editors)** in [v0.1.21](docs/releases/v0.1.21.md). ClientTheme saves swatches and custom colors. VcNarrator lists installed Windows voices. Their live Discord integrations still have limits.
- **[Edit a plugin while it’s off](docs/LOCAL_PLUGINS.md#configure-a-disabled-plugin)** with **Configure** in [v0.1.20](docs/releases/v0.1.20.md). Try TextReplace and drag its rules into a different order. Opening settings runs the selected plugin’s code in a temporary worker. Choose only plugins you trust.
- **[Import a folder](docs/LOCAL_PLUGINS.md#bring-your-betterdiscord-folder)** and try [local commands](docs/VENCORD_COMPAT.md#local-commands). The manager builds the form from each plugin’s arguments. The original plugin handles the result. There is no live chat integration.
- **[Version 0.1.18](docs/releases/v0.1.18.md)** shows [which rule wins for each color](docs/GETTING_STARTED.md#find-the-rule-behind-a-color) and why a plugin failed its startup test. Use **Plugins → Settings → Open in Phoenix** for [original Vencord settings](docs/LOCAL_PLUGINS.md#vencord-settings-in-phoenix).
- **SpotifyCrack** and plugins requiring unsupported Discord internals remain unavailable.

All **168 entries** in the pinned Vencord ZIP compile. In isolated workers **167 loaded** and **23 started and stopped**. Thirteen of those 23 offered settings and four registered commands. A separate check with plugins disabled found **94 editors with controls** and three more with partial results. Opening an editor does not establish that the plugin works in Discord. See [verified behavior](docs/IMPLEMENTATION_STATUS.md), [per-plugin results](docs/research/VENCORD_RUNTIME.tsv) and the [compatibility plan](PLAN.md#what-counts-as-compatible).

## Development

Install [the Windows build prerequisites](docs/GETTING_STARTED.md#build-from-source), then run the following from the checkout.

~~~powershell
npm run check
npm run docs:check
npm test
npm run build:desktop
npm run package:desktop
npm run package:check
npm run upgrade:check
~~~

The portable ZIP and checksums appear in **build/desktop/releases**. [Contributing](CONTRIBUTING.md) covers development checks. See the [plugin API guide](docs/LOCAL_PLUGINS.md) and [examples](examples) to write your own plugin.

## Help and attribution

For help with installation, detection or rendering, see [Troubleshooting](docs/TROUBLESHOOTING.md). Include the BetterPhoenix version, Phoenix build and steps to reproduce when [reporting an issue](https://github.com/Ludoonus/BetterPhoenix/issues).

Original BetterPhoenix code, documentation and [branding](docs/BRAND.md) use the [Apache 2.0 license](LICENSE). The renderer builds on [Phoenix Themes](https://github.com/sh-ayu/phoenix-themes). See [NOTICE](NOTICE) and [third-party notices](THIRD_PARTY_NOTICES.md) for dependency licenses.

BetterPhoenix is independent of Discord, [BetterDiscord](https://github.com/BetterDiscord/BetterDiscord) and [Vencord](https://github.com/Vendicated/Vencord).
