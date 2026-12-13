// SPDX-License-Identifier: Apache-2.0
// A worker owns all roots below. Build the node index only for plugins that
// inspect it. Read root.current so an alternate from the previous render can
// never masquerade as the new owner, even after a subtree moves to a portal.
const roots = new Set();
let index;

export function attach(root) { roots.add(root); }
export function detach(root) { roots.delete(root); invalidate(); }
export function invalidate() { index = undefined; }

export function activeRoot() {
    if (roots.size === 1) return roots.values().next().value.current;
    const container = document.getElementById("app-mount");
    if (container) for (const root of roots) {
        if (root.containerInfo === container) return root.current;
    }
}

export function eachFiber(visit) {
    for (const root of roots) {
        const stack = [root.current];
        while (stack.length) {
            const fiber = stack.pop();
            visit(fiber, root);
            if (fiber.sibling) stack.push(fiber.sibling);
            if (fiber.child) stack.push(fiber.child);
        }
    }
}

export function instance(node) {
    if (!node || node.ownerDocument !== document) return null;
    if (!index) {
        const next = new WeakMap();
        eachFiber(fiber => {
            // Restrict indexing to host elements and text. Component instances
            // can have their own unrelated getters.
            if (typeof fiber.type !== "string" && fiber.tag !== 6) return;
            const host = fiber.stateNode;
            if (host?.ownerDocument === document && (host.nodeType === 1 || host.nodeType === 3))
                next.set(host, fiber);
        });
        index = next;
    }
    return index.get(node) ?? null;
}
