// SPDX-License-Identifier: Apache-2.0
import { Tooltip, Spinner } from "./feedback";
import { ScrollerAuto, ScrollerThin, ScrollerNone, scrollerBindings, scrollClasses } from "./scrollers";
export { ScrollerAuto, ScrollerThin, ScrollerNone };
import { applicationTiming } from "./application-timing";
import React from "react";
import { composer } from "./api-Commands";
import { parse } from "./markup";
export { moment } from "./markup";
import { useStateFromStores } from "./hooks";
import { Modal, ConfirmModal, openModal, closeModal, openModalLazy, closeAllModals, isModalOpen, modalBindings } from "./modals";
import { Clickable, Anchor, nativeControls } from "./native-controls";
import { components as Menu } from "./menu";
import { HeaderBarIcon, Popout } from "./header";
import { Checkbox, SearchableSelect, Select, TabBar, TextArea, TextInput } from "./inputs";
import { ColorPicker } from "./bd-settings";
import { Components } from "./bd-components";
import { Forms, formComponents } from "./settings-forms";
export { Forms };
export const { Button, Flex, Text } = Components;
export const { Field, FieldSet, Stack, Switch, SwitchItem, RadioGroup, Divider, Slider, Heading } = formComponents;
export { React, Checkbox, SearchableSelect, Select, TabBar, TextArea, TextInput, ColorPicker };
export const {
    useCallback, useContext, useEffect, useLayoutEffect, useMemo, useReducer, useRef, useState
} = React;
export const ReactDOM = globalThis.BdApi.ReactDOM;
export const createRoot = ReactDOM.createRoot;

// Preserve the bounded page size for very large sections. Within a page,
// an explicit height gives the list its own viewport and scroll ref.
export const ListScrollerThin = React.forwardRef(function ListScrollerThin({
    sections = [], renderRow, renderSection, renderFooter, className, style, onScroll
}, ref) {
    const [offset, setOffset] = React.useState(0);
    const pageSize = 12;
    const counts = sections.slice(0, 256).map(size =>
        Number.isSafeInteger(size) && size > 0 ? Math.min(size, 100000) : 0);
    const total = counts.reduce((sum, size) => sum + size, 0);
    const start = Math.min(offset, Math.floor(Math.max(0, total - 1) / pageSize) * pageSize);
    const end = Math.min(total, start + pageSize);
    const nodes = [];
    for (let section = 0, base = 0; section < counts.length && base < end; section++) {
        const count = counts[section];
        if (count && base + count > start) {
            nodes.push(renderSection?.({ section }));
            for (let row = Math.max(0, start - base); row < count && base + row < end; row++)
                nodes.push(renderRow({ section, row, index: base + row }));
            if (base + count <= end) nodes.push(renderFooter?.({ section }));
        }
        base += count;
    }
    if (total > pageSize) nodes.push(React.createElement("div", { style: { display: "flex", gap: "8px" } },
        React.createElement("button", { disabled: !start, onClick: () => setOffset(start - pageSize) }, "Previous"),
        React.createElement("span", null, (start + 1) + "–" + end + " of " + total),
        React.createElement("button", { disabled: end >= total, onClick: () => setOffset(end) }, "Next")));
    return React.createElement(ScrollerThin, { className, style, onScroll, ref }, ...nodes);
});

export function Timestamp({ timestamp, className, style }) {
    const date = new Date(timestamp);
    if (!Number.isFinite(date.getTime())) return null;
    return React.createElement("time", { className, style, dateTime: date.toISOString() }, date.toLocaleString());
}

export function showToast({ text, variant, position, duration, icon, iconColor }) {
    globalThis.BdApi.UI.showToast(text, {
        type: variant === "critical" ? "error" : variant === "success" ? "success" : "default",
        position, timeout: duration, icon, iconColor
    });
}
// A user can be visible before any profile has been loaded. Never request
// a profile or manufacture one when the host has no matching snapshot.
export const DisplayProfileUtils = {
    getDisplayProfile(userId, guildId) {
        const store = globalThis.BdApi.Webpack.getStore("UserProfileStore");
        return (guildId == null ? null : store?.getGuildMemberProfile?.(userId, guildId))
            ?? store?.getUserProfile?.(userId) ?? null;
    }
};

