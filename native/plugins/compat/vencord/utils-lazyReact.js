// SPDX-License-Identifier: Apache-2.0
import React from "react";

// Keep missing host components local to their slot in a settings dialog.
// Other render failures still reach the plugin's normal error boundary.
export const SettingsSection = React.createContext(false);
export class ComponentUnavailable extends Error {}

function MissingComponent({ reason }) {
    if (!React.useContext(SettingsSection)) throw reason;
    return React.createElement("div", {
        role: "alert", className: "vc-plugins-setting-error",
        style: { marginBottom: 12, whiteSpace: "normal" }
    },
        "This component is unavailable in Phoenix.");
}

export function LazyComponent(factory) {
    let Component;
    return props => {
        if (Component == null) {
            try { Component = factory(); }
            catch (reason) {
                if (!(reason instanceof ComponentUnavailable)) throw reason;
                return React.createElement(MissingComponent, { reason });
            }
        }
        return React.createElement(Component, props);
    };
}
