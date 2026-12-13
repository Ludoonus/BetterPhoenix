// SPDX-License-Identifier: Apache-2.0
// The imported framework selects and renders each editor. This adapter
// supplies the current worker's store, modal lifetime and native container.
import React, { useState } from "react";
import ErrorBoundary from "./components-ErrorBoundary";
import { Modal, openModal } from "./modals";
import { OptionType } from "./utils-types";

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

export function openPluginSettings(plugin, visible, write) {
    const views = globalThis.VencordHost.settingViews?.();
    return openModal(({ onClose }) => <Modal title={plugin.name} subtitle="Settings" onClose={onClose}>
        {plugin.settingsAboutComponent && <ErrorBoundary fallback={<div role="alert" className="vc-plugins-setting-error">The plugin's information could not be displayed.</div>}>
            <plugin.settingsAboutComponent />
        </ErrorBoundary>}
        {plugin.settings?.def && <Fields settings={plugin.settings} {...{ views, visible, write, onClose }} />}
    </Modal>, { modalKey: dialogKey });
}