// The only native route currently exposed is the top-level settings button.
// Never silently route an unsupported subpage to the wrong destination.
export const SettingsRouter = Object.freeze({
    openUserSettings(...args) {
        if (args.length) throw Error("Opening a Phoenix settings subpage is unavailable.");
        if (!globalThis.BetterPhoenixUI?.openUserSettings?.())
            throw Error("Open User Settings from an approved Phoenix shortcut.");
    }
});
export const LocaleStore = globalThis.BdApi.Webpack.getStore("LocaleStore");
export const UserSettingsProtoStore = globalThis.BdApi.Webpack.getStore("UserSettingsProtoStore");
export const AuthenticationStore = globalThis.BdApi.Webpack.getStore("AuthenticationStore");
export const UserStore = globalThis.BdApi.Webpack.getStore("UserStore");
export const DraftStore = globalThis.BdApi.Webpack.getStore("DraftStore");
export const UserProfileStore = globalThis.BdApi.Webpack.getStore("UserProfileStore");
export const GuildStore = globalThis.BdApi.Webpack.getStore("GuildStore");
export const SortedGuildStore = globalThis.BdApi.Webpack.getStore("SortedGuildStore");
export const ChannelStore = globalThis.BdApi.Webpack.getStore("ChannelStore");
export const SelectedGuildStore = globalThis.BdApi.Webpack.getStore("SelectedGuildStore");
export const GuildMemberStore = globalThis.BdApi.Webpack.getStore("GuildMemberStore");
export const GuildRoleStore = globalThis.BdApi.Webpack.getStore("GuildRoleStore");
export const RelationshipStore = globalThis.BdApi.Webpack.getStore("RelationshipStore");
export const SelectedChannelStore = globalThis.BdApi.Webpack.getStore("SelectedChannelStore");
export const VoiceStateStore = globalThis.BdApi.Webpack.getStore("VoiceStateStore");
export const PresenceStore = globalThis.BdApi.Webpack.getStore("PresenceStore");
export const UserGuildJoinRequestStore = globalThis.BdApi.Webpack.getStore("UserGuildJoinRequestStore");
export const GuildChannelStore = globalThis.BdApi.Webpack.getStore("GuildChannelStore");
export const ActiveJoinedThreadsStore = globalThis.BdApi.Webpack.getStore("ActiveJoinedThreadsStore");
export const ReadStateStore = globalThis.BdApi.Webpack.getStore("ReadStateStore");
export const ThemeStore = globalThis.BdApi.Webpack.getStore("ThemeStore");
export const ClientThemesBackgroundStore = globalThis.BdApi.Webpack.getStore("ClientThemesBackgroundStore");
export const WindowStore = globalThis.BdApi.Webpack.getStore("WindowStore");
export const PermissionStore = globalThis.BdApi.Webpack.getStore("PermissionStore");
export const SnowflakeUtils = globalThis.BdApi.Webpack.getById("snowflakes");
export const UsernameUtils = globalThis.BdApi.Webpack.getById("usernames");
export const IconUtils = globalThis.BdApi.Webpack.getById("icon-utils");
export const ChannelTypes = globalThis.BdApi.Webpack.getById("channel-types");
export const PermissionsBits = globalThis.BdApi.Webpack.getById("permission-bits");
export const FluxDispatcher = globalThis.BdApi.Webpack.getByKeys("dispatch", "subscribe");

export const SpotifyStore = globalThis.BdApi.Webpack.getStore("SpotifyStore");

export const PendingReplyStore = {
    getPendingReply: channelId => composer().getPendingReply(channelId)
};
export const MessageActions = {
    getSendMessageOptionsForReply: reply => composer().getSendMessageOptionsForReply(reply)
};

export const Flux = globalThis.BdApi.Webpack.getById("flux");

export { useStateFromStores };
export { Clickable, Anchor };

export { Tooltip, Spinner };

export const ContextMenuApi = {
    openContextMenu(...args) { globalThis.VencordHost.openContextMenu(...args); },
    closeContextMenu() { globalThis.VencordHost.closeContextMenu(); }
};
export { Menu, HeaderBarIcon, Popout };

// Register the actual exports. Lookups and named imports share identity.
export { Modal, ConfirmModal, openModal, closeModal, openModalLazy, closeAllModals, isModalOpen };

// Code stays plain text, including markup and angle brackets. Split large
// blocks at line boundaries to fit the native text measurement budget.
function codeBlock({ content, lang }) {
    const text = String(content ?? "");
    const blocks = [];
    for (let pos = 0; pos < text.length;) {
        let end = Math.min(text.length, pos + 2048);
        if (end < text.length) {
            const newline = text.lastIndexOf("\n", end - 1);
            if (newline >= pos + 1024) end = newline + 1;
            else if (/[\uD800-\uDBFF]/.test(text[end - 1])) --end;
        }
        blocks.push(React.createElement("pre", { key: pos }, text.slice(pos, end)));
        pos = end;
    }
    return React.createElement("div", { className: "bp-code-block", lang }, blocks);
}
export const Parser = { parse, defaultRules: { codeBlock: { react: codeBlock } } };

const modules = globalThis.VencordHost.modules;
if (typeof globalThis.__bpApplicationStart === "function") {
    modules.set("application-timing", applicationTiming(globalThis.__bpApplicationStart));
    delete globalThis.__bpApplicationStart;
}
modules.set("modals", modalBindings());
modules.set("scroll-classes", scrollClasses);
modules.set("scrollers", scrollerBindings());
modules.set("keyboard-classes", { key: "bp-keycap", combo: "bp-key-combo" });
modules.set("code-classes", { markup: "bp-markup", codeContainer: "bp-code-block" });
modules.set("parser", Parser);
modules.set("context-menu", ContextMenuApi);
modules.set("menu-components", Menu);
modules.set("header-components", { HeaderBarIcon, Popout });
modules.set("profile-utils", DisplayProfileUtils);
modules.set("forms", { ...Forms });
modules.set("form-fields", { ...formComponents });
modules.set("common", { ...nativeControls(), showToast });
modules.set("button-classes", {
    button: "bp-button", buttonWrapper: "bp-button-wrapper", notificationDot: "bp-notification-dot"
});
modules.set("input-classes", {
    button: "bp-input-button", buttonContainer: "bp-input-button-container", channelTextArea: "bp-input"
});
