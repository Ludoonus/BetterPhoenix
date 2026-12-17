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

BetterPhoenix brings themes, Quick CSS and a growing set of original BetterDiscord and Vencord plugins to Discord’s native Phoenix client on Windows. Setup detects your installation. Open BetterPhoenix from Discord’s User Settings to manage everything with native Windows controls. It runs without Electron, a WebView or a Node.js installation.

## Download and run

1. **[Download the Windows x64 ZIP](https://github.com/Ludoonus/BetterPhoenix/releases/latest/download/BetterPhoenix-windows-x64.zip)** and extract the entire archive to a writable folder.
2. Run **betterphoenix.exe**. Confirm the detected channel, choose whether to add **Discord with BetterPhoenix** to the Start menu, then select **Install and open**. If Discord was already running, quit it from the tray and open BetterPhoenix again to connect themes.
3. In Discord, select the **User Settings** gear, then **BetterPhoenix** beside the close button. Choose **Discover** for add-ons or **Background** for a picture. [Setup and recovery](docs/GETTING_STARTED.md#download-and-first-launch) cover multiple installations, updates and removal.

> [!IMPORTANT]
> This unsigned Windows 10/11 x64 preview requires the native Discord Phoenix desktop client. Mobile access alone is insufficient. [Verify the download](docs/GETTING_STARTED.md#verify-the-download) before running it.

Launch Discord with the shortcut or **betterphoenix.exe**. Keep the **data** folder next to the app. The tray icon keeps your plugins active after you close Settings. Right-click it for **Manage installation…** or **Quit BetterPhoenix**. With a visible plugin panel, open **Plugins** and look for **Attached to Phoenix**. If panels trail behind the window, choose **Sync panels…** and follow the [connection steps](docs/GETTING_STARTED.md#2-connect).

Press **Ctrl+K** inside BetterPhoenix to find a setting, installed plugin or theme. Use **↑** and **↓** to choose a result, then **Enter** to open it. Selecting an add-on leaves its enabled state alone. When **Configure…** appears, press **Ctrl+Enter** to open the installed plugin’s settings. A disabled plugin asks for permission before running its editor. Search for **open draft** or **local commands** to use actions from running plugins.

**Moving from BetterDiscord or Vencord?** Open [Discover → Find on this PC](docs/GETTING_STARTED.md#find-your-existing-add-ons) in Discord. You can also choose **From backup…** to find original Vencord plugins by name. Review the selection, then [import settings](docs/GETTING_STARTED.md#import-plugin-settings) before enabling anything.

Already installed? Choose **Updates → Check now**, then **Restart to update**. Afterward, [reconnect once](docs/GETTING_STARTED.md#2-connect) to load the new renderer. For v0.1.4 or earlier, [move to the new ZIP once](docs/UPDATES.md#upgrade-from-v014-or-earlier).

## Make it yours

| Start with | What to do |
| --- | --- |
| [Discover](docs/GETTING_STARTED.md#browse-add-ons) | Use **Ctrl+K** to search settings, installed add-ons and both catalogs offline. Check the tested result before opening a listing. |
| [Appearance](docs/GETTING_STARTED.md#change-a-theme-color) | See where each color comes from. Paste a hex code, then restore one color or all of them without editing your theme. |
| [Wallpaper](docs/GETTING_STARTED.md#make-it-yours) | Drop or paste an image into **Background**. Pick **Fill** or **Fit**, position it and select **Save and apply**. |
| [Themes](docs/GETTING_STARTED.md#install-and-manage-themes) | Add a CSS file, folder, ZIP or HTTPS link. Reorder layers or disable them independently. [Compare all four modes](docs/GETTING_STARTED.md#choose-a-theme-mode) before saving. Try [Lagoon](examples/Lagoon.theme.css) or [three original themes](docs/GETTING_STARTED.md#original-themes-on-a-plugin). |
| [Quick CSS](docs/GETTING_STARTED.md#quick-css-and-plugins-in-the-new-preview) | [Watch a local file](docs/GETTING_STARTED.md#watch-a-css-file), [outline text fields](docs/GETTING_STARTED.md#style-text-fields), reuse [older theme colors](docs/VENCORD_COMPAT.md#theme-variable-names), [check matching rules](docs/GETTING_STARTED.md#check-plugin-selectors), [change plugin fonts](docs/GETTING_STARTED.md#change-plugin-fonts), adjust [transparency](docs/GETTING_STARTED.md#panel-and-border-transparency) or [use a gradient](docs/GETTING_STARTED.md#use-a-css-gradient) as your wallpaper. |
| [BetterDiscord](docs/LOCAL_PLUGINS.md#bring-your-betterdiscord-folder) | Choose **Discover → Browse BetterDiscord**, drop trusted scripts onto **Plugins** or use **Import folder**. Check [Details](docs/LOCAL_PLUGINS.md#review-a-plugin-before-enabling-it) for access and dependencies before enabling anything. |
| [Vencord](docs/LOCAL_PLUGINS.md#browse-vencord) | Choose **Plugins → Browse Vencord** and filter by startup result. Import a [userplugins folder or TypeScript file](docs/GETTING_STARTED.md#import-custom-vencord-plugins) or a [repository ZIP](docs/LOCAL_PLUGINS.md#install-from-a-zip). |
| [Title bar](docs/LOCAL_PLUGINS.md#use-vencord-toolbox) | Enable **VencordToolbox** to change themes and plugin settings from the button beside Inbox. |
| [Text actions](docs/LOCAL_PLUGINS.md#review-selected-text) | Share a selection once. Open the plugin’s **Text actions** menu or review a single-line edit before replacing it in Discord. |

[![Discover in Discord User Settings with Quick CSS applied, showing both catalogs and Import settings](assets/screenshots/user-settings.png)](docs/GETTING_STARTED.md#import-plugin-settings)

Use a [theme’s wallpaper effects](docs/GETTING_STARTED.md#wallpaper-filters) or [give a plugin a shortcut](docs/LOCAL_PLUGINS.md#switch-themes-and-plugins-with-a-shortcut). Each approved shortcut belongs to one plugin file and works while the selected Phoenix window has focus. [Set up an original Vencord keyboard listener](docs/LOCAL_PLUGINS.md#vencord-keyboard-listeners).

Try [a pressed button with a focus ring](docs/GETTING_STARTED.md#show-a-pressed-button) or [search selected text in a local draft](docs/LOCAL_PLUGINS.md#search-selected-text). If an add-on starts with missing features, [check its status](docs/LOCAL_PLUGINS.md#check-a-plugins-status) in **Plugins → Details**.

## Plugin compatibility

BetterPhoenix runs original plugin code in separate QuickJS workers. New installs start disabled. [Opening a settings editor](docs/LOCAL_PLUGINS.md#configure-a-disabled-plugin) also runs the plugin’s code, so only open add-ons you trust.

**BetterDiscord** · Open **Discover → Browse BetterDiscord** to filter by test result. Results follow the exact tested revision. A changed file shows as **Untested**.

- Of [221 BetterDiscord plugins](docs/research/BETTERDISCORD_RUNTIME.tsv), 70 completed an ordinary start and stop on main and 69 in v0.1.56. Seven more changed [local draft text or actions](docs/LOCAL_PLUGINS.md#actions-on-a-selection). Eight registered a draft with no observed change in the examples. **Settings controls** finds 91 tested editors on main and 89 in v0.1.56. In [separate switch tests](docs/research/COMMUNITY_COVERAGE.md#test-a-setting) on main, 41 plugins retained a change while off and 21 while running. The groups overlap.
- Of [112 themes](docs/research/COMMUNITY_COVERAGE.tsv), 90 produced some local styles. Another 18 needed linked CSS. The compiler mapped colors in 96 themes and found 28 wallpaper sources. Of 108 translated stylesheets, 92 changed visible pixels on a native test form. [Repository recovery](docs/GETTING_STARTED.md#recover-missing-styles) is tested separately on five original themes. See [how the checks work](docs/research/COMMUNITY_COVERAGE.md) for limits on visual coverage.

**Vencord** · In [local import tests](docs/VENCORD_COMPAT.md#local-vencord-imports), all 168 intact plugin folders compiled to the same bytes as their repository counterparts with the shared files available. The table separates compilation from runtime behavior.

| Pinned Vencord catalog | Result |
| --- | ---: |
| Compiled | 168 / 168 |
| Loaded | 168 / 168 |
| Ordinary startup and shutdown | 24 / 168 |
| Title bar buttons that need a [free slot](docs/LOCAL_PLUGINS.md#use-vencord-toolbox) | 1 / 168 |
| Starts when a [voice control is visible](docs/LOCAL_PLUGINS.md#show-call-duration) | 1 / 168 |
| Registered and removed a [keyboard listener](docs/LOCAL_PLUGINS.md#vencord-keyboard-listeners) | 2 / 168 |
| Additional entries with a [local draft](docs/LOCAL_PLUGINS.md#use-a-local-draft) | 14 / 168 |
| Menu registration only | 3 / 168 |
| Settings editors with controls, tested separately | 97 / 168 |

The 45 successful start and stop cycles include 14 local drafts, three menu registrations with no demonstrated action, two keyboard listeners, one voice panel and one title bar button. A draft works with text you provide. Live Discord features require a separate connection. [Check an individual plugin](docs/research/VENCORD_RUNTIME.tsv), [see verified actions](docs/IMPLEMENTATION_STATUS.md) or [read the compatibility goals](PLAN.md#what-counts-as-compatible).

- [SpotifyControls](docs/LOCAL_PLUGINS.md#choose-a-music-source) uses the original component. [A local Windows player](docs/IMPLEMENTATION_STATUS.md#playlist-controls) confirmed pause, seek, resume, next, both Previous actions, shuffle and repeat. Real Spotify playback remains unverified. The panel can still cover channels or appear above voice controls [during a call](docs/VENCORD_COMPAT.md#placement-in-phoenix).
- [Original settings](docs/LOCAL_PLUGINS.md#try-the-original-color-and-voice-editors) include [ClientTheme’s color picker](docs/GETTING_STARTED.md#use-an-original-plugin-to-change-colors) and VcNarrator’s voice list. [File prompts](docs/LOCAL_PLUGINS.md#share-files-with-a-plugin) tell you which plugin requested a file and what it will receive.
- [Local drafts](docs/LOCAL_PLUGINS.md#use-a-local-draft) let you preview edits, count characters, add timestamps or open [plugin menus for links and mentions](docs/LOCAL_PLUGINS.md#open-a-menu-for-a-mention-or-link). Choose **Open draft** to try one in a private window. You decide what to copy into Discord.
- **Plugin graphics** support [local images and Canvas 2D](docs/LOCAL_PLUGINS.md#draw-local-images) through the native renderer. Settings follow your theme colors and keep labels readable.
- [BetterDiscord visuals](docs/LOCAL_PLUGINS.md#plugin-documents-and-animation) can follow window focus and visibility, animate text and respond to CSS transitions.
- [Notices](docs/VENCORD_COMPAT.md#notices), [toasts](docs/VENCORD_COMPAT.md#toast-messages) and [in-app notifications](docs/VENCORD_COMPAT.md#in-app-notifications) support a subset of both plugin APIs.
- Most Discord layout selectors and plugins that depend on unavailable Discord internals, including SpotifyCrack, remain unsupported.

If a plugin prevents startup, hold **Shift** while opening BetterPhoenix. [Safe mode](docs/GETTING_STARTED.md#start-with-plugins-paused) lets you disable one plugin and resume the others.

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
