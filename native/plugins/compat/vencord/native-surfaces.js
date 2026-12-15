// SPDX-License-Identifier: Apache-2.0
import { createRendererRoot } from "./renderer";

let mountSequence = 0;

// Phoenix owns the original controls. Both addon APIs render only the
// content that their React components add to that native surface.
export function mountVoiceSurface(element) {
    const root = document.createElement("div");
    root.slot = "voiceStatus";
    Object.defineProperty(root, "bpSurfaceId", { value: ++mountSequence });
    const render = createRendererRoot(root);
    const publish = document[Symbol.for("betterphoenix.voice")];
    if (typeof publish !== "function") throw Error("No native voice surface");
    let active = false;
    function update(visible) {
        if (visible === active) return;
        active = visible;
        try {
            const id = publish(active);
            render(active ? element({ channel: { id } }) : null);
        } catch (error) {
            active = false;
            publish(false);
            throw error;
        }
    }
    root.bpSetAvailable = update;
    document.body.appendChild(root);
    return () => {
        try { update(false); }
        finally {
            delete root.bpSetAvailable;
            root.parentNode?.removeChild(root);
        }
    };
}
