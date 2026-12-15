// SPDX-License-Identifier: Apache-2.0
// The imported framework selects and renders each editor. This adapter
// supplies the current worker's store, modal lifetime and native container.
import React, { useState } from "react";
import ErrorBoundary from "./components-ErrorBoundary";
import { Modal, openModal } from "./modals";
import { OptionType } from "./utils-types";
import { SettingsSection } from "./utils-lazyReact";

const dialogKey = "bp-vencord-settings";

function Fields({ settings, views, visible, write, onClose }) {
    const pluginSettings = settings.use();
    const [restart, setRestart] = useState(false);
    const [error, setError] = useState("");
    return <div className="vc-plugins-settings">
        {Object.entries(settings.def).map(([id, setting]) => {
            if (!visible(setting)) return null;
            const Component = views?.[setting.type];
            function onChange(value) {
                try {
                    write(id, value);
                    setError("");
                    if (setting.restartNeeded) setRestart(true);
                } catch (reason) {
                    setError(String(reason?.message || reason).slice(0, 200));
                }
            }
            const fallback = <div role="alert" className="vc-plugins-setting-error">{setting.displayName || id} could not be displayed.</div>;
            // Standalone source can supply its own component even when the
            // selected folder does not contain Vencord's editor registry.
            if (!Component && setting.type === OptionType.COMPONENT && typeof setting.component === "function")
                return <ErrorBoundary key={id} fallback={fallback}>
                    <setting.component option={setting} setValue={onChange} closePluginSettings={onClose} />
                </ErrorBoundary>;
            if (!Component) return null;
            return <ErrorBoundary key={id} fallback={fallback}>
                <Component {...{ id, setting, onChange, pluginSettings }}
                    definedSettings={settings} closePluginSettings={onClose} />
            </ErrorBoundary>;
        })}
        {error && <div role="alert" className="vc-plugins-setting-error">{error}</div>}
        {restart && <div>Reload the plugin to apply your changes.</div>}
    </div>;
}

export function openPluginSettings(plugin, visible, write, pages = []) {
    const views = plugin.settings?.def && globalThis.VencordHost.settingViews?.();
    const single = pages.length === 1 && !plugin.settingsAboutComponent && !plugin.settings?.def;
    const accountRequired = plugin.dependencies?.includes("UserSettingsAPI") &&
        globalThis.VencordHost.settingsConnected !== true;
    return openModal(({ onClose }) => <Modal title={single ? "Plugin settings" : plugin.name} subtitle={single ? undefined : "Settings"} onClose={onClose}>
        <SettingsSection.Provider value={true}>
            {plugin.settingsAboutComponent && <ErrorBoundary fallback={<div role="alert" className="vc-plugins-setting-error"
                style={{ marginBottom: 12, whiteSpace: "normal" }}>
                {accountRequired ? "Discord account settings are unavailable here." :
                    "The plugin’s information could not be displayed."}
            </div>}>
                <plugin.settingsAboutComponent />
            </ErrorBoundary>}
            {plugin.settings?.def && <Fields settings={plugin.settings} {...{ views, visible, write, onClose }} />}
            {pages.map(({ key, title, Component, Icon }) =>
                <ErrorBoundary key={key} fallback={<div role="alert" className="vc-plugins-setting-error">
                    {title} could not be displayed.
                </div>}>
                    <section aria-label={title}>
                        {!single && <div style={{ display: "flex", alignItems: "center", gap: 8, marginBottom: 8 }}>
                            {Icon && <Icon width={16} height={16} />}<strong>{title}</strong>
                        </div>}
                        <Component />
                    </section>
                </ErrorBoundary>
            )}
        </SettingsSection.Provider>
    </Modal>, { modalKey: dialogKey });
}
