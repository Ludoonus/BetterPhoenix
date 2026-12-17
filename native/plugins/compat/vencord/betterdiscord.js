// SPDX-License-Identifier: Apache-2.0
// Loaded on first access to React, in the same worker as the original plugin.
import * as React from "react";
import { statusSurfaces } from "./status-surfaces";
import { scrollClasses, scrollerBindings } from "./scrollers";
import { createMenus } from "./bd-menu";
import { spacing } from "./spacing";
import { showNotice, showNotification, clearNotices } from "./notices";
import { alert, showConfirmationModal, clearModals, modalBindings } from "./modals";
import { nativeControls } from "./native-controls";
import { openSettings, unavailableGuildChoices, buildSettingItem, buildSettingsPanel, showChangelogModal } from "./bd-settings";
import { Components } from "./bd-components";
import { Forms, formComponents } from "./settings-forms";
import * as hooks from "./hooks";
import { createRendererRoot, createPortal, commit } from "./renderer";

const roots = new Map();

function checkContainer(node) {
    if (!node || node.nodeType !== 1 || node.ownerDocument !== document)
        throw TypeError("Expected a plugin-owned element");
}

function createRoot(node) {
    checkContainer(node);
    if (roots.has(node)) throw Error("This element already has a root");
    document.interactive = true;
    const render = createRendererRoot(node);
    const root = {
        render(element) {
            if (roots.get(node) !== root) throw Error("Cannot update an unmounted root");
            render(element);
        },
        unmount() {
            if (roots.get(node) !== root) return;
            roots.delete(node);
            render(null);
        }
    };
    roots.set(node, root);
    return root;
}

const ReactDOM = {
    createRoot,
    createPortal(child, container, key) {
        checkContainer(container);
        return createPortal(child, container, key);
    },
    flushSync(fn = () => {}) {
        let value;
        commit(() => { value = fn(); });
        return value;
    },
    render(child, container, callback) {
        (roots.get(container) || createRoot(container)).render(child);
        callback?.();
    },
    unmountComponentAtNode(container) {
        const root = roots.get(container);
        root?.unmount();
        return !!root;
    }
};

export function load(installEventHandler = true) {
    const surfaces = installEventHandler ? statusSurfaces() : undefined;
    const menus = createMenus();
    const margins = surfaces ? spacing() : undefined;
    if (surfaces) {
        surfaces.modules.push(menus.module, menus.fields, ["menu-components", menus.components], ["spacing", margins.names, spacing],
            ["scroll-classes", scrollClasses], ["scrollers", scrollerBindings()],
            ["typography", { E:Components.Text }, Components.Text],
            ["buttons", { Button:Components.Button }, Components.Button],
            ["flex", { Flex:Components.Flex }, Components.Flex],
            ["forms", { ...Forms }, Forms.FormItem],
            ["form-fields", { ...formComponents }, formComponents.Field],
            ["form-switch", { default:formComponents.Switch }, formComponents.Switch],
            ["setting-switch", { default:formComponents.SwitchItem }, formComponents.SwitchItem],
            ["modals", modalBindings()], ["common", nativeControls()]);
    }
    if (installEventHandler) document.commitEvent = (node, prop, value) => {
        menus.commit(() => commit(() => node.props[prop](value)));
        return true;
    };
    return {
        React, ReactDOM, hooks, showNotice, showNotification, alert, showConfirmationModal, surfaces, menus,
        get ReactUtils() { return require("./bd-react").ReactUtils; },
        openSettings, unavailableGuildChoices, buildSettingItem, buildSettingsPanel, showChangelogModal, Components,
        dispose() {
            menus.dispose();
            margins?.remove();
            surfaces?.clear();
            clearModals();
            clearNotices();
            let error;
            for (const root of [...roots.values()]) {
                try { root.unmount(); }
                catch (e) { error ??= e; }
            }
            if (error) throw error;
        }
    };
}
