# Getting started

Download the precompiled Windows app, extract it, and open BetterPhoenix. See [Current support](COMPATIBILITY.md) for the preview's tested scope.

## Download and first launch

1. **[Download BetterPhoenix-windows-x64.zip](https://github.com/Ludoonus/BetterPhoenix/releases/latest/download/BetterPhoenix-windows-x64.zip)** from the [official releases](https://github.com/Ludoonus/BetterPhoenix/releases). The release page includes checksums and notes.
2. Extract the **entire ZIP** into a folder you can write to, on the drive where you want to keep the app and settings.
3. Open **betterphoenix.exe**. Setup shows your native Discord channel and Phoenix version. Use **Change** if you have more than one channel. For a shortcut, check **Add Discord with BetterPhoenix to the Start menu**. Choose **Install and open**.
4. In Discord, open the **User Settings** gear. Choose **BetterPhoenix** beside the close button. Use the tabs for **Appearance**, **Background**, **Themes**, **Quick CSS**, **Plugins**, **Discover**, **Client** and **Updates**. **Back to Discord** returns to the underlying settings page.
5. If Discord was already running, plugin settings are available immediately. For live themes and attached panels, quit Discord from the tray and open **betterphoenix.exe** again. Use the **Discord with BetterPhoenix** shortcut or **betterphoenix.exe** for future launches.

Choose **Find** or press **Ctrl+K** with focus inside BetterPhoenix. Type a setting or an add-on name. Use **↑** and **↓** to choose a match, then **Enter** to open it. For installed plugins and themes this selects the item and leaves its enabled state alone. To open an installed plugin’s editor directly, select its result and choose **Configure…** or press **Ctrl+Enter**. A disabled plugin prompts before running any code. Declining returns to **Plugins** with that plugin selected. **Esc** or **Back** returns to your previous control and preserves unsaved Quick CSS. On a narrow pane, open Find to reach the data folder.

For a running plugin, type **open draft** or **local commands** to find the actions it currently offers. Choose a result and press **Enter**. A draft opens a local input window. A command list lets you choose a command and fill in its arguments before selecting **Run locally**. Searching alone never runs a command. If you disable the plugin its actions disappear. To start from a Phoenix field, [allow a selection shortcut](LOCAL_PLUGINS.md#review-selected-text) in **Plugins → Details**. You can review an edit before replacing a fully selected line.

After two characters, Find also searches the included catalog index. Try **bd permissions viewer**, **radial-status** or **vc copy user urls**. Check the source and the test result at the bottom. Typing stays offline. **View catalog** can fetch the current BetterDiscord list or the pinned Vencord archive. A verified local Vencord copy works offline. If the item has disappeared, search again. [Review and install](#browse-add-ons) is a separate step. Imports start disabled.

With focus inside BetterPhoenix, use **Ctrl+Tab** and **Ctrl+Shift+Tab** to change pages. When a tab has focus, use **Left** or **Right** to move one page, **Home** for the first and **End** for the last. Press **Esc** to return to Discord settings.

![Setup showing the detected Discord channel, Phoenix build and Install and open button](../assets/screenshots/setup-windows.png)

**Where things live.** Setup stores the channel in `data/.local/installed-channel.txt`. Each launch locates the current native build for that channel. Keep the whole extracted folder together, including **data**, when moving or updating. BetterPhoenix runs from that folder and leaves the Discord installation unchanged. It requires no Node.js, Git, developer tools or embedded browser.

**Start menu shortcut.** This option is off by default. To add or remove it later, open **Manage installation…**, change the checkbox and choose **Repair and open**. If a shortcut with the same name belongs to another copy, Setup leaves it alone and hides the option. The shortcut points to the folder you extracted. Remove it before moving that folder and add it again afterward.

**Settings colors.** Enabled themes, Quick CSS and supported plugin colors can change the Settings pane. When labels would be hard to read, the pane adjusts their contrast locally. The colors saved in your theme stay unchanged.

**If the button is missing.** Make sure the BetterPhoenix tray icon is present. Restore Discord, open User Settings and allow a moment for detection. The integration uses native Windows controls positioned over the Settings content area. It depends on the window layout exposed by Phoenix. On an unsupported build, quit BetterPhoenix from the tray and run `betterphoenix.exe --page appearance` to access the recovery editor. Hold **Shift** at startup to pause plugins.

**Repair or uninstall.** Right-click the BetterPhoenix tray icon and choose **Manage installation…**, or run `betterphoenix.exe --setup`. Save changes first. **Repair and open** checks the selected channel again. **Uninstall** removes the registration, removes the matching Start menu shortcut if present and stops the host. A shortcut that points to a different copy or has custom arguments is left alone. Restart Discord normally to finish. Your **data** folder remains available for backup or reuse.

The preview binaries are unsigned. Review the official release and its published checksum before deciding to run a downloaded executable.

## Verify the download

In the download folder, run this PowerShell command. Compare the full hash with the **SHA-256** printed in the [release notes](https://github.com/Ludoonus/BetterPhoenix/releases/latest) for the version you downloaded. If it differs, discard the ZIP and download it again.

~~~powershell
Get-FileHash -Algorithm SHA256 -LiteralPath .\BetterPhoenix-windows-x64.zip
~~~

### Already using BetterPhoenix?

**v0.1.4 and older** require a [one-time manual upgrade](UPDATES.md#upgrade-from-v014-or-earlier). Back up your entire app folder first. Starting with v0.1.6, the app can install future updates from the same ZIP you use for a fresh download.

## Requirements

| Use | Requirements |
| --- | --- |
| Run Setup | Windows 10/11 x64 and a writable extracted app folder |
| Apply appearance to Discord | Your existing native Windows Phoenix client and account access; compatible rendering is still experimental |
| Build from source | Git, Node.js 22+, installed x64 MSVC C++ tools and a Windows SDK with C++/WinRT headers |

For offline theme editing, close Setup or quit the host and run `betterphoenix.exe --page appearance`. Phoenix mobile access does not establish Windows availability. The app uses your installed client and does not download a replacement Discord build or change account eligibility.

## Make it yours

1. In **Appearance**, start with Ember, Midnight or Moss. Name your theme and [choose a color](#change-a-theme-color).
2. In **Background**, choose or drop a local image, or use **Ctrl+V** to paste a PNG or bitmap. **Ctrl+Z** restores the last image and its crop after replacement or removal.
3. Choose **Fill** to cover the window or **Fit** to show the whole image. Drag the image or press **Ctrl + arrow keys** to move it. **Zoom** goes from 100% to 400%. If the picture already fits along an axis, zoom in to move it along that axis. **Reset crop** returns to centered Fill. Switching modes also resets zoom and position.
4. Start with background opacity at 100% and panel opacity at 40% to see the image through chat. Raising panel opacity can make text easier to read unless a stylesheet sets a lower limit. To hide the image everywhere, remove it.
5. Choose **Save and apply**. The footer distinguishes saved files from live native renderer status.
6. Use **Export theme** to create a portable theme directory. Keep the configuration and image together to preserve placement.

The preview shows image framing. It uses the connected window's proportions when available and starts at 16∶9 otherwise. Opacity and panel colors are easiest to judge in Phoenix itself.

Images are fully decoded before acceptance, with source limits of **20 MiB / 32 megapixels**. Supported EXIF orientation is applied and output is a PNG with a longest edge of at most **4096 pixels**. Input formats depend on available Windows WIC codecs; animated images use their first frame. Invalid replacements keep the prior image.

### Change a theme color

Open **Appearance** and select a swatch. The name under each color tells you where it came from.

![Active colors from a theme, Quick CSS and personal choices in the native manager](images/active-colors.png)

| Source | What happens when you choose a color |
| --- | --- |
| Palette | You edit the starting palette. Selecting another preset replaces it. |
| Plugin | You can override the active plugin color. Disabling the plugin removes its temporary colors. |
| Theme or Quick CSS | Your choice becomes **Custom**. The CSS stays intact. |
| Custom | You change your saved choice. It stays in place when you switch presets or reorder themes. |

In the Windows picker, paste `#1752BF` or `#FA7` into **Hex color**. The leading `#` is optional. RGB and hex update together. Select **OK** to preview, then **Save and apply** to keep the change. **Cancel** leaves the swatch alone. Use [CSS transparency](#panel-and-border-transparency) for translucent colors. The picker sets an opaque color.

**Restore colors** returns one custom color to the current theme, Quick CSS, plugin or starting palette. With several choices, select the color to restore or choose **Restore all colors**. Restoring a color also restores any transparency supplied by the current CSS.

If you see **CSS preview paused**, open **Themes** or **Quick CSS** and review the error or pending link. The swatches show the starting palette and any personal choices while the sheet is incomplete. An edit made during the pause stays **Custom** when the preview resumes.

### Use an original plugin to change colors

1. In **Plugins → Browse Vencord**, install **ClientTheme** from the pinned source. Check the plugin, then choose **Enable**.
2. With Phoenix open and the plugin enabled, choose **Settings → Open in Phoenix**. Select the swatch beside **Theme Color**. Enter a hex value or use the sliders, then choose **Save color**.
3. In **Appearance**, look for **Plugin** under the affected swatches. Colors marked **Custom**, **Quick CSS** or **Theme** keep their current values.
4. Disable the plugin to restore your previous colors. You can also pick a swatch, choose your own color and use **Save and apply** to keep it.

![Appearance showing a green sidebar from ClientTheme, a custom server rail and text from Quick CSS](../assets/screenshots/plugin-colors.png)

To edit while the plugin is disabled, choose **Configure** and approve the prompt. The new color stays in plugin settings until you enable it. Changes you make on the **Appearance** page reach Phoenix only after **Save and apply**.

Leave BetterPhoenix running in the tray. If you upgraded while Phoenix was open, reconnect once to load the updated renderer. [How plugin colors work](VENCORD_COMPAT.md#colors-from-enabled-plugins) explains which surfaces can change.

## Install and manage themes

**Available in v0.1.14 and later.** On v0.1.13 and earlier, use [Quick CSS](#quick-css-and-plugins-in-the-new-preview) to edit a single copy.

1. Open **Themes**. Drop a `.theme.css` file, a plain CSS file, a local folder or a ZIP onto the list. You can also choose **Add theme** or paste a direct HTTPS stylesheet address and choose **Add link**. Try [Lagoon](../examples/Lagoon.theme.css) for a self-contained example.
2. For files with imports, choose **Load linked CSS**. Review the sites before approving. If you see **GitHub CSS** in Discover, [recover the author’s files](#recover-missing-styles) from the same revision. A theme made entirely of links starts disabled. Load its styles and then choose **Enable**.
   If a site reports a missing file (HTTP 404 or 410), **Missing theme files** lets you decide whether to use the styles that did load. Choose **No** to keep the current copy. If nothing useful downloaded, the import stops. Quick CSS still requires a complete download.
3. Select a row. Use **Enable** or **Disable**, then **Move up** or **Move down**. Enabled styles load from top to bottom. Quick CSS follows them. CSS specificity and `!important` still apply. The swatches also include personal colors from **Appearance**.
4. For an image, choose **Use background** on the theme that provides it. Check the source and approve the image separately. A saved background is independent of theme order. Change or remove it on **Background**.
5. Choose **Save and apply** or press **Ctrl+S**. Theme previews can already affect plugin panels and the current-page outline. The native palette needs a [connected Phoenix client](#use-the-native-windows-renderer).

To bind a key to a theme, use the original [Toggle Your Stuff plugin](LOCAL_PLUGINS.md#switch-themes-and-plugins-with-a-shortcut). The **Plugins** list accepts the shortcut while selected. To use it in Phoenix, choose **Details**, select the same key, and choose **Allow in Phoenix**. A shortcut updates the preview when you have unsaved edits. Otherwise it updates the saved theme switches.

![Themes in a 920 × 720 test window with Lagoon enabled and the original ClearVision and midnight entries disabled](../assets/screenshots/theme-library.png)

**Keyboard.** Focus the theme list. Press **Space** or **Enter** to toggle the selected theme, **Ctrl+Up** or **Ctrl+Down** to move it and **Delete** to remove it. **Undo** restores the previous list once. **Ctrl+Z** also works while the list has focus. Removing a row keeps the original file on disk.

### Recover missing styles

Some older themes point to sites that stopped serving their stylesheets. In **Discover → Browse BetterDiscord**, look for **GitHub CSS** under **Needs linked CSS**. Install the theme or drop an unchanged copy of the tested file into **Themes**. Choose **Load linked CSS**.

- **Yes** downloads from the listed sites. BetterPhoenix checks the GitHub files against the original revision, byte count and SHA-256. A mismatch stops the import.
- **No** on the recovery prompt lets you review the theme’s original links instead.
- **Cancel** leaves the current theme untouched.

If a stylesheet refers to additional sites, **Review linked sites** names them before any new request. **Yes** includes those sites. **No** keeps the styles you already approved. **Cancel** discards the download. A theme can look different without the additional files.

Choose **Enable** if the theme is off, then **Save and apply**. Recovery applies to an [exact set of original files](research/repository-styles.json) in the theme library. It does not rewrite the source or grant plugin network access.

**Offline copies.** BetterPhoenix keeps the original entry bytes, any resolved local imports and the last approved download separately. It does not reread the source folder or download styles on restart. Use **Refresh styles** to request a new copy from the listed sites. Reselect the original local file or ZIP to restore access to a relative image after restarting. Reimporting an unchanged entry keeps its saved styles.

A profile holds up to 32 themes, 8 MiB of source and cached CSS in total, and 4 MiB of enabled CSS. Each theme can use up to 3 MiB including its imports. Quick CSS and a watched file each have a 512 KiB limit. A failed save keeps the previous working revision. [Supported selectors and limits](COMPATIBILITY.md) still apply.

### Find the rule behind a color

In v0.1.18 or later, choose **Details** on **Themes** or **Quick CSS**. The list uses the current theme order, mode and unsaved CSS. Select a row to see the winning selector and property, or the reason a rule was skipped.

- **Go to line** selects the declaration in Quick CSS. This also works on an incomplete rule.
- For a theme file, use **Show theme** to select its library row. A line marked **combined CSS** belongs to the expanded stylesheet, including approved imports. It can differ from the original file.
- **Appearance** is your starting palette. **Custom** is a personal choice. Select it to see which source [Restore colors](#change-a-theme-color) will reveal. **Midpoint** marks a solid accent sampled from a gradient. A plugin panel can still draw the supported gradient.
- **Back** closes the list. Opening details does not save or download anything. At most 48 skipped rules are listed.

![The native theme details list shows the source of each color and explains the sampled accent](../assets/screenshots/theme-details.png)

### Check plugin selectors

Large themes can exceed the panel budget. **Add-on rules and shared colors** means the compiler kept rules targeting add-on classes and IDs, including their media conditions. **Shared colors only** means those extra rules also exceeded the limit.

Keep the plugin panel visible in Phoenix. In BetterPhoenix, open **Quick CSS** or **Themes**, choose **Details**, then scroll to **Plugin styles**. The list checks the current stylesheet against open plugin panels. You can try an unsaved change before choosing **Save and apply**.

![Quick CSS details showing one matching SpotifyControls player, one unmatched selector and the original source line](images/plugin-selectors.png)

| Result | What to do |
| --- | --- |
| **1 match** or more | Select the rule to see its property and source. If the panel still looks unchanged, check for a more specific selector or an inline style. |
| **No match** | The selector was accepted. Check whether the right panel is open and whether the selector depends on a state such as focus. |
| **No open panel** | Open the plugin in Phoenix. A media player may need to be playing first. |
| **Unavailable** | The worker could be busy or still applying a change. Give the preview a moment, then reopen **Details**. |
| **Skipped** | Check the explanation and the suggested change in **Source and effect**. |

Use **Go to line** for Quick CSS or **Show theme** for an imported file. **Back** closes the report. Reopen **Details** for a new reading after a panel changes. The report lists up to 48 selector entries, with matches first. It counts elements in plugin panels. Native Discord channel rows, menu popups and other windows are outside this check.

**Native theme off** means the Phoenix theme renderer is disconnected. Plugin panels can still preview CSS independently.

## Quick CSS and plugins in the new preview

Choose **Disable Quick CSS** and then **Save and apply** to see your theme without the override. The editor keeps your text, including an unfinished rule. Choose **Enable Quick CSS** and save to bring it back. You can also change this switch from [Vencord Toolbox](LOCAL_PLUGINS.md#use-vencord-toolbox).

Open **Quick CSS** to paste a snippet, choose **Import CSS**, or drop a local UTF-8 CSS file or [theme folder](#import-a-theme-folder) up to 512 KiB. Select **Save and apply**. To change the chat and accent colors, try this snippet.

```css
:root {
  --background-primary: #182033;
  --accent-color: #ff9768;
}
```

Quick CSS follows enabled themes. **Clear CSS** removes your draft and reveals styles underneath. [Custom colors](#change-a-theme-color) stay active until you restore them. Importing a file copies its text and local imports into the editor. Changes to the original file stay separate. Review the swatches and skipped rules before saving, especially for themes with [linked stylesheets](IMPLEMENTATION_STATUS.md#unmodified-theme-entry-files). A failed save preserves the previous theme.

To try a complete local example, download [Lagoon.theme.css](../examples/Lagoon.theme.css) and drop it into **Quick CSS**. The chat turns dark blue and the accent turns mint. The optional SpotifyControls rules use the same mint color at 90% opacity and give the Play and Pause icons a gold fill.

You can define color channels once and reuse them in `rgb()`, `hsl()`, `oklab()` and `oklch()`. Plugin panels can also use transparency. If your theme has no explicit accent, the editor can use an opaque `--main-color`.

### Use an installed font

In **Quick CSS**, try this example and choose **Save and apply**. It changes the BetterPhoenix settings pane and supported plugin text.

```css
:root {
  --font-primary: Tahoma, sans-serif;
  --font-display: Georgia, serif;
  --font-code: "Courier New", monospace;
}
```

The first available local family in each list wins. A root or body `font-family` can override the primary choice. This does not download fonts or change Discord’s own message text. Remove the declarations and save to restore the theme’s choices.

### Watch a CSS file

Keep your editor open while you tune colors, borders or plugin styles. You can try this with the [Lagoon example](../examples/Lagoon.theme.css).

1. Save a copy of any Quick CSS you want to keep. **Watch file...** replaces the current Quick CSS when the file first applies.
2. Enable Quick CSS and choose **Save and apply**. Choose **Watch file...**, select a local UTF-8 `.css` file and check its full path before confirming.
3. Save in your editor. BetterPhoenix applies supported rules after a brief pause. You can leave the manager in the tray. A locked or empty file keeps the last successful save. If the editor holds a lock for more than a second, save again after it releases the file.
4. Choose **Stop watching** to keep the latest saved CSS. Editing the theme in BetterPhoenix or quitting also stops the watch. Choose the file again after a restart.

Use one self-contained file up to 512 KiB, outside the app’s managed `.local` folder. Network shares, links and `@import` rules are unavailable here. For a theme with several files or a new wallpaper, use [Import CSS](#import-a-theme-folder). Watching never writes back to your source.

### Style a plugin label

Use the original plugin’s classes or IDs. This example adds a checkmark after a selected option in a plugin panel.

```css
[aria-checked="true"]::after {
  content: " ✓";
  color: var(--text-normal);
}
```

A panel can draw up to 128 generated boxes. Use `::before` or `::after` with quoted text, an empty string for decoration, or a label from `attr(aria-label)`, `attr(title)` or `attr(data-…)`. The label stays outside the plugin’s DOM and cannot intercept input. The `:empty` selector ignores generated content and treats whitespace as text. Images, counters and other generated resources are unsupported. If an imported theme would overflow the stylesheet budget, **Details** reports when its decorative rules were omitted.

### Style a plugin slider

In v0.1.22 or later, open **Quick CSS** while SpotifyControls is visible. Paste this rule below your current CSS, then choose **Save and apply**.

```css
#app-mount .slider_Hh86-r {
  &:has(> .bar_Hh86-r + .barFill_Hh86-r):has(input[type=range]) {
    > .bar_Hh86-r:nth-of-type(1) {
      height: 18px !important;
      top: 1px !important;
      background: #12d89f !important;
    }
  }
}
```

Look for a thicker mint track on the player. Change `range` to `text` and save again. The rule should stop matching. Remove the snippet and save to restore your styles. This example uses [plugin panel selectors](VENCORD_COMPAT.md#quick-css-on-plugin-panels). It leaves Phoenix’s own volume sliders alone.

### Keep a plugin inside its container

A theme can limit a plugin’s children to their parent with [overflow clipping](VENCORD_COMPAT.md#keep-content-inside-a-plugin-panel). If you see content extending past a panel, use **Quick CSS → Details** to find the containing element. Try `overflow: hidden;` on that container. Choose **Save and apply**. Delete the rule and save again to restore the plugin’s own styles.

For a long list inside a plugin, select its container in **Quick CSS → Details**. Replace `.my-list` with the container’s class. A height limit gives the contents a reason to scroll.

~~~css
.my-list {
  max-height: 240px;
  overflow: hidden auto;
  overscroll-behavior-y: contain;
  scrollbar-width: thin;
  scrollbar-color: #899dfa #212431;
}
~~~

The wheel scrolls the list under the pointer. With the list focused, try **Tab**, **Page Up** and **Page Down**. Remove `overscroll-behavior-y: contain` to let the parent scroll at the end of the list. These styles affect plugin content only. Space in Discord’s channel list is unchanged.

On the development branch after v0.1.56, themes can also style individual scrollbar parts in plugin settings, menus and scrolling lists. Try this in Quick CSS to give a thumb a transparent margin around its fill.

~~~css
::-webkit-scrollbar { width: 10px; height: 10px; }
::-webkit-scrollbar-track { background: #212431; }
::-webkit-scrollbar-thumb {
  background: var(--brand-500, #899dfa);
  border: 2px solid transparent;
  border-radius: 5px;
  background-clip: padding-box;
}
~~~

Use `::-webkit-scrollbar-thumb:horizontal` or `:vertical` to target one direction. A standard `scrollbar-color` pair or `scrollbar-width: thin` takes precedence over these rules. Reset both properties to `auto` on the list to use the theme’s individual parts. Hiding a bar leaves keyboard and wheel scrolling available. Thumb hover and drag styles are unsupported.

### Arrange plugin controls

In **Quick CSS**, target the plugin’s container and use `flex-direction: row-reverse` or `column-reverse` to flip its main axis. Set `order: -1` on a child to place it before siblings with the default order. Keyboard navigation keeps the original source order. On a control with an explicit size, `box-sizing: border-box` keeps the border and padding inside that size. With `content-box` they add to the outer size.

These rules affect plugin layouts. The Discord channel list and sidebar still use Phoenix’s own layout.

### Style a plugin background

In **Quick CSS**, use a selector from the plugin’s stylesheet. This example adds a narrow highlight to the bottom of every button in a native plugin document.

```css
button {
    background: #17181f linear-gradient(to right, #7b8fff, #ec91cd)
        left bottom / 100% 3px no-repeat;
}
```

To move the stripe, change `bottom` to `top`. To remove it, delete the rule. The same [background controls](VENCORD_COMPAT.md#background-images-on-plugin-panels) work with small embedded images. Use **Background** for a full Discord wallpaper.

### Panel and border transparency

In v0.1.12 and later, the **Panel opacity** slider sets an upper limit when a wallpaper is active. The theme can make individual panels more transparent. Without a wallpaper, BetterPhoenix blends translucent surfaces with your original **Appearance** colors. A border can use transparency in either case. Text and accents still need opaque colors.

Try these rules in **Quick CSS**. The sidebar is set to 25%, the chat to 50% and neutral borders to 20%.

```css
:root {
    --background-secondary: rgb(18 24 33 / 25%);
    --background-primary: rgb(18 24 33 / 50%);
    --border-subtle: rgb(215 225 255 / 20%);
}
```

The renderer applies surface opacity to recognized panels. Buttons and small controls can keep their original opacity. **Clear CSS** restores the base palette. The native theme CSS in an export includes the compiled transparency. The standalone palette JSON contains RGB colors.

```css
:root {
  --mint: 165 70% 70%;
  --accent-color: hsl(var(--mint));
}
.example { background-color: hsl(var(--mint) / 25%); color: oklch(75% 0.1 215); }
```

### Relative colors and surface selectors

Version 0.1.13 can derive an accent or a translucent background from another color. Paste this into **Quick CSS** to try it.

```css
:root {
    --ink: rebeccapurple;
    --accent-color: hsl(from var(--ink) calc(h + 20) s l);
}
[class^="chatContent_"] {
    background: rgb(from var(--ink) r g b / 40%);
}
```

Existing themes can also set surface colors through recognizable Discord selectors. BetterPhoenix checks the theme’s palette variables first, then uses matching background declarations to fill missing colors.

| Native surface | Recognized selectors |
| --- | --- |
| Server rail | CSS modules named `guilds` or `guildList`, or `[data-list-id="guildsnav"]` |
| Channel list | `sidebar` or `channelList` modules, `#channels` or `[data-list-id="channels"]` |
| Chat | `chat` and `chatContent` modules, or `[data-list-id="chat-messages"]` |
| Popovers | `popout` or `popover` modules |

A module selector can include the original class hash or a class prefix such as `[class^="sidebar_"]`. You can scope these rules to the current theme or `#app-mount`. The compiler skips ambiguous matches, interactions such as `:hover`, and unrelated descendants when choosing a global color. It can combine translucent chat content with the chat surface below it. Arbitrary CSS layout rules still require native support.

### Choose a theme mode

Use the **Mode** menu in **Quick CSS** to select Dark, Light, Darker or Midnight. This selects the matching Discord class in the stylesheet. It leaves Discord’s own appearance preference alone. Dark is the default for older profiles. **Save and apply** remembers your selection, and changing the mode leaves the CSS text intact.

**Compare before saving.** Open **Themes** or **Quick CSS**, then choose **Details → Compare modes**. Each row shows the eight colors you would get with your current themes, personal overrides and unsaved CSS. Select a row to see the hex values, how many colors come from CSS and whether the theme offers a background. Choose **Use mode** to preview it and **Save and apply** to keep it. **Theme details** returns to the report. A pending style link needs your review first.

BetterPhoenix reads supported palette variables from `html`, `:root`, `body` and the selected theme class. It understands simple `:is()` and `:where()` lists, light and dark `prefers-color-scheme` queries, and a single named `@container` style test. If a theme registers a keyword like `on` or `off` with `@property`, its default can activate that test. [See the exact coverage](IMPLEMENTATION_STATUS.md#css-modes-and-palette-coverage) and [transparency rules](#panel-and-border-transparency).

### Open a theme ZIP

**Version 0.1.11 and later** can open a ZIP directly. On v0.1.10, extract the theme and [open its folder](#import-a-theme-folder).

1. Open **Quick CSS → Import CSS** and choose the ZIP, or drop it onto **Quick CSS**. A single theme opens in the editor. For a collection, search the filenames, select the theme and choose **Add selected**.
2. Review the preview. **Load linked CSS** lets you review external sites separately. To use an included wallpaper, select **Use background** and check the ZIP and image paths before approving.
3. Choose **Save and apply**. The combined CSS and any approved wallpaper are saved locally. You can close the app and move the ZIP. Reopen the original ZIP to select another image or pick up changes.

BetterPhoenix prefers `.theme.css` files. If a ZIP has none, the CSS picker lists plain `.css` files. Relative imports and backgrounds resolve against their own stylesheet inside the archive. Paths are case sensitive. No files are unpacked beside the ZIP. If the ZIP changes after preview, reopen it before approving a background.

Use a local ZIP up to 32 MiB with at most 16,384 entries and 512 candidates. The [folder import limits](#import-a-theme-folder) also apply to the combined CSS. Backgrounds can be PNG, JPEG or WebP up to 20 MiB.

### Import a theme folder

1. Keep the CSS files and subfolders together.
2. Open **Quick CSS** and drop the folder there. BetterPhoenix picks the single `.theme.css` file at the top level, or a single plain `.css` file. If there are several candidates, drop the main file instead.
3. Review the combined stylesheet and the preview. **Save and apply** stores an editable copy in your profile. You can then move the original folder. To pick up later changes, import it again.

**Version 0.1.6** also accepts `screen`, `all` and light or dark `prefers-color-scheme` conditions on imports and media rules. For example, `@import "night.css" screen and (prefers-color-scheme: dark);` applies in Dark, Darker and Midnight modes. The editor keeps both variants so changing **Mode** works offline. The same conditions apply to approved CSS links. Both variants may be downloaded during import. Unsupported conditions such as width queries stay inactive.

Try the [Dusk folder](../examples/Dusk/Dusk.theme.css) from the source download. Its main file imports [palette.css](../examples/Dusk/colors/palette.css), which imports [tones.css](../examples/Dusk/colors/tones.css). [Player styles](../examples/Dusk/player.css) are optional. The last declarations in the main file set the final lavender accent and light text.

Use relative paths such as `@import "colors/palette.css";` or `@import url("player.css");` before the first style rule. Imports resolve from the file containing them. Each imported section is marked in the editor. The loader accepts up to 64 file reads, 12 levels including the entry, and 512 KiB total including editor formatting. Repeated imports count each time. Missing files, circular imports, links and paths outside the entry folder stop the import before the editor changes.

Opening a file skips network access. Use [Load linked CSS](#load-linked-css) for supported external stylesheets. Pasted CSS has no folder to resolve imports against. Drop the main file to load its local dependencies. For a theme with an HTTPS wallpaper, see [Use a theme background](#use-a-theme-background). Arbitrary Discord layout rules remain unsupported.

You can also open a theme from PowerShell in the extracted app directory. Supply the absolute path to a file or folder.

```powershell
.\betterphoenix.exe --import-css "D:\Themes\Dusk"
```

### Use a CSS gradient

In v0.1.21 or later, open **Quick CSS**. Try a linear gradient, or open a theme with a single global gradient.

```css
:root {
    --ocean: #102043;
    --background-image: linear-gradient(125deg, var(--ocean), #22586e 61%, #163433);
}
```

For a soft glow near the upper left, replace the rule above with this one.

~~~css
body {
    background-image: radial-gradient(ellipse at 18% 10%, #51386e, #1e2037 52%, #0d111c);
}
~~~

Choose **Use background…**, check **Background**, then **Save and apply**. The manager renders a local PNG once, using the current client size when available. With Phoenix closed it uses a 1920 × 1080 canvas. It keeps the resulting image offline. **Remove** and **Undo** work the same way as for a photo. Clearing Quick CSS leaves your chosen background in place.

Use one `linear-gradient()` or `radial-gradient()` in `background-image`, a gradient-only `background` or `--background-image`. The importer resolves variables in the selected mode. It supports direction, circular and elliptical sizes, percentage color stops and transparency. [Check the supported syntax](VENCORD_COMPAT.md#panel-gradients). Multiple image layers, repeating gradients and unresolved expressions stay unapplied. Change a variable or switch modes and choose **Use background…** again to update the image. A gradient on a plugin button stays on that button.

### See palette changes in plugins

For imported themes, BetterPhoenix also recognizes older accent names such as `--mainColor` and `--accentcolor` when a standard accent is absent. An edited palette slot supplies the corresponding color names for plugin panels. For example, **Accent** supplies `--brand-500` and **Chat** supplies both `--background-primary` and `--background-base-low`. Explicit rules in the plugin and Quick CSS take precedence. A plugin that paints a fixed color or an image can still look different. Plugin workers see the selected mode, resolved display colors and the chosen gradient when present. The appearance API excludes file paths and account preferences.

### Use a theme background

1. Select an imported theme in **Themes** or drop the file into **Quick CSS**. If a separate stylesheet supplies the image, [load linked CSS](#load-linked-css) first.
2. Choose **Use background…** on that page. Review the full path or URL before choosing **Yes**. A local image stays on your computer. For a web image the site sees one download request. Approving a stylesheet never approves an image.
3. Open **Background** to preview, crop or undo the change. **Save and apply** keeps a local PNG. Reopening the app uses that copy offline. Clearing CSS leaves the chosen image in place. Use **Background → Remove** to clear it.

For file and URL backgrounds, use one JPEG, PNG or WebP image in a global `background-image`, a URL-only `background` or `--background-image`. The editor resolves variables in the selected mode. Imported themes can also supply a single fallback such as `--app-bg` or `--bg-image` when the standard names are absent. If multiple fallback names compete, set `background-image` explicitly. The importer also recognizes one visible background on the app surface or its empty `::before` or `::after` layer. For example, a theme can clear the page background and use `#app-mount::before` for artwork. Personal background rules take priority. Changing modes never replaces the saved image automatically.

Images are limited to 20 MiB and 32 megapixels. Redirects, query strings, animated backgrounds and multiple image layers are unsupported. A single supported gradient renders to a local image.

#### Wallpaper filters

Choose **Load linked CSS** first if the theme imports a separate stylesheet. Then choose **Use background…**. For a file or download, review the image source and effects before approving the copy. Preview the result under **Background** and save. The original file stays unchanged.

BetterPhoenix reads `filter` on the wallpaper and `backdrop-filter` on a matching empty `::before` or `::after` layer. It applies the effects in order once when preparing the PNG. Choose **Use background…** again after editing the CSS.

```css
body {
    background-image: url("sky.png");
    filter: brightness(85%) blur(5px) saturate(120%);
}
```

The importer accepts up to eight effects, including one blur. Use `brightness`, `contrast`, `grayscale`, `hue-rotate`, `invert`, `opacity`, `saturate` and `sepia`. Numbers, percentages, angle units and simple `calc()` expressions work where the function accepts them. Blur uses 1–32 normalized image pixels, so zooming scales it. Use `none` to remove all filters or `blur(0)` to remove blur.

Unsupported or ambiguous chains leave the wallpaper unfiltered. Live blur behind individual panels and SVG filters remain unavailable.

#### Relative images and placement

Available in v0.1.8 and later. Drop the main stylesheet or its folder so BetterPhoenix knows where the image belongs. For example, `parts/colors.css` can point at `url("../images/sky.png")` inside the same theme folder. The combined editor copy adjusts the path and leaves the source files alone. You can use up to 512 distinct image references. Links to other folders, absolute file paths and encoded paths are unsupported.

Pasting CSS does not grant access to files. Clearing the editor or restarting forgets the folder. The saved PNG still works offline. Reopen the original theme to pick another local image. In a linked stylesheet a relative image resolves against the stylesheet’s HTTPS URL and still requires your approval.

The editor can also use size and alignment from a single background layer. For example, a theme folder containing a stylesheet and an `images` subfolder can use this rule.

```css
body {
    background: url("images/sky.png") right top / contain no-repeat;
}
```

Choosing **Use background…** in this example fits the entire image against the upper right corner. `contain` selects **Fit** and `cover` selects **Fill**. Separate `background-size` and `background-position` declarations also work. Use one or two alignment keywords or percentages from 0% to 100%. Pixel offsets, tiling and scrolling effects are unavailable. Reapply the background to use later CSS placement changes. Manual changes in **Background** still work.

### Load linked CSS

1. Open **Quick CSS**. Drop a theme file or paste a direct HTTPS link ending in `.css` into the editor. You can also paste a stylesheet beginning with `@import` rules.
2. Choose **Load linked CSS**. Review the sites and choose **Yes** for this download only. **No** keeps the editor as it is. **Cancel download** stops the current load.
3. Review the palette count and the CSS. **Save and apply** keeps the combined copy in your profile. Restarting and editing work offline. To refresh it, reopen the original file or paste its link again.

The manager contacts only the listed sites. Each one can see your request. It downloads CSS over HTTPS on the default port and accepts `text/css`. Version 0.1.14 also accepts `text/plain` for direct `.css` URLs, including raw repository files. Use a direct file link without a query string or fragment. Redirects, cookies, automatic authentication, unsupported import conditions, images, fonts and new sites introduced by downloaded CSS are skipped or rejected. A failed request leaves the editor unchanged. The command-line palette tool stays offline.

**Versions 0.1.8 and later** also handle themes that mix local files and HTTPS imports. For example, a local palette can load first, a linked stylesheet second and the author’s overrides last. Drop the original file or folder and choose **Load linked CSS** before editing the imported sections. Local and linked files share the file and nesting limits. Reopen the original to review unresolved links after restarting or changing the imports.

Each linked block shows its source URL in a comment. Relative CSS paths resolve from that URL. Place imports before the first style rule. The loader allows eight sites, 64 imports and 12 levels. The combined copy must fit the 512 KiB Quick CSS editor. Use **Themes** for stylesheets up to 3 MiB. Repeated imports reuse the downloaded bytes and keep their position in the cascade.

Plugin panels can size and space controls with percentages, viewport units (including `vmin` and `vmax`) and simple `calc()`, `min()`, `max()` and `clamp()` expressions. For example, `width: calc(100% - 2rem)` leaves 2 rem of room in the containing panel. These rules affect plugin elements. They cannot resize Discord’s native sidebar.

Plugin panels accept up to 1,024 selectors and 96 KiB of compiled CSS. Shared root styles have a separate limit of 128 rules and 64 KiB within that budget. Large themes can still style shared controls, menus, sliders and dialogs. For example, `[class^="item_"]:hover` applies to matching menu entries. A more specific selector keeps its original conditions, including any required parent. If those extra rules exceed the limit, standard controls and add-on rules keep their previous fallback priority.

If a large theme exceeds the panel limit, BetterPhoenix keeps the shared styles and tries to fit your supported Quick CSS alongside the theme’s add-on rules. If only one group fits, your personal rules get priority. If those are too large, the editor tries just the add-on rules with the shared styles. It warns when rules have been left out. Check the preview before saving. The original file stays intact.

### Outline the current page link

In v0.1.8 and later, keep BetterPhoenix open with one native Phoenix window. Open **Quick CSS** and paste this rule.

```css
a[aria-current="page"] {
    outline: 2px solid #28cf86;
}
```

The green outline follows the visible link Phoenix marks as the current page in a navigation list. **Save and apply** keeps the rule for the next manager launch. To remove it, delete the rule and save again. No plugin or renderer connection is required.

The manager supports `[aria-current="page"]` with or without the `a` prefix, a width of 1 to 6 whole pixels, `solid` and an opaque color. You can use `var()` for the color or `outline: none` to reset it. The outline sits inside the link and leaves clicks to Phoenix. If the page exposes no unique visible link, nothing is drawn. This rule does not identify every selected channel, style its text or change its layout.

#### Style one edge

In v0.1.40 or later, replace the outline rule with the following example to put a narrow pink stripe on the left and a blue stripe on the right.

```css
:root { --stripe: #f777a0; }
a[aria-current="page"] {
    border-left: 3px solid var(--stripe);
    border-right: 2px solid #5380f5;
}
```

Use `border` to set all four edges, or choose `border-top`, `border-right`, `border-bottom` or `border-left`. Each uses the same width, style and color options as the outline above. Set one side to `none` to clear just that edge. The decoration fits inside the existing link. The row size and mouse target stay the same. This works with the current-page selector only.

#### Respond to hover or keyboard focus

Try this with the current page link. Move the pointer over the link or use Tab to reach it. Phoenix must expose keyboard focus on the link for the second rule to match.

```css
a[aria-current="page"]:hover { border-left: 3px solid #f777a0; }
a[aria-current="page"]:focus { outline: 2px solid #5380f5; }
```

Both states can match at once. The outline and borders leave the native click target unchanged. Hover requires a visible, unobstructed current page link directly under the pointer. Keyboard focus requires Phoenix to be in the foreground.

### Style text fields

Open **Quick CSS**. To give text fields a lilac underline that turns blue on focus, paste these rules.

~~~css
[role="textbox"] { border-bottom: 2px solid #cbacff; }
[role="textbox"]:hover { border-bottom: 2px solid #f777a0; }
[role="textbox"]:focus { border-bottom: 3px solid #5380f5; }
~~~

Try it in the Friends search field. Choose **Save and apply** to keep it. Remove the rules and save again to restore the original field. You can combine this with the [current page outline](#outline-the-current-page-link). The same edge widths, solid colors and reset rules apply.

The manager uses the bounds and state that Phoenix exposes to Windows. It does not read typed text to apply a style. Disabled, hidden, clipped and password fields are skipped. This targets up to four eligible Windows edit controls at once. If more are visible, field styling pauses. Rich editors may use another role. Focus requires Phoenix in the foreground. Borders leave input and layout unchanged.

### Give plugin panels a shared palette

Try this in **Quick CSS** in v0.1.21. Open a player while music is playing. The original component decides which colors to use. This example gives the player a dark background, lavender text and purple controls.

~~~css
:root {
    --background-secondary-alt: #100e17;
    --border-subtle: #392e51;
    --text-strong: #d4c0ff;
    --text-default: #c2a6ff;
    --interactive-icon-default: #ae8bff;
    --interactive-icon-active: #876cff;
}
~~~

| Default colors | With this palette |
| --- | --- |
| ![Original player with default colors](images/player-default.png) | ![Original player with a lavender palette](images/player-palette.png) |

Both images show the same unmodified SpotifyControls import with a paused local test track. The orange square is the test track's cover. The example can also affect other panels that use these variables. To undo it, remove the block and select **Save and apply**.

### Original themes on a plugin

These captures use the same SpotifyControls import and a silent local track paused at 1:30. Each theme was loaded from its original entry file and linked sheets. The player and theme files stayed unchanged. The orange square is the fixture's album art.

| Theme | Native player with the pointer over the timeline |
| --- | --- |
| ClearVision | ![ClearVision with a dark card and a green progress bar](images/player-clearvision.png) |
| Frosted Glass | ![Frosted Glass with a blue to violet progress bar](images/player-frosted.png) |
| midnight | ![midnight with a teal progress bar and muted blue controls](images/player-midnight.png) |

[Repeat the comparison](IMPLEMENTATION_STATUS.md#original-player-and-theme-check). These are isolated Windows captures. The rest of Discord, real Spotify playback and voice-panel placement are outside this test.

### Change plugin fonts

In **Quick CSS**, try this with an open plugin panel. Choose **Save and apply**. Open a plugin setting with an empty text box to see the hint change. The text you type keeps the field's own style.

~~~css
:root {
  --font-primary: "Trebuchet MS", Arial, sans-serif;
  --font-code: Consolas, monospace;
}

input::placeholder, textarea::placeholder {
  color: #b7c9e8;
  font-style: italic;
}
~~~

BetterPhoenix uses the first available local font in the list. Put family names with spaces in quotes. Keep a generic family at the end for people who have different fonts installed. A plugin's explicit font can override the inherited choice. The rules apply to plugin panels and dialogs. They leave Discord's own message font alone.

Try a little more space between button letters and draw a focus ring without moving any controls. Save the rule in **Quick CSS**, open a plugin dialog, then press Tab. Remove the rule and apply again to restore the original appearance.

~~~css
button {
  letter-spacing: 0.04em;
}

button:focus {
  outline: 2px solid #73daca;
  outline-offset: -2px;
}
~~~

Use `letter-spacing: normal` to reset inherited spacing. If a narrow label should stop at the edge, set `text-overflow: clip`. Choose `ellipsis` for an end marker. These styles apply to plugin controls. [Outlining the selected page in Discord](#outline-the-current-page-link) has a separate, narrower set of options.

### Keep an action at the end of a row

In a horizontal flex row, use `margin-inline-start: auto` on the last button. It stays at the end when the panel direction changes. Replace `.actions` with a class from [the selector list](#check-plugin-selectors).

~~~css
.actions {
  display: flex;
  padding-inline: 12px;
  gap: 8px;
}
.actions button:last-child {
  margin-inline-start: auto;
  border-inline-start: 2px solid currentColor;
}
~~~

Use `inset: 4px 8px` to set all four edges of an absolutely positioned panel element. Use `inset-inline-start` for the edge that follows the text direction. The same rules apply to generated boxes on plugin elements.

To undo the change, remove the rules and apply again. Theme font URLs and `@font-face` downloads stay off.

### Style plugin icons

Open a plugin's settings and apply a theme. This capture shows the original SpotifyControls settings component from the Vencord archive, with midnight applied. BetterPhoenix rendered the view in a local Windows test window. The theme supplies the switch colors.

![Original SpotifyControls settings with midnight styling the switches](images/settings-midnight.png)

To try your own color, paste this into **Quick CSS**. It targets the marks inside Vencord switches. Toggle a switch to see the change in both states.

~~~css
.vc-switch-container .vc-switch-slider > svg > path {
    fill: #f08bb4 !important;
  transition: fill 200ms ease;
}
.vc-switch-container.vc-switch-checked .vc-switch-slider > svg > path {
    fill: #73d7a8 !important;
}
~~~

The mark fades between colors over 200 ms. Turning off **Animation effects** in Windows accessibility settings makes the change immediate. Remove the rules to restore the previous colors. Other plugins can use different selectors. See [icon and label support](VENCORD_COMPAT.md#icon-and-label-styles) for the supported properties.

### Add a text shadow

With the original SpotifyControls player visible, paste this into **Quick CSS** and choose **Save and apply**.

```css
#vc-spotify-song-title {
    text-shadow: 0 0 3px #b873ff, 0 1px 5px #894aff;
}
```

Look for a violet glow around the track title. Remove the rule to clear it. Use `text-shadow: none` on a label to turn off its inherited shadow. See [supported shadow effects](VENCORD_COMPAT.md#shadows-and-pressed-controls).

### Style a plugin panel

With [SpotifyControls](LOCAL_PLUGINS.md#install-a-vencord-plugin) running and the player visible, paste this into **Quick CSS**. The player should turn teal, with mint controls and a gold Pause icon.

```css
#vc-spotify-player {
    background-color: #152c32;
    --interactive-icon-default: #81e8cf;
    --text-strong: #ffe3a3;
}
#vc-spotify-player [aria-label="pause"] {
    color: #ffe3a3 !important;
}
```

Pause typing for a quarter of a second to preview a valid edit. **Save and apply** keeps the source across restarts and applies any Phoenix palette changes. **Clear CSS** removes the preview. Save again to keep the defaults. If the editor reports an incomplete rule, finish the rule or undo the edit. The previous valid preview stays active.

Older themes can keep `--interactive-normal`, `--interactive-active` and `--header-primary`. BetterPhoenix applies the [paired names](VENCORD_COMPAT.md#theme-variable-names) to plugin panels. If you already set both names, each keeps its own value.

In v0.1.8 and later, use `#vc-spotify-player :is([aria-label="play"], [aria-label="pause"]):not([disabled])` in place of the Pause selector above to keep the same color when playback changes.

In v0.1.9 and later, try `button:hover { background-color: color-mix(in srgb, #81e8cf 25%, transparent) !important; }` for a translucent tint on hover. This works on buttons inside plugin panels. Native palette slots still need opaque colors.

Rules can target any [supported plugin panel or menu](VENCORD_COMPAT.md#quick-css-on-plugin-panels). Use a plugin-specific class or ID to limit the scope. The editor counts selectors sent to plugins. A selector can match zero elements on the current screen.

Pause over the timeline to preview the time before you seek. Moving the pointer keeps playback where it is. For custom colors, add this to **Quick CSS** and choose **Save and apply**. The rule also styles other formatted slider previews.

~~~css
.bp-tooltipGrey {
  color: #faf7ff;
  background-color: #2b2241;
}
~~~

To reveal the buttons only when the pointer is over the player, go to **Plugins → SpotifyControls → Settings** and enable **Show controls on hover**. This is the plugin’s own setting. To brighten the cover on hover, add these optional rules.

```css
#vc-spotify-album-image { transition: filter 160ms ease-out; }
#vc-spotify-album-image:hover { filter: brightness(135%); }
```

Plugin panels can also draw a single linear gradient as a background. Try replacing the panel background with `background: linear-gradient(115deg, #072a32, #245848 65%, #214238);`. See the [supported gradient syntax](VENCORD_COMPAT.md#panel-gradients).

To round the cover and keep its top edge when cropped, use the following rule. For a square cover in a square box you’ll only see the corners change.

```css
#vc-spotify-album-image {
    border-radius: 50%;
    object-fit: cover;
    object-position: center top;
}
```

### Style plugin artwork

For a softer look, try this in **Quick CSS**. It applies to plugin images, including artwork that plugins load locally. To target one image, replace `img` with a selector from the plugin’s stylesheet. Use [**Quick CSS → Details → Plugin styles**](#check-plugin-selectors) to check matches while the panel is open.

```css
img {
    border-radius: 16px 4px / 12px 4px;
    filter: saturate(75%) contrast(110%) sepia(12%);
}
```

The first pair sets opposite corner widths. The second pair sets their heights. Use `border-radius: 50%` for an oval or a circle. You can also adjust individual corners and use percentages. [Panel effects and limits](VENCORD_COMPAT.md#panel-motion-and-visual-effects) explain which images, filters and transitions work.

### Show a pressed button

To try this with the original [SpotifyControls](LOCAL_PLUGINS.md#choose-a-music-source), pause playback and open **Quick CSS**. This rule adds a mint ring to the Play button. Hold the button to see the amber inset. Move away from it before releasing to cancel.

```css
:root { --ring: 0 0 0 2px #81e8cf, 0 0 12px #81e8cf88; }

button:has([aria-label="play"]) {
    box-shadow: var(--ring) !important;
}
button:has([aria-label="play"]):active {
    box-shadow: inset 0 0 0 2px #ffbd63 !important;
    background-color: #593720 !important;
}
```

| Ready | While held |
| --- | --- |
| ![Mint ring around Play](../assets/screenshots/button-ready.png) | ![Amber Play button while held](../assets/screenshots/button-held.png) |

These captures use the original component with a muted Windows test player. The ring keeps the button’s original click area. Remove these rules to restore the previous style. See [shadow and pointer support](VENCORD_COMPAT.md#shadows-and-pressed-controls) for limits and supported units.

### Responsive plugin styles

Open **Quick CSS**, paste the snippet below and choose **Save and apply**. With the original SpotifyControls player visible, make the Phoenix window narrower than 1,000 pixels. The background should change from blue to teal. Widen the window to switch back. Remove the snippet and save to restore your previous rules.

```css
#vc-spotify-player {
    background-color: #233853;
}
@media (max-width: 1000px) {
    #vc-spotify-player {
        background-color: #154945;
    }
}
```

Use **Details** to check the [matching selectors](#check-plugin-selectors). The width is the Phoenix client area. Each plugin view uses the same viewport. You can also match height, portrait or landscape orientation, the selected color scheme and the Windows reduced-motion preference.

A conditional rule can change the layout of a plugin panel. It cannot resize Discord’s channel list, load a remote file, choose a new wallpaper or replace the global palette as you resize the window. See [responsive panels](VENCORD_COMPAT.md#responsive-panels) for syntax and limits.

### Find your existing add-ons

Open **Discord → User Settings → BetterPhoenix → Discover**. Back up your BetterPhoenix data folder before migrating.

1. Choose **Find on this PC**. This checks the [BetterDiscord](https://github.com/BetterDiscord/BetterDiscord/blob/9f00f99433ec58e0b712e0a285634dd745ace223/src/betterdiscord/stores/config.ts) and [Vencord](https://github.com/Vendicated/Vencord/blob/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/main/utils/constants.ts) folders when you ask. It skips links and online-only files. If you keep files elsewhere, use **Choose files…** or **Choose folder…**.
2. Select a library and choose **Review**. BetterDiscord plugins, themes and plugin settings are separate lists. Vencord themes include plain CSS files. Large libraries appear in groups of up to 128 files. **Scan again** updates the list.
3. Click a row or press **Space** to change your selection. **Import** keeps the original files intact and leaves new items disabled. **Cancel** returns to the list.
4. Review [plugin settings](#import-plugin-settings) separately. Open **Plugins → Details** to check access before enabling a plugin. In **Themes**, enable a theme and choose **Save and apply**.
5. Choose **Custom CSS** for your BetterDiscord channel or **Quick CSS** for Vencord to preview the text in the editor. Save only if you want to keep it.

### Import custom Vencord plugins

In Discord, open **User Settings → BetterPhoenix → Discover**. Use **Choose files…** for one or more `.ts` or `.tsx` plugins. Use **Choose folder…** for your [Vencord userplugins folder](https://docs.vencord.dev/installing/custom-plugins/). You can also drop it on Discover.

1. Review the plugin names. A folder plugin uses its `index.ts`, `index.tsx`, `index.js` or `index.jsx`. Supporting files stay with that entry. For a standalone TypeScript file, only that file is read.
2. Press **Space** to change the selection. Review accepts up to 128 entries and 32 MiB of prepared add-ons. It skips duplicates and shows a reason for each unavailable entry.
3. Choose **Import**, then open **Plugins → Details** to check access. Enable only the plugins you trust. To bring over preferences, [import settings](#import-plugin-settings) while those plugins are still off.

**Needs Vencord files** means the plugin uses shared modules. Choose **Get Vencord files** to download the pinned source from GitHub. BetterPhoenix checks the archive and retries those entries. It remembers your other selections. Check the updated list before you choose **Import**. You can skip the download and install the available items.

**Choose the complete plugin folder** means the plugin imports its own files, such as a stylesheet or another TypeScript module. Drop the folder containing the original index and those files on **Discover**. See [local import limits](LOCAL_PLUGINS.md#install-a-vencord-plugin).

### Restore a Vencord plugin list

In **Discover**, choose **From backup…** under Vencord. Select your Vencord JSON backup or settings.json. You can also select **Vencord · Enabled plugins from GitHub** after **Find on this PC**.

BetterPhoenix reads the enabled plugin names locally. It uses the verified Vencord source archive in its cache or downloads the same pinned archive from GitHub. Your backup and plugin names stay on this PC. The list matches the names declared by the original plugins, including names that differ from the source folders.

- The first selection includes only new plugins that passed the startup test. Startup alone does not verify every feature. Select a row to see known limits.
- **Select all** includes plugins with startup problems. Some have usable settings while off. Already installed or unlisted plugins are skipped.
- Choose **Import** to install your selection. Check each plugin before enabling it. [Import its options](#import-plugin-settings) and [Quick CSS](#import-plugin-settings) separately from the same backup.

### Import plugin settings

In Discord **User Settings → BetterPhoenix**, open **Discover**. Add your plugins first and leave them disabled. Back up the BetterPhoenix `data` folder before moving settings.

1. Select **Import settings…** or drop your JSON files onto Discover. Choose up to 128 files totaling 4 MiB. Only use backups you trust.
2. Review the plugin names and setting counts. Click a row or press **Space** to change the selection. A dimmed row tells you why it was skipped. **Cancel** leaves your saved settings alone.
3. Choose **Import**. The settings are saved immediately. Open **Plugins → Configure** for a plugin you trust to check its editor. Enable it separately when ready.

| Moving from | What to select | What gets copied |
| --- | --- | --- |
| BetterDiscord | A `PluginName.config.json` file from your plugins folder | New data keys for a single-file plugin. The filename can match the declared name or the plugin filename with spaces changed to hyphens. Ambiguous matches are skipped. Existing keys stay intact. |
| Vencord | A JSON backup or `settings.json` | Missing top-level options for matching installed Vencord plugins. Existing values, including whole lists and nested objects, stay intact. |
| Vencord Quick CSS | Open **Quick CSS → Import CSS…** and choose the same backup | Only the `quickCss` text goes to the editor. Review the preview, then choose **Save and apply**. |

For a BetterDiscord library plugin that uses BDFDB, the review can show **Shared** and numbered profiles with the last four digits of each ID. Choose one profile per plugin. Selecting all leaves that choice to you. BetterPhoenix reads the selected sections without changing accounts or combining profiles.

If a destination setting changes after review, the entire import is canceled. Review the backup again to see what is still missing.

The importer leaves your source files alone. It ignores Vencord’s global settings, plugin activation switches and common sensitive field names. A plugin may store private information under other names. No plugin runs during review or import. Some plugins use a separate database, library-specific storage or a different name for their data. Those settings may still need to be entered in the original editor.

Quick CSS accepts up to 512 KiB. A backup does not include neighboring stylesheets or images. For a multi-file theme, [add its folder](#install-and-manage-themes) separately. A linked stylesheet needs [your approval](#load-linked-css).

### Browse add-ons

You can [find your existing add-ons](#find-your-existing-add-ons) or open **Discover → Choose files…** for individual plugins, themes or a ZIP. Use **Choose folder…** for a directory. Review the list before importing. The original files stay in place.

1. Open **Discover**. Choose **Browse BetterDiscord** to search plugins and themes, or **Browse Vencord** to [filter plugins by startup result](LOCAL_PLUGINS.md#browse-vencord).
2. In BetterDiscord, type a name, author or description. Select **Plugins** or **Themes** to narrow the list. Choose **Settings controls** to find plugins that showed controls while disabled in an isolated test. Choose **Switch saved (off)** or **Switch saved (on)** to find plugins where one tested switch survived a restart. **Switch problems** shows failed or inconclusive trials. Some editors appear only after the plugin starts. A switch saved while on does not guarantee the same setting works while off. Check the filename, GitHub project and revision below the list.
3. Choose **Download for review**. Check the author and name read from the file. Choose **Cancel** to return to the list or **Import 1** to keep your selection. New items start disabled.
4. For a plugin, open **Plugins → Details** and review its access. Choose **Configure** to open [settings while disabled](LOCAL_PLUGINS.md#configure-a-disabled-plugin) for a script you trust. For a theme, choose **Enable** in **Themes**, then **Save and apply**. A theme with imports may also need [linked styles](#install-and-manage-themes).

To see how long you’ve been in a call, [install a call timer](LOCAL_PLUGINS.md#show-call-duration). You can use either plugin format.

Opening Discover alone makes no catalog request. The BetterDiscord browser asks `api.betterdiscord.app` for the list. Download for review asks `raw.githubusercontent.com` for one file at the listed revision. Linked styles and wallpaper images require separate actions. A listing says what is available upstream. See [compatibility](COMPATIBILITY.md) before relying on an add-on.

![BetterDiscord search and source review on the native Discover page](../assets/screenshots/betterdiscord.png)

Use Ctrl+F to search. Press Down to focus the results and Enter in the list to review an item. Escape cancels an active request, clears a search or goes back. Use **Refresh** to update the list. To skip downloads, [import local files](#move-plugins-and-themes-from-betterdiscord).

### Move plugins and themes from BetterDiscord

Open **Plugins → Import folder** and choose your BetterDiscord folder. Alternatively, drop multiple `.plugin.js`, `.theme.css` or `.css` files onto the app. Review the check marks and choose **Import**. Existing files stay intact. New scripts and themes start disabled.

Enable a plugin from **Plugins**. For themes, open **Themes**, choose which ones to enable, then select **Save and apply**. BetterPhoenix keeps the originals separate from Quick CSS. See [folder selection and limits](LOCAL_PLUGINS.md#bring-your-betterdiscord-folder).

### Start a plugin

1. Open **betterphoenix.exe**, then open **User Settings → BetterPhoenix** in Discord.
2. Open **Plugins**. When you see **Plugins ready** or an existing panel status, [browse Vencord](LOCAL_PLUGINS.md#browse-vencord) or [import your own files](LOCAL_PLUGINS.md#bring-your-betterdiscord-folder). Plugins work without **Connect Phoenix**. For smoother movement, [connect the native renderer](#2-connect).
3. Select a plugin you trust, review its permissions and choose **Enable**. Use **Settings** if available. Close User Settings when you’re done. The tray icon stays visible while plugins run.

For a quick visual check, enable the bundled Oneko and move the pointer inside Phoenix. The cat should follow without blocking clicks.

**Try a message plugin**

Choose **Browse Vencord → Local drafts**, install **SendTimestamps**, then choose **Enable → Open draft**. Type a line, select the words you want to replace and press Tab. Choose **Insert Timestamp**, set the date and choose **Insert**. Use **Copy draft** if you want to paste the result into Discord. See [local drafts](LOCAL_PLUGINS.md#use-a-local-draft) for text replacement, character counts and optional URL rules.

For an existing mention or link, choose a plugin under **Discover → Browse Vencord → Local drafts** or **Browse BetterDiscord → Local draft**. Enable it, choose **Open draft** and paste the reference. Press Tab to reveal actions or select text and press Shift+F10. [Try a local edit, alias, note or data preview](LOCAL_PLUGINS.md#actions-on-a-selection). The draft reads only what you give it. **Menu registered** entries had no demonstrated action in the sample draft.

**Try a command**

In **Browse Vencord**, filter by **Commands found**. Install and enable **CustomCommands**, select **Commands**, then choose **/tags create → Run locally**. See the [first-command walkthrough](LOCAL_PLUGINS.md#run-a-plugin-command-locally). Results stay in BetterPhoenix until you copy them. There is no connection to Discord’s message composer.

**Edit a plugin while it is off**

In v0.1.20 or later, choose **Plugins → Browse Vencord → Edit while off**. Try **TextReplace**. Choose **Install plugin**, select it in your library and click **Configure**. Review the filename. Choosing **Yes** runs the plugin’s code in a temporary process, so open only files you trust. **No** leaves it closed.

The original settings open over BetterPhoenix. Expand an empty rule, type a shortcut and its replacement and check the preview. Close with **Esc** and choose **Configure** again to see your saved change. Phoenix can stay closed. TextReplace still needs a live composer to change messages in Discord. See [settings and limitations](LOCAL_PLUGINS.md#configure-a-disabled-plugin).

If a Windows file dialog opens, check the plugin name first. **Share paths** sends file locations. **Share contents** sends a copy of the selected files. Choose **Cancel** if you are unsure. See [file prompts and backups](LOCAL_PLUGINS.md#share-files-with-a-plugin).

**Open a Vencord settings panel**

In v0.1.17 or later, open Phoenix and wait for **Plugins ready**. Select an enabled plugin and choose **Settings → Open in Phoenix**. Try **Hover Controls** in SpotifyControls. If you installed an earlier version, you can keep the existing plugin. BetterPhoenix may download the Vencord controls on first use. See [editing controls and offline setup](LOCAL_PLUGINS.md#vencord-settings-in-phoenix).

**Open a BetterDiscord settings panel**

In v0.1.13 and later, drop a trusted `.plugin.js` file on **Plugins** and enable it. Wait for **Plugins ready**, select the plugin and choose **Settings**. If the plugin provides `getSettingsPanel()`, its panel opens over Phoenix. Press **Esc** to cancel a field edit or close the panel. Try the [original BetterDiscord demo](LOCAL_PLUGINS.md#betterdiscord-settings-in-phoenix) for a working example.

**Closing and reopening BetterPhoenix**

Close Settings to leave active plugins running. The BetterPhoenix icon stays in the Windows notification area. Right-click it for **Quit BetterPhoenix** or **Manage installation…**. Each data folder runs one host. Drop files on the appropriate Settings tab to import them. Quit before using a recovery command.

If several clients are open, use **Client → Advanced** to select one. If the same build has two active processes, leave just one visible. **Find again** clears a manual selection. After an update, BetterPhoenix checks for the new installation when it sees the new window. To troubleshoot, restore minimized windows and check the selected version.

Automatic overlays need a complete x64 installation in a recognized Windows Discord channel and a visible native Phoenix window. A file picked outside the inventory cannot receive an automatic overlay. A theme connection in this profile takes precedence. If it conflicts with a manual selection, choose the connected client or **Find again**. To suppress plugin windows for one run, start `betterphoenix.exe --no-plugin-windows`. Enabled scripts still run.

Built-in code is restored from the executable under `data/.local/bundled/`. For [multi-file JavaScript plugins](LOCAL_PLUGINS.md#try-a-folder), drop the folder containing `plugin.json` or `manifest.json` onto BetterPhoenix. To install a trusted `.plugin.js` file, choose **Add plugin...** or drop the file onto the manager. Choose **Enable** when you are ready. Try [WelcomeBack and Local clock](LOCAL_PLUGINS.md). Each enabled JS plugin has its own worker. Workers run under your account. Native DLLs run inside the manager.

**From v0.1.16**, choose **Plugins → Browse Vencord**. Search for **SpotifyControls** and choose **Install plugin**. Review media permissions, choose **Enable** and start playback. If Spotify is unavailable, [choose a Windows player](LOCAL_PLUGINS.md#choose-a-music-source). The [browser](LOCAL_PLUGINS.md#browse-vencord) works offline after the first verified download. Search includes plugins that need features Phoenix cannot supply yet.

For a manual install, [download the tested Vencord ZIP](https://codeload.github.com/Vendicated/Vencord/zip/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2), drop it on BetterPhoenix, search and choose **Add selected**.

In v0.1.12 and later, drop the complete Vencord checkout on **Plugins** to include shared components and sibling plugins. You can also select its root `package.json` with **Add plugin...**. Plugins that use the Git revision still require the original ZIP.

You can also [bring your Vencord userplugins folder](#import-custom-vencord-plugins) or use **Plugins → Add plugin...** to choose a TypeScript plugin or a BetterDiscord `.plugin.js` file. The manager imports locally and leaves the plugin disabled. Read [plugin setup and current limits](LOCAL_PLUGINS.md#install-a-vencord-plugin) before enabling it.

## Use the native Windows renderer

### 1. Find your installed native client

Setup detects complete native Windows x64 builds and ignores Electron, temporary installation folders and damaged packages. It prefers a running client. When no client is open, it offers Stable first. After installation, BetterPhoenix follows the selected channel and chooses its running build or the newest available version. **Manage installation… → Change** selects a different channel.

If Setup shows **Phoenix not found**, check Discord on Windows for a Phoenix option in User Settings. If available, switch to Phoenix, let it restart, and choose **Find again**. Switching on a phone only changes the mobile app.

If you have an installation outside the detected folders, close Setup and use `betterphoenix.exe --page client`. Use **Browse** to select the native executable for manual connection. Automatic attachment still requires a recognized installation.

If Discord doesn't offer the switch on this desktop, check [Discord's Phoenix access guide](https://support.discord.com/hc/en-us/articles/45653406599575-How-to-Try-Discord-Phoenix-with-Nitro-Early-Access). You can still edit and export themes with `betterphoenix.exe --page appearance`. BetterPhoenix cannot grant early access or install Phoenix for you.

### 2. Connect

Use the action shown under **Client** in the copy of BetterPhoenix that runs your plugins.

| Discord status | What to do |
| --- | --- |
| Closed | Run the installed **betterphoenix.exe**. In the recovery editor, choose **Connect Phoenix**. |
| Open and visible | Choose **Connect after quit**. Right-click Discord in the system tray and choose **Quit Discord**. |
| Already connected, including after an update | Choose **Reconnect on quit**, then quit Discord from the tray. |
| Minimized or hidden | Restore the Discord window first so BetterPhoenix can identify it. |

Keep the **Client** page open until Discord quits. BetterPhoenix waits up to two minutes, saves your current theme and opens Phoenix once. Choose **Cancel**, switch pages or close BetterPhoenix to stop waiting. If the installation changed, choose **Find again**. **Advanced → Check files** validates the selected files without launching Discord.

After updating, reconnect once from the updated folder and leave BetterPhoenix running. The connected renderer moves supported panels, sprites, notifications, dialogs, field borders, current page outlines and in-bounds menus and tooltips with Phoenix. A menu or label that crosses the edge opens in a separate window so the whole item stays visible.

While **Plugins** is open, the top right shows how visible plugin panels, sprites, dialogs and toast stacks are drawn. The indicator updates on the usual status check. Tooltips, popups, field borders and the current page outline do not change this indicator.

**If plugins trail while you drag Discord**, open **Plugins** while a panel is visible. If the status says **Separate windows** or **Some windows separate**, choose **Sync panels…**. This opens **Client** and focuses its connection button. Choose **Connect after quit** or **Reconnect on quit**. When you're ready, right-click Discord in the system tray and choose **Quit Discord**. After Phoenix reopens, check **Plugins** again for **Attached to Phoenix**. Your installed plugins and settings stay in place.

To use Discord without a theme, quit Discord from the system tray and choose **Open Discord normally**. Enabled plugins can still appear while the manager is open. This starts the selected installed Phoenix client directly and leaves saved settings alone. For a custom location outside the detected installations, use your Discord shortcut.

The normal Discord shortcut stays unchanged. The renderer can keep watching saved appearance files after the manager closes. Plugins require the manager.

### 3. Understand native feedback

| State | Meaning |
| --- | --- |
| Plugins ready | Phoenix is available. A plugin may need a track, an open page or another condition before it shows anything. |
| Attached to Phoenix | The connected renderer has acknowledged the visible plugin surfaces. They move with Phoenix. |
| Waiting for quit | Quit Discord from its tray icon to finish connecting, or choose **Cancel**. |
| Separate windows | Choose **Sync panels…** to [reconnect from this folder](#2-connect) so the panels move with Phoenix. |
| Some windows separate | Some panels are still separate. Close the plugin dialog and choose **Sync panels…** if the status persists. |
| Waiting for Phoenix | Restore the selected native client or check the version under Client. |
| Choose a client | Several clients are open. Select one under Client → Advanced. |
| Theme off or Native theme off | No theme renderer is reporting in this profile. Plugins can still run. |
| Overlays off | Plugin windows are disabled for this run. |
| Connected | Phoenix is reporting status. Check the footer after saving. |
| Theme loaded | The renderer read the saved revision. Check the visible result in Discord. |
| Theme unavailable | The renderer rejected the change. The footer gives more details. |

A connection expires after five seconds without a valid heartbeat. Phoenix 2.0.101321 can keep the previous colors on screen even after loading new ones. On that build, **Save and apply** briefly changes the width of an eligible window by two pixels and restores it. If the colors stay unchanged, restore the window from maximized or snapped mode and resize it once. If the picture is hidden behind chat, lower panel opacity. See [test results and limits](IMPLEMENTATION_STATUS.md).

To return to ordinary Discord, quit the themed instance and choose **Open Discord normally** on the Client page.

## Start with plugins paused

If the manager closes as it opens, hold **Shift** while launching **betterphoenix.exe**. Keep holding it until you see **Plugins paused**. If BetterPhoenix is already in the tray, right-click its icon and choose **Quit BetterPhoenix** first.

1. On **Plugins**, select the plugin you installed or changed most recently.
2. Choose **Disable**. Other plugins marked **Paused** keep their saved switches.
3. Choose **Resume plugins**. Only the remaining enabled plugins start. You can resume without disabling anything if you opened safe mode by mistake.

![Plugins paused in safe mode with Disable and Resume plugins available](../assets/screenshots/safe-mode.png)

A second interrupted startup also triggers recovery on the next launch. Your theme, background, Quick CSS and plugin settings stay in place. See [startup troubleshooting](TROUBLESHOOTING.md#betterphoenix-closes-during-plugin-startup) for the command-line option and data-folder errors.

## Updates and your data

On v0.1.6 and newer, the **Updates** page checks official releases automatically and stages newer stable versions after hash verification. **Check now** runs a manual check. Save edits, then choose **Restart to update** when offered. [Check your installed version](UPDATES.md#check-your-installed-version) in the app. See [Updates](UPDATES.md) for file-lock recovery.

Portable releases use the adjacent data directory as their workspace. Source launches through npm use the checkout as their workspace. Paths below are relative to that workspace:

| Location | Contents |
| --- | --- |
| .local/theme.json | Saved appearance document |
| .local/assets/ | Normalized backgrounds and source-name/dimension metadata |
| .local/native/ | Renderer settings, generated palette, live status and diagnostics |
| .local/quick.css | Quick CSS rules |
| .local/themes.json | Theme order, enable state, original entries and offline stylesheets |
| .local/plugins.sqlite3 | Plugin settings and activation state |
| plugins/ | User-installed scripts and packages |
| .local/updates/ | Update preferences, verified staging and update receipts |
| exports/ | Exported native theme directory |

Updates replace the fixed program files and preserve the workspace. Before updating manually, quit both apps from the notification area and [back up the whole portable folder](UPDATES.md#back-up-or-roll-back-a-portable-install). Keep an exported bundle's directory structure together; theme JSON alone does not contain image bytes. A portable uninstall consists of quitting BetterPhoenix and its themed Discord instance, then removing the extracted folder; copy data elsewhere first if you want to retain settings and photos.

Advanced users can select an existing workspace on the same physical volume explicitly:

```powershell
.\betterphoenix.exe --workspace "D:\MyWorkspace"
```

## Build from source

Install [Node.js 22+](https://nodejs.org/en/download), [Git](https://git-scm.com/downloads) and [Visual Studio / Build Tools](https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio) with **Desktop development with C++**, x64 MSVC tools and a Windows SDK with C++/WinRT headers. The desktop build also needs LLVM with `clang-cl.exe` in `C:\Program Files\LLVM\bin` for QuickJS-NG.

The builder uses installed tools and downloads nothing. Allow at least **512 MiB free on the physical project drive** for compilation; Visual Studio installation requires additional space. No npm dependency-install step is needed.

```sh
git clone https://github.com/Ludoonus/BetterPhoenix.git
cd BetterPhoenix
npm run build:desktop
npm start
```

The build checks the native manager, image/model layer, updater/rollback, actual manager window, renderer contracts and launcher guards. Files and notices are in build/desktop/dist; receipts and logs are in build/desktop. npm start supplies the checkout workspace explicitly, preserving existing source-workspace settings.

Create a portable ZIP and checksums:

```sh
npm run package:desktop
npm run package:check
```

With exactly one visible native Phoenix window, run `npm run package:check -- --live-plugins` to [check the packaged Oneko overlay](LOCAL_PLUGINS.md#verify-changes) in a disposable profile. This optional test briefly displays the cat.

For a release build, also run the [upgrade rehearsal](UPDATES.md#rehearse-an-upgrade-before-release) against the published Windows app.

The package is build/desktop/releases/BetterPhoenix-windows-x64.zip. It includes portable.flag, which makes the manager use adjacent data even if extracted beneath a checkout.

If an app or client holds an output executable/DLL open, close the relevant instance or validate a separate project-local output:

```sh
node scripts/build-native.mjs --desktop --test --out-dir build/desktop/validation
```

Launch the executable from that alternate output explicitly. npm start uses build/desktop/dist. The renderer-only CLI remains available through npm run build:native, npm run inspect and npm run launch.

## Optional development studio

```sh
npm run studio
```

Open its printed loopback URL (default http://127.0.0.1:4317), and stop the foreground process with Ctrl+C. This browser prototype is development tooling. Its legacy upload endpoint lacks the native desktop decoder's full checks, and its sample conversation does not establish native-client behavior.

For problems use [Troubleshooting](TROUBLESHOOTING.md). For the plugin platform see [the SDK design](PLUGIN_PLATFORM.md).
