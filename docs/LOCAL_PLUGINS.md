# Install or write a local plugin

Use [BetterPhoenix v0.1.6 or newer for Windows](GETTING_STARTED.md) for these steps. Install only plugins you trust. In v0.1.12 and later, closing the editor keeps plugins running in the [notification area](GETTING_STARTED.md#start-a-plugin). Right-click its icon and choose **Quit BetterPhoenix** to stop them. On earlier releases, minimize the editor instead.

Windows plugin panels follow the [open Phoenix window](GETTING_STARTED.md#start-a-plugin). You can start an addon before Discord. If you minimize or close the client, its overlays hide until a matching visible window returns.

![Discover offers BetterDiscord and Vencord and accepts local add-ons](../assets/screenshots/discover.png)

## Check a plugin’s status

Select a plugin in **Plugins** and choose **Details**. **Waiting for components** means the plugin started and still has an open request for a component or menu. The details show how many requests are pending. Other parts of the plugin can work while it waits.

When a menu first opens, a component loads, or the plugin cancels its requests, the list returns to **Running** automatically. Some components only exist in the web client. A restart won’t add them. **Running** only confirms startup, so try the feature itself before relying on it.

## Browse BetterDiscord

Open **Discover → Browse BetterDiscord** to [find and review an add-on](GETTING_STARTED.md#browse-add-ons). The catalog lists community submissions. It does not certify native compatibility. The manager checks the listed GitHub revision and source filename, reads metadata and checks for duplicates before offering the import. It keeps the original source. Existing files are never replaced by a store download.

A script that needs other files or a theme that imports a local stylesheet may require the [complete folder](#bring-your-betterdiscord-folder). Review the author's code and access needs before opening settings or enabling a plugin.

## Browse Vencord

Available in v0.1.16 and later. On earlier versions, use [Install from a ZIP](#install-from-a-zip).

1. Choose **Plugins → Browse Vencord**. The first visit downloads about 1.3 MB from GitHub. BetterPhoenix verifies the [tested source archive](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2) and reads its plugin names and descriptions. It runs no plugin code while browsing.
2. Search for a name or a phrase, such as **Spotify Controls**. Name matches come first. Select a row to read its full description. Filters beginning with **Needs** identify missing layout, menu, account, message, server list, dependency or network support. Descriptions come from Vencord and may mention features that are unavailable in Phoenix.
3. Choose **Install plugin** to import just that entry and its dependencies. The original plugin stays disabled until you review it and choose **Enable**. For the player, start playback and [choose a music source](#choose-a-music-source). For Oneko, disable any other copy first.
4. **Back** returns to your library. **Ctrl+F** focuses search. **Enter** or **↓** moves to a list of matches. **Enter** on a selected row or a unique search installs it. **Esc** clears the search, then goes back.

Use the list beside search to narrow the results. **Startup passed** shows plugins that started and stopped in isolation. **Local drafts** shows entries that work in a separate [draft window](#use-a-local-draft). **Key listeners** lists plugins that registered and removed a keyboard handler. [Check which actions work](#vencord-keyboard-listeners). **Voice panel** lists plugins that need a [visible voice connection](#show-call-duration). **Title bar** lists plugins that need a [free spot beside Inbox](#use-vencord-toolbox). **Active settings** includes entries from all five groups when they offer a settings panel. **Commands found** lists plugins with registered local commands. **Startup blocked** shows entries that failed to load, start or stop. Select one for the first known reason.

These results come from the [tested Vencord ZIP](research/VENCORD_RUNTIME.tsv). No plugin runs when you filter or search. An offline test has no live Discord events or media session, so a pass cannot promise in-client behavior and a failure may depend on the available providers. You can still install any entry. Separately imported files do not inherit a result from a matching name.

![BetterPhoenix showing five Spotify search results with startup and settings status](../assets/screenshots/plugin-browser.png)

The catalog uses a fixed release snapshot. Reopening it checks the saved archive in `data/.local/vencord-source.zip` and works offline when that copy is intact. If it cannot be verified, the next visit tries a fresh copy. If GitHub is unavailable, you can [open a local ZIP](#install-from-a-zip). The catalog does not check for newer code on startup or replace previously installed plugins.

The [compatibility report](IMPLEMENTATION_STATUS.md) distinguishes compilation, activation and live behavior. An entry in search means the original source is available. Review the permission list and enable only code you trust.

## Use Vencord Toolbox

[VencordToolbox](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/vencordToolbox) adds a menu beside **Inbox**. Keep BetterPhoenix running in the tray.

1. Open **Plugins → Browse Vencord**. Choose **Title bar** in the filter or search for **VencordToolbox**.
2. Choose **Install plugin**, review the entry, then choose **Enable**. Keep a single Phoenix window visible.
3. In Phoenix, click the toolbox button just left of **Inbox**. Open **Themes** to switch installed themes, turn Quick CSS on or off, or open the editor. **Manage Themes** opens your library in BetterPhoenix.
4. Choose **Plugins**, type part of an enabled plugin’s name and follow its arrow. Click a switch, select a choice or drag a slider. **Open Settings** opens that plugin’s editor in BetterPhoenix.

![The original Toolbox Plugins menu filtered to SpotifyControls, with Hover Controls selected](../assets/screenshots/toolbox-controls.png)

In this example, **Hover Controls** is on. The original menu and the player run in separate workers. The player saves the new value in its own profile.

| To do this | Use |
| --- | --- |
| Move through a list | Up or Down |
| Open a submenu or return | Right or Left |
| Jump through a long list | Page Up, Page Down, Home or End |
| Select a command | Enter |
| Change a slider | Drag and release, or use Left and Right |
| Leave the menu | Esc |

**If the button is missing**, make the Phoenix window wider. The current reader needs the English **Inbox**, **Help** and **Minimize** controls and one empty position beside them. It leaves the title bar alone if it cannot verify that space. The **Themes**, **Quick CSS** and **Plugins** pages still work in BetterPhoenix.

**If a setting is missing**, check that the other Vencord plugin is enabled and offers standard options. Private fields, free text and custom components stay in the original editor. Reopen the menu after restarting an add-on. **Open Notification Log** shows the current worker’s in-app history. The Windows notification center and other workers’ histories are separate.

Toolbox saves a theme switch immediately when the manager has no unsaved edits. If you already have a draft, review it in BetterPhoenix and choose **Save and apply** to keep the combined changes.

## Draw local images

Plugins can use `canvas.getContext("2d")`, `ImageData`, `OffscreenCanvas` and `createImageBitmap` for local artwork. Supported operations include rectangle drawing, image cropping and scaling, RGBA pixel access, transforms, alpha, text measurement, filled or outlined text, and PNG export. Canvas elements can repaint inside plugin-owned React components.

Each surface allows up to 4,194,304 pixels and 4,096 pixels on either side. The worker loads the drawing API on first use. Text uses installed Windows fonts, with fallback for missing families. Drawing, measurement and font metrics can differ from Chromium. WebGL, path drawing, filters and downloaded fonts remain unsupported on this canvas. A local image test does not confer permission to fetch external artwork.

## Play local sounds

Enabled plugins can play short PCM WAV and MP3 clips through Windows. If a plugin asks for a sound, use a local file when its settings offer a picker. Browser-style `Audio` elements accept a plugin’s own Blob URLs and base64 data URLs up to 4 MiB decoded. They do not fetch remote sounds or read file paths. Disabling the plugin stops its players.

The [Reminder](research/BETTERDISCORD_SETTINGS.tsv) editor saved a switch with the plugin off. Extended Typing Sounds started and stopped in an offline test, but its default remote Ogg sound did not play. Neither result verifies the plugin’s end-to-end behavior.

## Configure a disabled plugin

Open **User Settings → BetterPhoenix → Plugins** and select an installed, disabled JavaScript plugin. **Configure** works with imported BetterDiscord scripts and Vencord source packages. Some plugins only provide settings after startup or require Discord data.

For BetterDiscord, choose **Discover → Browse BetterDiscord → Settings controls**. After reviewing and importing a trusted file, select it under **Plugins** and click **Configure**. The filter checks for a control beyond the window’s own Close button. Each listed revision opened and closed its settings in an isolated test. Use **Switch saved (off)** or **Switch saved (on)** for [a separate restart check](research/COMMUNITY_COVERAGE.md#test-a-setting). Some plugins read their saved values only at startup. If a change resets, check the plugin’s status before relying on it.

The shared settings renderer supports BetterDiscord table inputs, keyboard shortcuts and modal components. Plugins can use typed choices, text, switches and lists in a table. Enter commits a new list item. When rows move, the focused input stays in view. Discord forms can also use searchable and multiple selections. A plugin can still depend on missing account data or another library.

In builds from main after v0.1.56, **Server choices are unavailable in this panel** means the worker has no server list. You can still change local options. Leave server and emoji selections alone until the panel has data. Opening an editor never starts a disabled plugin. See the [tested panels and limitations](IMPLEMENTATION_STATUS.md#server-choices-in-plugin-settings).

Plugins that build their own forms can use HTML templates, fieldsets, radio groups, single or multiple selections, text areas, date and time inputs. Press **Tab** to reach the selected radio option. The arrow keys change the choice and skip disabled options. **Tab** then moves to the next control. Open a list and choose an enabled item with the mouse or arrow keys and Enter. Press Esc to cancel. A multiple selection toggles one item per visit. The native picker sends input and change events to the plugin. In an isolated test the original LastFMRichPresence editor opened both before and after startup. No account was connected.

BetterPhoenix supplies a local subset of the BDFDB settings, editor and menu APIs. It handles grouped options, shortcuts, dates and list choices without installing a separate library. Plugins can register local field changes, message previews and menu actions. Some still require Discord services. [Check the available actions](#actions-on-a-selection).

For Vencord, try a local text replacement rule.

1. Choose **Plugins → Browse Vencord**. Use **Edit while off** to see the entries with verified editor controls. **Partial editors** lists entries where a component failed but another control was available. The startup filters answer a separate question.
2. Select **TextReplace** and choose **Install plugin**. Select the installed copy and click **Configure**. Check the filename and approve only code you trust. This evaluates the module and runs its settings code, including any initialization at the top of the file. The initial choice is **No**.
3. Open a rule, enter a shortcut and a replacement, then check the local preview. To reorder rules, drag a rule by its header. **Esc** cancels a drag. Close the editor to end the temporary worker. Reopen it to verify the saved order.

![Original TextReplace rules during a drag in BetterPhoenix](../assets/screenshots/rule-dragging.png)

A disabled plugin stays off. BetterPhoenix skips its startup and shutdown callbacks. It does not connect media controls, publish commands or bind shortcuts from the editor. The saved settings share the installed plugin’s profile. A change may only take effect after the plugin can start. TextReplace still cannot intercept live messages.

For older imports you may see **Open editor**. That action can load the matching shared Vencord controls from the verified cache or GitHub. If only some fields render, keep the working ones and check the [compatibility report](research/VENCORD_RUNTIME.tsv). A plugin without a settings provider cannot be configured this way.

### Try the original color and voice editors

In v0.1.21 or later, use **Plugins → Browse Vencord → Edit while off** to install an entry. Choose **Configure** and review the file before allowing its code to run.

- In **ClientTheme**, open the swatch next to **Theme Color**. Choose a suggested color, type a hex value or adjust red, green and blue. **Cancel** discards the draft. **Save color** sends the numeric color to the original plugin. Reopen the editor to check its saved value. If you enable the plugin, [supported colors](GETTING_STARTED.md#use-an-original-plugin-to-change-colors) appear in **Appearance**. Settings-only changes stay local until activation.
- In **FakeProfileThemes**, open **Primary** or **Accent**. Select **Save color** for each, then **Copy 3y3** to let the plugin copy the encoded colors. The profile preview needs a Discord component that is unavailable in Phoenix. BetterPhoenix does not edit your bio.
- **CustomRPC** can show local options, including **Enable Presence** and **Select a profile**. The account settings section and live presence updates are unavailable.
- In **VcNarrator**, open **Voice** and choose an installed Windows voice. Type in **Search options** to narrow the list. If the computer has no voices, the original plugin reports an empty list. Opening settings by itself produces no audio. Live narration and its account-dependent samples still need Discord user, guild and voice state.

A plugin you enable can speak through Windows. Only enable code you trust. The local speech adapter processes plain text with installed voices. It does not record audio. Stopping a plugin discards its speech queue and closes its player.

![Native color editor with hex input, RGB sliders and preset swatches](../assets/screenshots/color-picker.png)

### Share files with a plugin

In v0.1.30 or later, a plugin setting can open a Windows file picker. Read the title before you continue. It names the installed plugin and tells you what it will receive.

| Button | What the plugin gets |
| --- | --- |
| **Share paths** | The file paths selected for a BetterDiscord path setting. The chooser does not read their contents. |
| **Share contents** | A copy of the files you choose, including their names and last modified dates. The plugin receives no directory path. Only share files you trust it to read and save. |
| **Cancel** | No new selection. |

To try the original **EditUsers** backup controls, install it from **Plugins → Browse Vencord → Edit while off** and choose **Configure**. **Export Images** asks where to save a JSON backup. **Import Images** accepts an existing backup in that plugin’s format. Keep a copy before importing. Opening these settings does not enable the Discord user menu or change other people’s profiles.

Choose local files totaling up to 4 MiB. The plugin’s saved data has a separate 1 MiB limit, including encoding. Large backups can fit the picker but exceed storage. [Details and test commands](VENCORD_COMPAT.md#local-files-and-code-previews) cover both limits.

![Two original buttons to import and export an EditUsers image backup](../assets/screenshots/image-controls.png)

### Preview highlighted code

Install **ShikiCodeblocks** from the same list and choose **Configure**. The original page includes a TypeScript sample with numbered lines. The offline preview uses local syntax colors. Live message highlighting and downloadable themes remain unavailable. [See the native code preview](../assets/screenshots/code-preview.png).

## Import plugin preferences

To move several original Vencord plugins together, [restore a plugin list](GETTING_STARTED.md#restore-a-vencord-plugin-list) before copying options.

Install the plugin and leave it off. Use [Discover → Import settings…](GETTING_STARTED.md#import-plugin-settings) for selected files. BetterPhoenix accepts [BetterDiscord plugin config files](https://github.com/BetterDiscord/BetterDiscord/blob/main/src/betterdiscord/stores/json.ts), Vencord settings files and [Vencord JSON backups](https://github.com/Vendicated/Vencord/blob/main/src/api/SettingsSync/offline.ts). Plugin switches, shortcut permissions and global client settings stay unchanged.

BetterDiscord values are added as missing top-level `BdApi.Data` keys in the installed plugin’s store. A Vencord plugin’s saved options form one record, so an existing record skips that plugin. If a selected key changes after review, the manager cancels the whole write. Review the files again to see the new matches.

## Bring your BetterDiscord folder

Use **Plugins → Import folder** in v0.1.19 or later. Choose your BetterDiscord folder, its `plugins` folder or its `themes` folder. You can also drag several files onto the app at once. The review shows the names and versions supplied by the files.

1. Check the list. BetterPhoenix looks for `.plugin.js` and `.theme.css` directly in the chosen folder and its `plugins` and `themes` subfolders. To include plain `.css` files, select them directly. Open ZIPs and individual source packages separately.
2. Click a row or press **Space** to change its check mark. **Ctrl+A** selects every available item. Existing plugin IDs, filename conflicts, duplicate files and invalid entries are marked and skipped.
3. Choose **Import** or press **Ctrl+Enter** to copy your selection. **Esc** or **Cancel** leaves the library alone. Original files, plugin preferences and BetterDiscord’s own configuration stay where they are.
4. Open **Plugins** to enable individual scripts you trust. In **Themes**, enable the styles you want, review any linked CSS, then choose **Save and apply** to keep the new themes. Quick CSS is preserved. Undo on the Themes page affects the theme batch only.

![The native BetterPhoenix importer showing four selected add-ons and one duplicate](../assets/screenshots/review-addons.png)

The review accepts up to 128 items and 32 MiB of source at a time. The [theme library limits](GETTING_STARTED.md#install-and-manage-themes) also apply. A plugin may need Discord internals that Phoenix does not provide. Successful import confirms that the files were copied. Test the feature before relying on it.

## Use a local draft

Open Phoenix and wait for **Plugins ready** in BetterPhoenix. You can try a plugin’s own buttons, fields and message rules in a separate draft. Only the selected plugin receives what you type there. Use a plugin you trust. It can run its own code and keep its own data.

1. In Discord, open **User Settings → BetterPhoenix → Discover → Browse Vencord** and choose **Local drafts**.
2. Choose **TextReplace → Install plugin**. With the plugin off, choose **Configure**, add a rule that replaces **hello** with **hi** and close the editor.
3. Choose **Enable → Open draft**. If a plugin has other commands, choose **Commands**, select **Local draft** and choose **Open draft**.
4. Type **hello**, press Tab to finish editing, then choose **Preview changes**. Compare the result with your original. Choose **Copy result** to put the result on the clipboard.
5. Paste it yourself in the field you want. Close the draft with **Esc**. Reopening starts with an empty field.

![TextReplace preserves the original two lines and changes only the first word in the result](../assets/screenshots/local-draft.png)

| Plugin | What to try |
| --- | --- |
| CharacterCounter | Select part of a multiline draft and check the count. |
| CopyEmojiMarkdown | Paste a custom emoji code, choose **Emoji actions**, then **Copy Emoji Markdown**. |
| CopyUserURLs | Paste a user mention or profile link, choose **User actions**, then **Copy User URL**. |
| EditUsers | Paste `[@sample](https://discord.com/users/123456789012345678)`, then choose **User actions → Edit User**. Enter a display name and save. Only the plugin’s local settings change. |
| PreviewMessage | Type two lines, press Tab, then choose the eye button to preview your text. The button appears when the draft has content. |
| ReplaceGoogleSearch | Select text, then [open the search menu](#search-selected-text) with Shift+F10 or right-click. |
| ReviewDB | Open **User actions** on a profile link to see **View Reviews**. Only menu display and dismissal have been tested. Online reviews are unavailable. |
| SendTimestamps | Select text, choose **Insert Timestamp**, set a date and choose **Insert**. The timestamp replaces your selection. |
| SilentMessageToggle | Turn on the silent button, then preview twice to see the one-use prefix reset. |
| TextReplace | Configure a replacement, then compare the original and the preview. |
| Unindent | Paste a fenced code block with indented lines. Try **Preview changes** and **Preview edit**. The plugin removes shared indentation and keeps the relative spacing. |
| ViewRaw | Supply a profile link, server link, channel link or role mention such as `<@&123456789012345678>`. Open the matching actions menu and choose **View Raw** to inspect or copy the fields you supplied. |

### Open a menu for a mention or link

1. Choose the installed plugin and select **Open draft**. For **CopyUserURLs**, try `<@123456789012345678>`. For **CopyEmojiMarkdown**, try `<:wave:123456789012345678>`.
2. If the reference fills the draft, press **Tab** to finish editing. Choose the action button below the field. Inside a longer draft, select just the reference and right-click or press **Shift+F10**.
3. Choose the plugin’s copy command. **Copy draft** copies the entire field. **Esc** dismisses the menu. For the usual Windows editing menu, hold **Ctrl** while right-clicking.

A mention provides an ID. To include a username, use a link such as `[@sample](https://discord.com/users/123456789012345678)`. The draft reads the name from the label and the ID from the link. It never looks up a profile. A selected channel, server, role, emoji or HTTPS image link can also open a plugin’s menu. The menu stays inside the draft.

Previews support text, code and timestamps. Attachments, Discord’s complete message formatting and changes to messages displayed in Discord remain unavailable. This window has no connection to Discord’s message history or live composer. It cannot submit, intercept, edit or delete messages. Each worker runs its own draft. A plugin that requires a real chat connection can still fail to start. The current shared host loads when you start an imported plugin. Reimport older packages if they lack the import metadata needed for a feature.

### Review selected text

Try a sample in the **Friends** search field. Type a short phrase and select all of it with **Ctrl+A**. A plugin sees the text only after you approve the preview.

1. Enable an installed plugin that offers **Open draft**, such as **CharacterCounter** or one of the [search plugins](#search-selected-text).
2. In **Plugins → Details**, choose an unused shortcut under **Phoenix shortcut**. Select **Allow in Phoenix** and confirm the key and file. Close **Details**.
3. Focus Phoenix, select the passage in a text field and press the shortcut. Check the filename and read the preview. **Cancel** is the default. Choose **Open draft** to share the displayed text once.
4. For a menu plugin, choose **Text actions** to use the whole draft. For an edit, change the draft and press **Tab** to commit the field. For plugins with **Preview changes**, preview the result first. For example, try the original **WriteUpperCase** plugin with a lowercase sentence.
5. Select **Review edit**. Check the new text and the filename. Choose **Replace** to change the original field or **Cancel** to leave it alone. Nothing is sent.
6. To revoke the shortcut, return to **Details**, select the key and choose **Remove shortcut**.

**No Review edit button?** You can still work locally. Replacing text requires the entire contents of one writable field, a single line and a changed result. Leave the original selection intact. A partial or multiline selection, a different field, a plugin restart or a delay of three minutes requires a new selection for replacement. If interrupted, check the field before continuing.

Only use trusted plugins. A plugin can keep text it receives. The ordinary **Open draft** action works without a shortcut and stays local.

The shortcut needs a single enabled file with a direct draft action, a visible Phoenix window and a focused, non-password field that reports one selection to Windows. It accepts up to 2,000 UTF-16 units including line breaks. A changed file needs new permission. If the control cannot report a selection, open a draft and enter the text there. No clipboard fallback runs.

### Actions on a selection

Use **Discover** in Discord User Settings. Choose **Browse BetterDiscord → Local draft** or **Browse Vencord → Local drafts**. Install a plugin you trust. In **Plugins**, enable it and choose **Open draft**. If you see **Commands**, choose **Local draft** there. For a longer draft, highlight the exact target and right-click it. Use Ctrl + right-click for the usual Windows editing commands.

| Original plugin | Try this in its draft |
| --- | --- |
| ChatAliases | Select **brb** in the draft, right-click it and choose **Add to ChatAliases**. Enter **back soon** in **With** and choose **Add**. Reopen the draft, type **brb Brb** and choose **Preview changes**. The preview shows **back soon Back soon**. |
| GoogleSearchReplace | Select text and choose a search provider from the plugin’s submenu. |
| UserNotes | Enter a user mention such as `<@123456789012345678>` or a Discord profile link. Choose **User actions**, write a note and save. Reopen the same reference to read it. Save an empty note to remove it. |
| WriteUppercase | Type **hello. next** and press Tab. The field changes to **Hello. Next**. Closing and reopening the draft clears the text. |
| ReverseImageSearch | Paste a single HTTPS image URL such as `https://images.example.org/photo.jpg` and press Tab. Choose **Image actions → Search Image**. Choosing a search provider sends the image URL to that provider. |
| ImageZoom | Use **Image actions** on an image link and change **Square Lens**. The preference persists across restarts. Zoom inside Discord’s own image viewer still requires a display connection. |

**Local draft** means the plugin exposed an action or editor in the sample draft. **Menu registered** means the probe saw a registration without a demonstrated action. Check [the sampled selections and editor tests](research/COMMUNITY_COVERAGE.md#optional-plugin-lifecycle-run) before relying on a plugin.

The local menu uses only the selection or link you supply. It does not fetch the image or read a Discord conversation. Treat notes as local plugin data. They do not sync to your Discord profile. Use public image links when sending a search request and avoid links with private access parameters.

### Search selected text

Open Phoenix and wait for **Plugins ready**. Choose one add-on to try in its own draft.

- **Vencord**. In **Browse Vencord → Local drafts**, install **ReplaceGoogleSearch** from the [tested archive](#browse-vencord). If you imported it with an older version of BetterPhoenix, reimport it so the compiler can record the plugin’s use of text selection.
- **BetterDiscord**. Review [ADifferentSearch 1.2.10](https://github.com/AceLikesGhosts/bd-plugins/blob/73bfba8eb578c8b0ed9fdcd90156f8a555380e63/dist/ADifferentSearch/ADifferentSearch.plugin.js). Download the raw file as `ADifferentSearch.plugin.js` and drop it onto **Plugins**. Open **Configure** to set your search provider. If the plugin rejects the value of a preset, choose **Try full option** to give it the name and URL together. You can also enter both fields manually.

<details>
<summary>See the original BetterDiscord search provider settings</summary>

![ADifferentSearch provider choices in the native Windows dialog](../assets/screenshots/text-search-settings.png)

</details>

Choose **Enable → Open draft**. Enter a few words, press **Tab** and choose **Text actions**. This uses the entire draft, including text you just approved from Phoenix. To act on only part of it, select that part and right-click or press **Shift+F10**. Choose a search provider to open your default browser. **That provider receives the selected text.** Use sample text first. BetterPhoenix opens HTTPS search links only.

Press **Esc** to dismiss the menu and keep your selection. Hold **Ctrl** while right-clicking for the standard Windows editing menu. Each plugin has its own window. This feature cannot read a chat, add actions to Discord’s message menu or send a message.

### Optional rule data

Search **All plugins** for **ClearURLs**. The offline catalog reports a missing resource. When you choose **Enable** on a new installation, the manager can offer to download the [reviewed rules file](https://github.com/ClearURLs/Rules/blob/dd46755c39562a13725c5b226cf41e47720b545b/data.min.json). Choose **No** to leave the plugin off. If you choose **Yes**, wait for the download and choose **Enable** again. Then open a draft. Try a link containing both `keep=ok` and `utm_source=sample` and choose **Preview changes**.

The manager checks the file size and SHA-256 against its [data catalog](../native/plugins/compat/resource_catalog.inc). A verified copy stays under **data/.local/plugin-data** for offline use. Neither the plugin code nor the typed link goes into this download request. The rules are a separate upstream download. If validation fails, leave the plugin off and check for a BetterPhoenix update.

## Run a plugin command locally

Open Phoenix. Once **Plugins ready** appears, enable a plugin that registers commands and choose **Commands**. **Ctrl+F** focuses the search field. Select a command, fill in the arguments, then choose **Run locally** or press **Ctrl+Enter**. **Copy result** puts the text on your clipboard. The command window has no access to the active Discord draft and sends nothing to chat.

To try Vencord’s [original CustomCommands](https://github.com/Vendicated/Vencord/tree/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2/src/plugins/customCommands), install it from **Browse Vencord**. Select **Commands → /tags create** and choose **Run locally**. Its own editor opens over Phoenix. For a first command, enter `welcome` as the name and `Welcome, {{name}}! Good to see you in {{place = the lounge}}.` as the response. Choose **Create**, enter a name in the new command and leave the place empty. The plugin substitutes its default. Use `/tags delete` to remove the command.

The first image is a native test render of the plugin’s editor with a multiline sample. The second shows the result of the welcome example in the extracted app.

![The original Vencord CustomCommands editor detecting two template arguments](../assets/screenshots/custom-commands-editor.png)

![The unmodified CustomCommands plugin returning a local draft with a default value](../assets/screenshots/local-commands.png)

Some commands need a live Discord channel, attachments, autocomplete, an account or a network service. Finding a command in this list only confirms registration. See [the command API coverage](VENCORD_COMPAT.md#local-commands) for details.

## Install from a ZIP

1. Download the [tested Vencord source ZIP](https://codeload.github.com/Vendicated/Vencord/zip/d2ca11f59747f1c4fb7c10a3fee62c2ef40186f2) or use a ZIP containing a trusted BetterDiscord plugin. Keep the ZIP intact.
2. Drop it onto BetterPhoenix or choose **Plugins → Add plugin...**. Search by the plugin folder or script name.
3. Choose **Add selected**. The app imports that entry only and returns to your library. **Cancel** leaves the library unchanged.
4. Review the plugin and its permissions. Choose **Enable** when ready. SpotifyControls looks for Spotify desktop automatically. See [music source availability](#choose-a-music-source) if the panel stays hidden. For Oneko, disable the bundled cat first.

**In v0.1.12 and later**, you can also drop the complete Vencord repository folder on **Plugins** or choose its root `package.json` through **Add plugin...**. Search for a plugin and choose **Add selected**. The picker lists the top-level entries under `src/plugins`. It reads shared modules from the selected tree when you install a plugin. Select the root again to import changed source. Keep the original ZIP for plugins that need a Git revision.

**For the closest match to Vencord, choose the full repository ZIP.** BetterPhoenix follows the selected plugin’s imports into the same archive’s `src/components` folder. For example, SpotifyControls can use Vencord’s own Flex, Icons, Paragraph, Span and Text files and styles. A standalone folder can use its own files, the shared APIs and, in v0.1.12 and later, the declared names of known sibling plugins. Choose the full repository when the plugin uses a sibling’s functions or settings.

**Versions 0.1.11 and later** also follow [imports from other plugins](VENCORD_COMPAT.md#imports-from-other-plugins) inside the selected repository ZIP. Review the whole source you are importing. Referenced modules run inside the selected plugin’s worker when you enable it. Other plugins keep their own switches and saved settings.

Versions 0.1.11 and later also list [themes in mixed ZIPs](GETTING_STARTED.md#open-a-theme-zip). Choosing a theme opens Quick CSS. It never starts a plugin.

The picker lists source files. A listed plugin can still need modules, Discord features or patches that the native runtime lacks. If import fails, the picker stays open so you can choose another plugin. Reopen the ZIP to add more.

The importer recognizes the Vencord repository layout, individual plugin folders with an index file, and standalone BetterDiscord `.plugin.js` files. For a multi-file JavaScript package with a manifest, [install the extracted folder](#try-a-folder). Use ordinary, unencrypted ZIPs up to 32 MiB with at most 16,384 entries and 512 candidates. Vencord source limits are 1 MiB per module and 4 MiB per import. Standalone BetterDiscord scripts can be up to 8 MiB. Keep script filenames to letters, digits, spaces, underscores, periods and hyphens.

## Install a Vencord plugin

For several plugins, [review a userplugins folder in Discord Settings](GETTING_STARTED.md#import-custom-vencord-plugins). Standalone TypeScript and TSX files also work. For local imports such as `./style.css`, select a package with an index file and keep its dependencies together.

The [importer](../native/plugins/compat/source_import.hpp) can resolve Vencord modules such as `@components`, `@utils` and `@api` from the verified **Browse Vencord** cache. It checks the archive before reading modules. Relative imports stay inside the chosen package. A complete Vencord project uses its own source. A missing or damaged cache leaves self-contained files available. Reviewing local files makes no network request. Choose **Get Vencord files** in review to download and verify the shared modules. For direct folder or ZIP installation, open **Browse Vencord** first to prepare that cache. Review compiles the selected sources and preserves the compiled bytes until you import or cancel. A successful import does not guarantee that all required Phoenix features exist.

1. For a folder install, keep the plugin's local imports and stylesheets together. You can also [open a ZIP directly](#install-from-a-zip).
2. Drop the plugin on BetterPhoenix, or choose **Plugins → Add plugin...** and select a standalone TypeScript file or the folder’s **index.ts**, **index.tsx**, **index.js** or **index.jsx**. If a review opens, choose **Import**.
3. Check the plugin name and access label. **Media information** lets the plugin receive Windows playback updates. **Media controls** also lets it send supported playback commands. Choose **Enable** only if you trust the source.
4. **Disable** stops the worker. To install a changed source folder, choose **Remove**, then add the folder again. **Undo remove** restores the archived copy with its switch off.

For a first test, use [Oneko's original wrapper](../tests/fixtures/bd-package/ts-fixture/index.ts). Disable the built-in Oneko first to avoid two cats. The app supplies the pinned script and GIF offline. For the player, drop the [SpotifyControls source folder](../plugins/spotify-controls-js/upstream/) or select its `index.tsx`. The player needs a compatible Windows media session and a visible Phoenix account row. [Current limitations](VENCORD_COMPAT.md#placement-in-phoenix) include English account labels and an overlay that can cover the sidebar. SpotifyCrack cannot run because its Webpack patch target is unavailable.

The importer compiles local static imports once and stores a compiled `vc-<name>.vencord.js` copy under **Open folder**. The source remains untouched. Changes to the source folder require a new import. A missing module, unsupported alias or import outside the chosen folder stops installation. A plugin can also fail when enabled if it needs unsupported runtime APIs. Only a small part of the Vencord API is implemented.

### Choose a music source

1. Start playback in the app you want to use. Keep the Phoenix account row visible.
2. Open **Plugins**, enable the media plugin, and select it in the list.
3. Under **Music source**, leave **Spotify (automatic)** selected for Spotify desktop, or choose the Windows media app you want. Look for **Connected**. The list updates while this page is open.

**Waiting for playback** means the chosen source has no unique Windows session. Start playback or close duplicate sessions for that app. Some players, including some Spotify installations, never publish a Windows media session. BetterPhoenix cannot control those installations through this provider. You can explicitly select a supported browser session for web playback. A browser can change its active tab, so check the track before using the controls.

BetterPhoenix remembers your choice separately for each installed plugin. If playback disappears, it waits for the same app. Select **Spotify (automatic)** to reset. Read-only plugins still cannot control playback. Windows supplies local metadata and supported transport controls. Volume currently needs the automatic Spotify mixer, and sharing needs Spotify identifiers that Windows does not provide.

With the original defaults, **Previous** restarts the current track after three seconds of playback. Press it again near the start to go to the previous track. Turn off the restart option in the plugin’s settings to go back immediately. **Repeat** cycles through the queue, the current track and off. Look for the small **1** inside the repeat icon. See [which controls were checked](IMPLEMENTATION_STATUS.md#playlist-controls) with a local player.

### Check the panel position

Drag the Phoenix window and open the arrow beside the microphone or headphones. The device menu should appear in front of the player. Close the menu and try the artwork. Clicking it expands the cover. Clicking again restores the small view.

**To reach a channel under the player**, scroll over the player without holding a modifier key. It steps aside until the pointer leaves its area. Clicks on the player’s empty padding stay inside the player. Phoenix device menus take priority over it.

BetterPhoenix makes room for its own account panels. In a call the player can still sit above the voice controls. See [placement in Phoenix](VENCORD_COMPAT.md#placement-in-phoenix) and [a shared panel palette](GETTING_STARTED.md#give-plugin-panels-a-shared-palette).

### Show call duration

In v0.1.40, choose one of these original plugins.

- **Vencord**. Open **Plugins → Browse Vencord**, choose **Voice panel** and select **CallTimer → Install plugin**.
- **BetterDiscord**. Save the reviewed [CallTimeCounter 1.0.3 source](https://github.com/KingGamingYT/CallTimeCounter/blob/204b6a3dbec25d227c0f47f13cb85be9c8612ff1/CallTimeCounter.plugin.js) as `CallTimeCounter.plugin.js`. Choose **Plugins → Add plugin…** and select that file.

Open **Plugins**, review the plugin’s access and choose **Enable**. Keep BetterPhoenix running. On a supported layout, the timer appears above the account controls while Phoenix shows a recognized leave button. Leaving hides it. If you turn both plugins on, you’ll see two timers. Disable one to remove its row.

The timer starts when BetterPhoenix detects the call. Enabling a plugin midway through a call won’t recover earlier time. A direct channel switch can keep the same timer if the leave control stays visible. English **Disconnect**, **Leave Call** and **Leave Voice** button labels are recognized in the account group. A different language, missing button or hidden group can prevent detection.

![Original SpotifyControls, CallTimeCounter and CallTimer running together in a Windows test window](../assets/screenshots/voice-stack.png)

This [Windows test](IMPLEMENTATION_STATUS.md#voice-panel-checks) used a silent local player and simulated connection changes. A live Phoenix call still needs verification. The timers and player reserve space for each other above Phoenix’s existing controls. The channel list can extend behind them.

To change the color of a timer that uses the connected voice color, open **Quick CSS**, add the following rule and save. Remove it to restore your previous color.

```css
.bp-voiceStatus {
  --text-voice-connected: #7bdca2;
}
```

### Change plugin settings

Go to **Plugins**, select an enabled plugin and choose **Settings**. For Vencord, the plugin declares its choices with `definePluginSettings`. Click **On** or **Off** to change a switch. For text, numbers and menus, change one field and choose **Apply**. If the plugin requests a restart, choose **Back to plugins → Reload**.

For example, enable **Hover Controls** in SpotifyControls to collapse the playback buttons until the pointer enters the player. Turn off **Previous Button Restarts Track** to let the plugin request the previous track even after three seconds. Whether the player accepts the request depends on the active media session.

The portable profile stores changes by plugin ID. Current source imports use the host that ships with BetterPhoenix, so an app update can improve compatibility without replacing the original files.

### Vencord settings in Phoenix

1. Open the native Phoenix client. In **Plugins**, enable a trusted Vencord plugin and wait for **Plugins ready**.
2. Select the enabled plugin. Choose **Settings → Open in Phoenix**. The plugin supplies its own option definitions, layout components, validation and change callbacks.
3. Click a field to edit it. Use **Tab** to apply and move forward. **Enter** applies a single line. In a multiline field, **Enter** adds a line and **Ctrl+Enter** applies the edit. **Esc** cancels the current edit or closes the panel.
4. Reopen **Settings** to check a saved choice. If the plugin asks for a restart, choose **Back to plugins → Reload**.

![Original SpotifyControls switches in the native settings test](../assets/screenshots/vencord-settings.png)

**Already have a plugin installed?** Try its settings first. Source imports without the editor modules use the verified Vencord archive in `data/.local/vencord-source.zip`. If the cache is missing or invalid, **Open in Phoenix** can download it from GitHub. Choose **Cancel** while it loads to stop the request. Opening settings leaves the installed plugin file unchanged.

A plugin that cannot start will stay disabled. Some options depend on missing Discord features. See the [per-entry results](research/VENCORD_RUNTIME.tsv) and [verified behavior](IMPLEMENTATION_STATUS.md#original-vencord-settings).

You can also open the manager with a local folder from PowerShell. The path must be absolute.

```powershell
.\betterphoenix.exe --install-plugin "D:\Plugins\spotifyControls"
```

### BetterDiscord settings in Phoenix

In v0.1.13 and later, **Settings** also works for enabled `.plugin.js` files that implement `getSettingsPanel()`. Open Phoenix, wait for **Plugins ready**, then choose **Plugins → Settings**. The plugin supplies the content and handles changes. Press **Esc** to close the panel.

- Use **Tab** and **Shift+Tab** to move between controls. **Enter** and **Space** activate a button. Arrow keys change a slider.
- Select a text or number field to edit it. **Enter** saves, **Tab** saves and advances, and **Esc** cancels the edit. Select the color swatch for RGB sliders or enter a hex color.
- Select a shortcut field, press a combination and confirm it with **Enter**. Windows records one shortcut while that field has focus. A plugin still needs a supported action to use the shortcut.
- The Windows file chooser shares the paths you select with the plugin. Cancel to share nothing. The picker grants no permission to read those files.

![The original demo showing a switch, color, dropdown and file chooser](../assets/screenshots/betterdiscord-settings.png)

*The original demo running in an isolated 800 × 600 native test window.*

To try it, review [Demo Plugin 0.1.0 by Zerebos](https://gist.github.com/zerebos/b13adc05f22df008ee5d0411d9d18ff0/46f4c64a45090f80cf7042851ef59fd3d5603a69) and save the [original file](https://gist.githubusercontent.com/zerebos/b13adc05f22df008ee5d0411d9d18ff0/raw/d16539a772bb840bfc3a66a6560738f7a347ecd6/DemoPlugin.plugin.js) as `DemoPlugin.plugin.js`. Drop it on the manager and enable **Demo Plugin**. Dismiss the changelog and open **Settings**. Turn on **Panel Root Setting**. In **View log**, look for `grandOverride true`. The demo logs changes and saves its version. Its example switches reset on reopening.

BetterPhoenix renders React elements, detached DOM elements and [supported HTML forms](VENCORD_COMPAT.md#betterdiscord-settings) inside the plugin worker. Unsupported panel formats report an error. Browser APIs and full visual parity remain open work. [Compatibility details](VENCORD_COMPAT.md#betterdiscord-settings) list the current controls.

After building and packaging on Windows, use the original file for the following check.

```powershell
npm run package:check -- --settings-demo "C:\path\to\DemoPlugin.plugin.js"
```

The check requires SHA-256 `60643ad0a76297afecd36177183eadb3c54f2fe0dee874467373d82398d24c6e`. It compares the installed bytes before and after two launches in a disposable profile. Add `--settings-picker` on an interactive desktop to test cancelling and selecting a generated PNG in the Windows picker. Add `--live-plugins` to exercise the portable manager against one open Phoenix window.

### Switch themes and plugins with a shortcut

**From v0.1.14**, [Toggle Your Stuff](https://betterdiscord.app/plugins/Toggle%20Your%20Stuff) can use its own saved shortcuts in the BetterPhoenix plugin list. The original script chooses which action matches the key. BetterPhoenix supplies the theme and plugin lists and the native controls.

1. Add a theme such as [Lagoon](../examples/Lagoon.theme.css) under **Themes**. Choose **Save and apply**.
2. Review [version 1.2.4 by square](https://github.com/Inve1951/BetterDiscordStuff/blob/73798454502652c0a996d637cb093bcc7578e672/plugins/toggleYourStuff.plugin.js). Save the [original file](https://raw.githubusercontent.com/Inve1951/BetterDiscordStuff/73798454502652c0a996d637cb093bcc7578e672/plugins/toggleYourStuff.plugin.js) as `toggleYourStuff.plugin.js`, drop it on **Plugins** and enable **Toggle-Your-Stuff**.
3. With Phoenix open and **Plugins ready** visible, choose **Settings**. Under **Themes**, select the hotkey field for Lagoon. Press **F8**, then **Enter**. Close settings with **Esc**.
4. Click the plugin's row in BetterPhoenix and press **F8**. Check Lagoon’s switch on **Themes**. Repeat the shortcut to restore it. If you have unsaved edits, changes stay in the preview until you save.
5. For a plugin shortcut, use a different key under **Plugins** in the same form. Press it with the switcher selected, then choose **Review request**. Check the target and any linked plugins. Choose **Yes** to make the change or **No** to leave them alone.

From v0.1.16, the preview responds while BetterPhoenix saves. You can switch again while the first save finishes. If saving fails, BetterPhoenix restores the last saved selection and shows the error. Edits you have not saved remain separate.

**From the manager.** Select a running plugin in **Plugins** and press **F1–F24** or **Ctrl+Shift+letter**. Check **Ctrl** and **Shift** next to the letter in the plugin's own settings. The search box stays a text field.

**From Phoenix in v0.1.40.** To use the same shortcut in Discord, keep BetterPhoenix running. This is optional and off by default.

1. Enable a single-file BetterDiscord plugin or an imported Vencord plugin that listens for key events. Check which shortcut the plugin uses.
2. Choose **Details**, select that same key and click **Allow in Phoenix**. Read the plugin name and key before you approve. Only one plugin can own a key.
3. Switch to your selected Phoenix window. Choose **Details** and **Remove shortcut** to revoke a key. If another app owns it, choose a different key in both places.

Windows reserves the approved shortcuts only when the selected Phoenix window has focus. You can choose F1–F11 or F13–F24 with optional Ctrl or Shift, Ctrl+Shift+A through Z, Ctrl+Comma or Ctrl+Period. F12, Alt, ordinary typing and shortcuts in other apps are excluded. A key already used by Discord may override its usual action. Permissions stay local and cover a specific plugin file. After changing a file, restart the plugin, remove the old permission and approve the new copy. The live test checks that Phoenix gains the approved key after restart and releases it on removal. A separate test checks focus changes and conflicts with two controlled windows. Neither test sends keys to Discord.

### Vencord keyboard listeners

In v0.1.40, **Plugins → Browse Vencord → Key listeners** shows entries that registered a key handler and removed it on shutdown. This result covers the listener. Check the action before enabling a plugin.

![The Key listeners filter in BetterPhoenix with WebKeybinds selected](../assets/screenshots/key-listeners.png)

To try the original WebKeybinds shortcut on Windows, install **WebKeybinds**, choose **Enable**, then open **Details**. Select **Ctrl+Comma**, choose **Allow in Phoenix** and confirm the plugin name. With the selected Phoenix window in front, hold Ctrl and press the comma key. The plugin requests the main **User Settings** page. BetterPhoenix ignores the request if the window changes, the approval expires or Phoenix no longer exposes a single enabled Settings button.

- The shortcut does not enable browser tab management, DevTools or settings subpages. F8Break registers an F8 listener but requires DevTools to pause execution.
- QuickReply also needs the live message store. Its keyboard handler alone cannot supply message history.
- To withdraw access, choose the key in **Details** and select **Remove shortcut**. If you replace the plugin file, review the new file before approving again.

![The original plugin’s native settings form with F8 assigned to a test theme named Breeze](../assets/screenshots/theme-shortcut.png)

To repeat the test with the pinned file on Windows, build and package the app, then run

```powershell
npm run package:check -- --theme-shortcut "C:\path\to\toggleYourStuff.plugin.js"
```

The check pins SHA-256 `4e9c281ac4e5592ff90a171aae4a8fcdf7f00e38fa8b3c4e67e7b54471a1e555`, compares the installed bytes before and after use, and exercises the original form and key handler across two launches. Add `--live-plugins` with one visible Phoenix desktop window to verify the navigation outline, review flow and saved state. The live test uses disposable profiles and sends input only to BetterPhoenix windows.

### View a plugin log

In **Plugins**, select a running JavaScript plugin and choose **View log**. Choose **Refresh** for newer messages. Select text and press Ctrl+C to copy it. Check the text for private information before sharing it.

The log belongs to the current run. Reloading or disabling a plugin clears its messages. Closing the log leaves the worker running. If a plugin fails to start, check the message at the bottom of the plugin list. The log viewer requires a running worker.

The [WelcomeBack example](../examples/WelcomeBack.plugin.js) writes its start count with `new BdApi("WelcomeBack").Logger.info(...)`. See the [logging APIs and limits](VENCORD_COMPAT.md#plugin-logging) for other supported calls.

### Keyboard controls

In **Plugins**, select a running plugin. When its interactive panel is visible over Discord, choose **Focus controls**. Use **Tab** and **Shift+Tab** to move, **Enter** or **Space** to activate a button, and **Escape** to return to Discord. Use the arrow keys, **Home** and **End** on sliders. The **Menu** key or **Shift+F10** opens a control’s menu if the plugin provides one.

Plugins can handle keys themselves. If you cannot see a control, check the plugin’s visibility settings. For example, turn off **Hover Controls** to keep the player buttons visible.

### Tooltips

Hover over the track, artist or album in SpotifyControls for about half a second. The player supplies the full names through its original `title` attributes. Leaving the label dismisses the tooltip. A plain title also works on elements created with `BdApi.DOM.createElement`.

For a custom hint, pass a plugin-owned element to `BdApi.UI.createTooltip`. This example assumes `button` is already in the plugin panel.

```js
const tip = BdApi.UI.createTooltip(button, "Resume playback", { side: "bottom" });
tip.disabled = true;  // Suppress automatic display on entry.
tip.show();          // Manual display still works.
setTimeout(() => tip.hide(), 1500);
```

The [BetterDiscord tooltip API](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/ui/tooltip.ts) also works through `new BdApi(name).UI` for these cases. Use `top`, `right`, `bottom` or `left` for `side`. The native window can flip to fit the screen unless `preventFlip` is set. Supported styles are `primary`, `info`, `success`, `warn` and `danger`. Only one text hint is shown per panel. Text is capped at 1,024 UTF-16 code units and long labels can be clipped. HTML labels, custom tooltip markup, popup tooltips and arbitrary Discord elements remain unsupported.

### Context menus

Right-click an interactive element that the plugin owns. Use the arrow keys and Enter to select an action, or press Escape to dismiss the popup. Volume controls accept clicks, drags and arrow keys. Closing the plugin or hiding the client retires the popup.

Vencord plugins can [modify their own menus](VENCORD_COMPAT.md#plugin-owned-context-menus). If you see **Phoenix menu unavailable**, the plugin requires a built-in Discord menu that BetterPhoenix cannot connect to yet. It stays disabled. Reinstalling the plugin will not add that connection.

In v0.1.7 and later, **No Phoenix composer connection** means the plugin needs Discord’s chat bar or message events. BetterPhoenix can import these files but cannot connect them to a live draft yet. The plugin stays disabled and your messages are unchanged.

In v0.1.10 and later, **No Phoenix server list connection** means a plugin needs the native server rail and Discord data. [Server list extensions](VENCORD_COMPAT.md#server-list-extensions) can be imported from the full repository ZIP but stay disabled until a live connection is available. There is no extra ServerListAPI download to install.

In SpotifyControls, right-click the cover for **Open Album**, **View Album Cover** and **Volume**. The viewer uses the local artwork thumbnail. The volume request needs a supported Windows mixer session. The original plugin only attaches its song and artist menus when it receives IDs. The Windows media source currently supplies names without those IDs. Album links can also be incomplete. The **Use Spotify URIs** preference changes the original plugin’s link format when a link is available.

Install only trusted plugins. During a panel click or menu selection, a plugin can write text to the clipboard or request that Windows open an HTTPS or Spotify link. The bridge does not read the clipboard.

## Try a single file

1. Save [WelcomeBack.plugin.js](../examples/WelcomeBack.plugin.js) with its full filename.
2. Open **Plugins → Add plugin...** and select it, or drop the file on the manager. Installation copies the file into **Open folder** and leaves it off.
3. Search for **WelcomeBack** and choose **Enable**. Look for the start count at the bottom of the manager. A connected, visible Phoenix window also gets a short greeting.
4. Choose **Reload**. The count should increase. Choose **Disable** to stop it. Choose **Remove** to stop the script and move the installed copy to a backup. Saved settings stay in your profile.
5. **Undo remove** restores the last script removed in this session, with its switch off. If the filename is taken, the manager leaves the existing file alone. For an older removal, use **Add plugin...** and select the backup under `data/.local/removed-plugins/`. Each removal keeps a separate copy.

A single file needs a `/** ... */` metadata comment with `@name` in its first 8 KiB. Keep the name stable and unique. Include `@author` and `@version` for the list. The worker looks for `start()` and `stop()` on the exported plugin. See the example above for cleanup and a saved setting. Importing a file does not guarantee compatibility. The [native renderer](VENCORD_COMPAT.md#betterdiscord-rendering) supports a subset of React, ReactDOM and plugin-owned elements. Node.js, Discord’s internal modules, arbitrary Webpack patches, general network access and compilation of BetterDiscord TypeScript files remain unavailable.

To try an unchanged BetterDiscord plugin, disable the other Oneko copies first. Choose **Plugins → Add plugin...**, select [oneko.plugin.js](../tests/fixtures/oneko-betterdiscord/oneko.plugin.js), then select **OnekoPlugin → Enable**. This version uses a cached script and GIF. Choose **Disable** to remove the cat.

### BetterDiscord entry points

Versions 0.1.11 and later support [BetterDiscord classes and factories](https://docs.betterdiscord.app/plugins/introduction/structure), including arrow functions and CommonJS default exports. The [worker](../native/plugins/compat/betterdiscord.inc) supplies the metadata object before startup. The [header reader](../native/plugins/bd_metadata.hpp) handles multiple lines and repeated fields. The object includes the plugin name, ID, author, version, description when supplied, installed filename, slug, byte size, file timestamps and custom tags. Each instance owns its callbacks. Existing object exports and functions with their own lifecycle methods also work.

The worker uses the installed filename for `__filename` and a virtual `plugins` directory for `__dirname`. It supports the [worker-provided CommonJS modules](#commonjs-helpers). Receiving a `runAt` tag does not provide Discord's startup phases. App-specific Webpack modules still require a compatible Phoenix connection.

To check an actual factory, download the pinned [NoReplyMention 0.2.4](https://raw.githubusercontent.com/Zerthox/BetterDiscord-Plugins/b093d2ac4ba4d66216272978e5a69c0f56d7065c/dist/bd/NoReplyMention.plugin.js) from [Zerthox’s MIT-licensed repository](https://github.com/Zerthox/BetterDiscord-Plugins/tree/b093d2ac4ba4d66216272978e5a69c0f56d7065c). After `npm run build:desktop` and `npm run package:desktop`, run `npm run package:check -- --reply-factory "C:\path\to\NoReplyMention.plugin.js"`. The check verifies SHA-256, uses the portable installer and compares the installed bytes before and after testing. A disposable worker supplies local reply actions to exercise the original patch and cleanup. No messages are sent. **Live reply actions are unavailable** in Phoenix, so the plugin cannot suppress real mentions yet.

## Try a live React panel

1. Download [FocusTimer.plugin.js](../examples/FocusTimer.plugin.js) with its full filename. In a build with [reactive hooks](VENCORD_COMPAT.md#reactive-hooks), choose **Plugins → Add plugin...**, select the file and enable **FocusTimer**.
2. With Phoenix visible, press **Focus for 25 minutes**. The next row shows the local end time. You can also use **Focus controls**, then press Space.
3. Choose **Reload** in the manager. The same end time should appear. Press **Cancel focus timer** to clear the deadline.

The example stores one local deadline and schedules one timeout. Disabling it removes the panel and cancels the timeout. The saved deadline survives. Enabling the plugin again resumes the timer or shows a completion notice if the time has passed.

## Try a folder

1. Extract the plugin if it arrived in a ZIP. Pick the individual folder that contains `plugin.json` or `manifest.json`. For a working example, try [Click counter](../examples/click-counter/) or [Local clock](../examples/local-clock/).
2. Drop that folder onto BetterPhoenix. You can also choose **Plugins → Add plugin...** and select the manifest. The app checks the entry syntax, copies the package to **Open folder** and leaves it disabled.
3. Select **Enable** when you trust the plugin. For Click counter, connect Phoenix and click the button to increase the count. Select **Reload** to reread the installed files. The count persists.
4. **Remove** stops the worker and moves the installed folder to `data/.local/removed-plugins/`. **Undo remove** moves it back intact with its switch off. A replacement at the original path prevents restoration and leaves the backup alone. You can also add an archived folder manually after reopening the manager.

The source you selected stays untouched. Editing the source outside BetterPhoenix has no effect on an installed copy. To replace an installed version, remove it and add the revised folder. Keep the plugin ID stable to retain settings.

`Running` means the script started. Local clock and Oneko draw click-through layers over the visible client. They cannot add interactive Discord controls. Panels without an explicit position stack automatically. Fixed-position content may overlap other panels. If a plugin interferes with startup, use [safe mode](GETTING_STARTED.md#start-with-plugins-paused) to disable it.

## Create your own folder package

Copy the [manifest](../examples/local-clock/plugin.json). Give the folder and `id` a new, unique lowercase name using letters, numbers and hyphens. Set a display name and version. Keep `runtime` set to `js`, `api` at 1 and `capabilities` at 4 for this visual example.

The entry script exports an object with `start()` and `stop()`. Both methods receive that object as `this`. Create UI in start, retain references to it and your timer IDs, then remove the UI and clear your timers in stop. Use [the modular example](../examples/click-counter/src/index.cjs) to split a plugin across files.

### Local modules

A `plugin.json` package declares its own relative JavaScript entry. A `manifest.json` package uses `name` for its ID and `index.js` for its entry. Built-in Oneko and native DLLs have separate loading paths. To import a Vencord TypeScript source tree that also has a manifest, select its `index.ts` or `index.tsx` directly.

- Use `require("./lib")` for local JavaScript and `require("../labels.json")` for data. The resolver tries exact paths, then `.js`, `.cjs`, `.json` and directory index files. Write paths with forward slashes and matching case. A CSS import with an explicit `.css` extension returns text for `BdApi.DOM.addStyle`.
- A worker loads a private snapshot on activation. Repeated requests for a module share its exports. Circular dependencies can see partial exports. The host resolves dependencies when the plugin requests them, so a missing dependency can fail on enable or later.
- The importer accepts up to 256 entries including folders, 12 levels of nesting, 8 MiB per file, 16 MiB total and a 64 KiB manifest. It copies JavaScript, JSON, CSS, common images, documentation, licenses and source maps. Dot-prefixed paths and `node_modules` are skipped. Linked files and unsupported file types can prevent import.
- Use a built CommonJS package. The worker provides [events and utility helpers](#commonjs-helpers). Other Node.js system modules, npm installation, external paths and remote module downloads are unavailable. Installing a folder runs no package scripts. Native DLLs require manual installation and have the full privileges of the manager.

| API | Current behavior |
| --- | --- |
| `document.createElement`, `document.body` | A small native tree with append, insert and remove. It cannot query Discord's UI. |
| `textContent`, `style.background`, `style.height` | Native text and backgrounds. A document panel defaults to stacked rows. Styles can use the supported [flex and grid rules](VENCORD_COMPAT.md#responsive-panels). |
| `setInterval`, `setTimeout` and their clear functions | Use globals or `window` methods. Additional arguments follow the delay and keep their identity. Callbacks must be functions. A shared 100 ms tick per plugin pauses while the hosted client is unavailable, minimized or hidden. |
| `requestAnimationFrame`, `cancelAnimationFrame` | One-shot callbacks on host ticks. Multiple callbacks can run in order, and each is cancellable. |
| `localStorage`, `window.localStorage` | Persistent strings with `getItem`, `setItem`, `removeItem`, `key`, `length` and `clear`. |
| `BdApi.Data` | Use `save(name, key, value)`, `load(name, key)` and `delete(name, key)` for JSON values. With `new BdApi(name).Data`, omit the name argument. |
| `indexedDB` (v0.1.7 and later) | Per-plugin version 1 databases with explicit keys, single-store transactions and up to 64 KiB per serialized database. See [supported operations](VENCORD_COMPAT.md#plugin-databases). |
| [`BdApi.Utils`](#betterdiscord-utilities) | Search component trees, merge settings and debounce callbacks in v0.1.8 and later. |
| `BdApi.DataStore` | Legacy string access using `get`, `set` and `delete`. |
| `BdApi.Themes` | List installed themes with `getAll()`, or use `get` and `isEnabled` with the exact name or filename. `enable`, `disable` and `toggle` change a local switch. No downloads or CSS files are exposed. |
| `BdApi.Plugins.enable`, `disable`, `toggle` and `reload` | Request a change to an installed plugin. Choose **Review request** on the requesting plugin to confirm. `isEnabled` reflects committed state. |
| `BdApi.Plugins.get(idOrFile)` and `getAll()` | Read metadata for installed plugins, including disabled ones. Available in v0.1.12 and later. |
| `BdApi.Plugins.isEnabled(idOrFile)` | Check an enabled plugin by ID or an installed script by filename. Also available on `new BdApi(name).Plugins`. |
| [`BdApi.UI.showToast(message, options)`](VENCORD_COMPAT.md#toast-messages) | The manager shows a short message. Versions 0.1.8 and later also show a temporary, click-through message over Phoenix with plugin windows enabled. |
| `BdApi.UI.showNotice(content, options)` | [Native notice](VENCORD_COMPAT.md#notices) with buttons, timeout, close callback and a returned close function. |
| `BdApi.UI.alert(title, content)` and `BdApi.UI.showConfirmationModal(title, content, options)` | [Version 0.1.13](VENCORD_COMPAT.md#plugin-dialogs) supports native dialogs with text, React content, buttons and callbacks. |
| `BdApi.UI.buildSettingsPanel`, `buildSettingItem` and `showChangelogModal` | [Plugin settings](#betterdiscord-settings-in-phoenix) and changelogs in v0.1.13 and later. See [supported components](VENCORD_COMPAT.md#betterdiscord-settings) for limits. |
| `crypto.randomUUID()` | Generates a fresh UUID in the worker. |
| [`BdApi.UI.createTooltip(node, text, options)`](#tooltips) | Display a text hint on hover or call `show()` and `hide()`. |
| [`BdApi.Patcher`](VENCORD_COMPAT.md#betterdiscord-method-patches) | Wrap JavaScript methods inside the current worker with `before`, `instead` and `after`. Supports individual removal, `getPatchesByCaller` and `unpatchAll`. |
| `BdApi.ContextMenu` | `buildItem`, `buildMenu`, `open` and `close` for plugin-owned elements. Supports text, groups, separators, toggles and radio items. Native Discord menu patching is unavailable. |

## Navigation events

An enabled BetterDiscord plugin can define `onSwitch()`. BetterPhoenix listens for changes to the selected Home, Discover or server item in the main Discord window when a listener is active. Repeated notifications for the same selection are ignored. The callback receives no arguments. A switch between two channels in the same server or between two DMs is outside this signal. Plugins that need the new channel ID or live message data still need a compatible data source.

## CommonJS helpers

Both single-file BetterDiscord plugins and CommonJS folder packages can use `require` and `module.require`. The worker provides the following modules in memory. No Node.js process or WebView runs alongside Discord.

| Import | Available in the worker |
| --- | --- |
| `events`, `node:events` | EventEmitter, listener management and the worker’s event helpers |
| `util`, `node:util` | `inspect`, `format`, `formatWithOptions`, `promisify`, `callbackify` and `inherits` |

A request for `./events` still resolves inside the package. `BdApi.Webpack.getByKeys("inspect", "promisify")` returns the same utility object as `require("util")` in that worker. The formatter limits output to 16,384 characters. It handles circular objects and ordinary getters without calling the getters. Console colors, wrapping and advanced inspection options can differ from Node. Filesystem, subprocess and network modules are unavailable.

## BetterDiscord utilities

Versions 0.1.8 and later expose the same helpers on `BdApi.Utils` and `new BdApi(name).Utils`. The [native worker tests](../native/plugins/compat/bd_utils_tests.hpp) cover `findInTree`, `getNestedValue`, `className`, `escapeHTML`, `extend`, `debounce`, `mapObject` and `semverCompare`. A positive comparison means the second version is newer.

The helpers operate on plugin-provided values. Tree searches skip cycles. Settings merges copy own enumerable keys and skip `__proto__`. Timers use the worker tick. The [upstream utility API](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/api/utils.ts) also exposes module loading features that require a compatible module provider.

Starting in v0.1.40, a plugin can use `BdApi.Utils.cache(factory)` to resolve an object once, read it through the returned function or its `get` property, and invalidate it with `reset()`. The cache distinguishes a stored `undefined` from a missing value. The companion `cache.proxy` resolves an object, function or class when used. Both support a positive integer call limit.

A plugin can extend `BdApi.Utils.Store` to coordinate local views. Listeners subscribe through `addChangeListener`, unsubscribe through its return value or `removeChangeListener`, and run when the plugin calls `emitChange()`. These stores only see data the plugin provides. They do not grant access to Discord account state.

Maintainers can run `node scripts/check-bd-utils.mjs --download` on Node 22.13 or newer. The [comparison](../scripts/check-bd-utils.mjs) downloads eight pinned TypeScript modules, verifies each SHA-256 before loading it and compares their output with the worker helpers.

### Offline fetch

The worker provides `BdApi.Net.fetch`, `new BdApi(name).Net.fetch` and global `fetch` for data and Blob URLs it supports, packaged resources and [approved cached data](#optional-rule-data). GET and HEAD are supported. A response provides status, headers, text, JSON, Blob, byte and ArrayBuffer reads. Clone a response before consuming it twice. An abort signal can cancel a queued read.

Missing files, unknown URLs, altered cached data and requests with a body fail. Discover uses the manager's download path. Installing from it grants no network access to a plugin.

### Plugin documents and animation

Plugin code can check its own document’s focus and visibility, observe focus, blur and visibility changes, and read supported computed styles for measured elements. A worker only sees its own tree. The window state follows the client and its keyboard panel. Minimizing or hiding the client suspends visual updates.

The native renderer supports a fixed, click-through layer made of absolutely positioned elements. Short decorative text can translate, fade and rotate while the original script receives transition completion or cancellation events. Click-through decorations can span a 3840 × 2160 window in landscape or portrait orientation. The visible area is limited to 4096 pixels per side and 8,847,360 pixels in total. Interactive panels still have a 2048-pixel limit per side. Complex transforms, arbitrary browser layout, web navigation and network imports remain limited.

To reproduce the visual-plugin checks, first build and package the desktop app. Review the original [BetterDiscord sprite](https://github.com/VWilk/Oneko_BetterDiscord/blob/b118ec4f3caf32a5db1e6c29da933e58aa53f331/oneko.plugin.js) and [Snowfall](https://github.com/Inve1951/BetterDiscordStuff/blob/71dfee1db3fdf9431468329a172c6972f2a882eb/plugins/Snowfall.plugin.js) scripts. Save trusted copies locally with their original filenames. The command below executes their code in separate temporary profiles and checks the original and installed bytes before and after testing.

~~~powershell
node scripts/check-portable.mjs --bd-sprite .\oneko.plugin.js --bd-decoration .\Snowfall.plugin.js
~~~

The sprite test checks three activation cycles and transparent pixels. The decoration test runs the same installed plugin in 800 × 360 and 3840 × 2160 offscreen Windows clients. Each run checks visible pixels, hide, resume and teardown. Neither source is bundled by this test. See [animation measurements](PERFORMANCE.md#animated-plugin-documents) for the scope and limitations.

### Isolated widget styles and cancellation

The development branch after v0.1.56 supports `attachShadow({ mode: "open" })` and `attachShadow({ mode: "closed" })` in the plugin document. Append a `style` element directly to the returned root to style a widget. The panel renderer inherits variables and text styles from the host. A selector in the surrounding document cannot select private children. Keep the returned reference for a closed root.

The [tree tests](../tests/dom-mutations.test.mjs) check local styles, native drawing commands, queries, observer boundaries, clicks and removal. A composed click targets the host outside the root. Slot projection, `:host`, and `::slotted` are unsupported. This API cannot attach a widget to arbitrary Phoenix controls.

Use `AbortSignal.any([controller.signal, AbortSignal.timeout(3000)])` to end a request on either shutdown or timeout. The first signal to abort supplies the reason. [Cancellation tests](../tests/worker-events.test.mjs) cover duplicate sources, nested signals and a timeout racing with plugin shutdown. A missing Discord module can still prevent startup.

### Pointer movement in plugins

Use `document` or `window` to receive `pointermove` and `mousemove`. The worker sends one sample when the cursor enters its visible client, then reports changed client positions. A capture listener works even when no one registered a bubbling listener. Removing the last listener stops sampling on that worker. The `once` and `signal` options also remove listeners.

```js
const lifetime = new AbortController();
window.addEventListener("pointermove", event => {
    const { clientX, clientY } = event;
    // Update a plugin element using client-relative coordinates.
}, { capture: true, signal: lifetime.signal });

// In your plugin’s stop handler
lifetime.abort();
```

`clientX`, `clientY`, `pageX`, `pageY`, `x` and `y` refer to this client. The [movement deltas](https://developer.mozilla.org/en-US/docs/Web/API/MouseEvent/movementX) represent physical pointer displacement between continuous samples. The first sample after re-entry has zero deltas. Native events omit desktop coordinates. They target the plugin document and describe the mouse only. They do not expose Discord elements, arbitrary clicks, touch, pen or raw device input.

[Windows checks](../native/plugins/compat/document_pointer_tests.hpp) include 1,000 stationary samples, a translated viewport, capture, removal and abort. To test Windows hit detection after packaging, run `npm run package:check -- --live-document-pointer` from an idle desktop. The probe needs a minute without mouse or keyboard activity. Two nonactivating test windows briefly move under the cursor.

### Find shared components

`BdApi.Webpack.getBulk` accepts several lookup objects and returns results in their original order. `getBulkKeyed` uses named requests. A missing single result is `undefined`, an unmatched `all` query returns an empty array and a `fatal` query throws. Use `withKey` for the object and property that own a matching export.

Both loaders expose the same native inputs, buttons, links and dialogs. Use `BdApi.Webpack.getByKeys("TextInput", "Checkbox", "Button")` or import the controls from `@webpack/common`. The module with `openModal`, `closeModal` and `isModalOpen` also exposes `ConfirmModal`. A duplicate key keeps the current dialog. The native test verifies confirmation, Escape and single delivery of the close callback. `IconUtils` formats image URLs from the identifiers and hashes a plugin already has.

Native component providers expose their own named bindings through `declarationFilter` and `mapDeclarations`. These are live references to worker components, so patching and unpatching use the same objects. Lookups have no access to web bundle factories or to arbitrary Rust symbols. A plugin can still wait for a component or data provider that is missing on Phoenix.

For a shared component lookup, the worker also recognizes requests for multiple properties on the same props parameter when a bundler renamed that parameter. All requested members must appear on the same registered implementation. Unrelated functions, single-property queries, mixed objects and regular expressions retain their usual matching behavior.

### Watch a plugin document

A BetterDiscord class can implement [`observer(record)`](https://github.com/BetterDiscord/BetterDiscord/blob/8ee45aefd439a83264c0c1884bf4c55a88ee0375/src/betterdiscord/modules/pluginmanager.ts). The host calls it for each child-list change in that worker's document while the plugin is running. You can also register a [MutationObserver](https://developer.mozilla.org/en-US/docs/Web/API/MutationObserver/observe) directly on a plugin element.

```js
const changes = new MutationObserver(records => {
    for (const record of records) {
        for (const item of record.addedNodes) {
            if (item.nodeType === 1 && item.matches(".unread")) item.classList.add("highlight");
        }
    }
});
changes.observe(document.body, { childList: true, subtree: true });
// Call changes.disconnect() when you no longer need it.
```

The worker batches records in a microtask. It supports child lists, character data and attributes changed with `setAttribute`, `removeAttribute` and `classList`. Request previous values with `attributeOldValue` or `characterDataOldValue`. Use `attributeFilter` to select names. `takeRecords()` drains pending changes. `disconnect()` removes all the observer's subscriptions and discards its remaining records.

Use `new Image(width, height)` or `document.createElement("img")` for a plugin image. Both produce an `HTMLImageElement`. Assign a supported base64 image data URL or a blob URL created in the same worker. Await `image.decode()` or listen for `load` and `error`. Replacing or removing `src` discards the previous request. Remote URLs fail locally. The worker reflects `srcset` without selecting a network variant.

Use a [ResizeObserver](https://developer.mozilla.org/en-US/docs/Web/API/ResizeObserver) for the size of a plugin element and an [IntersectionObserver](https://developer.mozilla.org/en-US/docs/Web/API/IntersectionObserver) for its overlap with the local panel or an ancestor. Both use measured native layout. They need no timer or extra layout pass.

```js
const size = new ResizeObserver(([entry]) => {
    console.log(entry.contentRect.width, entry.contentRect.height);
});
const inView = new IntersectionObserver(([entry]) => {
    console.log(entry.isIntersecting, entry.intersectionRatio);
}, { threshold: [0, 0.5, 1] });

size.observe(panel);
inView.observe(panel);
// Call size.disconnect() and inView.disconnect() when the panel closes.
```

Use `content-box`, `border-box` or `device-pixel-content-box` for size reports. Intersection thresholds range from 0 to 1. The native subset supports margins in pixels and percentages, rectangular overflow clips, up to 256 thresholds and 512 observed pairs per worker. It does not measure obscuring windows, irregular masks or pixels reaching the display.

The observed document belongs to one plugin. It cannot expose Discord messages, other workers or Phoenix controls. Regular JavaScript fields, inline style objects and native window movement do not produce attribute records. Watcher registration does not start a timer. Stopping a worker retires its subscriptions.

## Plugin events

See [module discovery](VENCORD_COMPAT.md#module-discovery) for supported lookup methods, lazy resolution and missing-module behavior.

Vencord plugins can declare a `flux` object or import `FluxDispatcher` from `@webpack/common`. BetterDiscord plugins can use `BdApi.Webpack.getByKeys("dispatch", "subscribe")`. Both expose the same dispatcher inside a worker. An event sent by one worker stays there. The host delivers native events separately to each eligible plugin.

The dispatcher supports `subscribe`, `unsubscribe`, `dispatch`, `wait` and `isDispatching`. In v0.1.40, `register(callback)` returns a token for `unregister(token)`. A callback can run its dependencies first with `waitFor([token])`. Unknown tokens and circular dependencies raise an error. It takes a snapshot of listeners for each event, runs them in registration order and queues nested dispatches. A handler added during a callback starts receiving subsequent events. Removing a handler leaves the current snapshot intact. The host logs synchronous errors and rejected handler promises and clears subscriptions on shutdown. A worker can register up to 4,096 subscriptions and process up to 1,024 actions and deferred callbacks per dispatch chain.

To read current playback metadata, see [media store access](VENCORD_COMPAT.md#media-store-and-share-commands). The Windows player can supply titles and artwork without a Spotify track ID. Live chat sharing remains unavailable.

The Windows media provider supplies `SPOTIFY_PLAYER_STATE`. A plugin with a [voice panel](#show-call-duration) can also receive `RTC_CONNECTION_STATE` with `RTC_CONNECTED` or `RTC_DISCONNECTED`. This reports a local change in the visible controls. Channel, account, stream, message and individual voice member events still need their own native providers. A plugin can register those names, but registering a handler alone cannot make those events arrive.

- The [Vencord example](../tests/fixtures/flux/vencord/index.ts) declares a player-state handler. New imports requesting only that event receive read access. The importer identifies control requests through a literal `vcSpotifyMarker` lookup using `findByProps` or `findByPropsLazy`. Reimport older sources to refresh their access labels.
- The [BetterDiscord example](../tests/fixtures/flux/betterdiscord/index.js) uses a [JavaScript folder manifest](../tests/fixtures/flux/betterdiscord/plugin.json) with `capabilities: 8` for read-only media access. A standalone `.plugin.js` can dispatch local events and has no media permission.

## Linked plugins

Install each required plugin locally. Choose **Enable** on the plugin you want to use. If it needs other switches turned on, BetterPhoenix lists the plugins and flags media access. Choose **Yes** to start them together or **No** to leave everything as it was. When a plugin is missing, the manager shows the ID to install.

The manager starts shared requirements once, before the plugins that use them. If startup or saving fails, it stops the new workers and restores the previous switches. A plugin may already have saved some of its own data during startup. Turning off a shared requirement asks before stopping its consumers. Turning off a consumer leaves its requirements enabled. Disable dependent plugins before removing or reloading their shared requirement.

Vencord source imports read a literal `dependencies: ["Example"]` array on `definePlugin`. Reimport older sources to add the dependency list to their local metadata. A JavaScript folder can declare `"dependencies": ["Example"]` in `plugin.json`. Use exact plugin IDs, including case. An installed BetterDiscord script can satisfy a dependency through its `@name`.

Limits are 32 direct IDs, 64 levels and 128 plugins in one startup plan. Cycles, missing IDs and native DLL requirements stop activation. The manager does not download missing plugins or share JavaScript objects across workers. Plugins that need a specific Discord service still require its API to be available.

### Review a plugin before enabling it

Select an installed plugin and choose **Details**, double-click the row or press Enter on the list. The page shows the full status, local filename, ID, version, author and linked plugins where available. **Access** lists features the host makes available, such as media controls. Treat plugin code as trusted software. The list cannot describe everything that code might do. You can select and copy the text. Press Escape to return to the same search.

![Plugin details for the disabled WelcomeBack example](../assets/screenshots/plugin-details.png)

### Require a compatible version

JavaScript folder authors can keep an array of IDs for requirements that work with any version. To request specific releases, use an object in `plugin.json`. For example, a local add-on can depend on two other installed plugins.

```json
{
  "dependencies": {
    "SharedTools": "^1.2.3",
    "Calendar": ">=2.4.0 <3.0.0"
  }
}
```

Use full `major.minor.patch` versions. BetterPhoenix supports exact versions, `=`, `<`, `<=`, `>`, `>=`, `~` and `^`. Up to four space-separated comparisons must all match. In the [npm range syntax](https://docs.npmjs.com/cli/v6/using-npm/semver/#ranges), `~1.2.3` accepts later 1.2 patches and `^1.2.3` also accepts newer 1.x minors. `^0.2.3` stays in 0.2.x and `^0.0.3` stays on 0.0.3. Wildcards, partial versions and `||` are unsupported.

The host compares [SemVer](https://semver.org/spec/v2.0.0.html) precedence, ignores build metadata and accepts a leading `v`. A prerelease needs an explicit prerelease requirement with the same major, minor and patch. A missing or malformed version cannot meet a range. Use **Details** to see which copy is installed. An incompatible requirement blocks the whole activation before any new worker starts. Install a compatible copy, refresh the list and choose **Enable** again.

## Find installed plugins

**In v0.1.12 and later**, `BdApi.Plugins.get("Example")` returns a read-only record or `undefined`. You can use the installed filename for a single-file addon. `BdApi.Plugins.getAll()` returns a fresh array of records for available plugins, including disabled ones. Both methods also work on `new BdApi(name).Plugins`.

```js
const installed = BdApi.Plugins.get("Example.plugin.js");
if (installed && BdApi.Plugins.isEnabled(installed.id)) {
    console.log(installed.name, installed.version);
}
```

The record includes `id`, `name`, `version`, `author` and `description`, plus `filename` for single-file addons. Missing text fields are empty. A refresh picks up installed and removed files. Call `get` again after a refresh to see updated metadata. Addons that need another worker's live `instance`, settings or files remain unsupported.

Vencord plugins can use the [plugin registry](VENCORD_COMPAT.md#plugin-registry) in v0.1.12 and later. An installed peer is visible even when disabled. Looking it up does not execute it or share its settings.

## Check whether another plugin is enabled

A BetterDiscord addon can call `BdApi.Plugins.isEnabled("Example")`. A Vencord addon can import `isPluginEnabled` from `@api/PluginManager` and call `isPluginEnabled("Example")`. Use the exact plugin ID. A single-file addon also accepts its installed filename, such as `Example.plugin.js`.

An exact ID takes precedence over a filename. The result follows the manager switch. A plugin can check during module initialization, even if the other worker is still starting. A running worker receives changes on its next update. Unknown and disabled IDs return `false`. The shared list holds up to 64 KiB of UTF-8 keys. This API supplies no other plugin’s code, settings or instance. The manager handles [linked plugins](#linked-plugins). The lookup API cannot start another plugin.

## Settings and recovery

Hold **Shift** when opening BetterPhoenix or pass `--safe-mode` to [start with plugins paused](GETTING_STARTED.md#start-with-plugins-paused). The manager still lists installed files and lets you disable them. Startup, reload and configuration stay paused until you choose **Resume plugins** or start a normal session.

Each plugin has its own storage keyed by ID. BetterDiscord files use `@name`. Vencord sources use the literal `name` in `definePlugin`. Data and activation switches live in `data/.local/plugins.sqlite3` beside the portable app. With `--workspace`, look in `.local` under that folder. Quit BetterPhoenix before copying the profile. The manager ignores enable flags shipped in third-party `state.json` files. Enable previously installed third-party packages once after upgrading. Legacy DLL settings files need manual migration.

The script store allows 1,024 entries, 512 bytes per encoded key, 64 KiB per value and 1 MiB total per plugin. Changes are batched during execution and saved on normal shutdown. A crash can lose recent changes.

Each enabled JS plugin runs in its own QuickJS worker. The manager watches for worker exit or a stalled heartbeat and disables the affected plugin. Each worker has a 160 MiB process limit and a 64 MiB JS heap limit. Scripts are capped at 8 MiB, with 4,096 pending timers and 4,096 animation callbacks. The interpreter checks time limits of 500 ms for evaluation, 250 ms for each lifecycle call and 50 ms per tick. These limits help contain faults. Workers still run under your Windows account and native DLLs run inside the manager. See the [platform design](PLUGIN_PLATFORM.md) for remaining work.

## Verify changes

Run `npm run build:desktop` on Windows. The package test copies this example into a disposable workspace, checks its text and visibility, hides and restores the test window, and stops and restarts the package. See [real-client observations](IMPLEMENTATION_STATUS.md) for the extracted app.

After `npm run package:desktop`, open one native Phoenix client and leave it visible. Run `npm run package:check -- --live-plugins` to test automatic discovery from the verified ZIP. It enables bundled Oneko, checks the worker and sprite window, rescans, relaunches the manager with an unavailable selection, returns to automatic selection, restarts the manager and disables the plugin. The test uses temporary data and leaves Discord running. It checks bounds and click-through styles. It does not measure animation fidelity or change monitor scale.
