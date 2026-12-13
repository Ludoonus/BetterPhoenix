// SPDX-License-Identifier: Apache-2.0
import { createElement } from "react";
import { GuildStore } from "@webpack/common";
import { mount } from "./renderer";

// The source module owns registration, ordering and the error boundaries.
// The host only supplies the two surfaces and retires them on disconnect.
export function connectServerList(api, settings, disposers) {
    const positions = api.ServerListRenderPosition;
    if (typeof api.renderAll !== "function" || positions?.Above == null || positions.In == null)
        throw Error("Unsupported server list API. Import the complete Vencord ZIP.");
    function Surface({ position }) {
        settings?.use?.();
        return api.renderAll(position);
    }
    const roots = [];
    function detach() {
        for (const dispose of roots.splice(0).reverse()) dispose();
    }
    function update() {
        if (!GuildStore.isReady()) return detach();
        if (roots.length) return;
        try {
            for (const [position, slot] of [[positions.Above, "serverListAbove"], [positions.In, "serverListIn"]]) {
                const children = api.renderAll(position);
                if (!children.length) continue;
                roots.push(mount(createElement(Surface, { position })));
                document.body.childNodes.at(-1).slot = slot;
            }
        } catch (error) {
            detach();
            throw error;
        }
    }
    GuildStore.addChangeListener(update);
    disposers.push(() => { GuildStore.removeChangeListener(update); detach(); });
    update();
}
