// SPDX-License-Identifier: Apache-2.0
import Reconciler from "react-reconciler";
import * as tree from "./react-tree";
import { DefaultEventPriority, DiscreteEventPriority } from "react-reconciler/constants";

let priority = 0;
const noOp = () => {};
const context = {};
const rendererVersion = Symbol.for("betterphoenix.renderer.version");
const append = (parent, child) => {
    if (child.parentNode) child.parentNode.removeChild(child);
    parent.appendChild(child);
};
const insert = (parent, child, before) => {
    if (before === child) return;
    if (child.parentNode) child.parentNode.removeChild(child);
    parent.insertBefore(child, before);
};
const remove = (parent, child) => parent.removeChild(child);
function update(node, props) {
    const { children, ref, ...attributes } = props;
    node.props = attributes;
    if (attributes.checked != null) node.checked = !!attributes.checked;
    else if (node.checked == null && attributes.defaultChecked != null) node.checked = !!attributes.defaultChecked;
    if (attributes.onClick || attributes.onContextMenu) document.interactive = true;
    node.style = attributes.style || {};
    node.className = attributes.className || "";
    node.id = attributes.id || "";
    // React owns child elements and calls resetTextContent on transitions.
    // Writing an empty string for a component would remove its mounted nodes.
    if (attributes.dangerouslySetInnerHTML?.__html != null) {
        if (children != null) throw TypeError("Choose either markup or children");
        node.innerHTML = attributes.dangerouslySetInnerHTML.__html;
    } else if (typeof children === "string" || typeof children === "number") {
        const only = node.childNodes.length === 1 && node.firstChild;
        if (only?.nodeType === 3 && children !== "") only.nodeValue = String(children);
        else node.textContent = children;
    }
}
const renderer = Reconciler({
    rendererPackageName: "betterphoenix", rendererVersion: "2",
    supportsMutation: true, supportsPersistence: false, supportsHydration: false,
    isPrimaryRenderer: true, getRootHostContext: () => context, getChildHostContext: () => context,
    getPublicInstance: node => node, prepareForCommit: () => null, resetAfterCommit: tree.invalidate,
    createInstance(type, props) {
        const node = document.createElement(type);
        node[rendererVersion] = 2;
        update(node, props);
        return node;
    },
    createTextInstance(text) {
        return document.createTextNode(text);
    },
    shouldSetTextContent: (_, props) => props.dangerouslySetInnerHTML?.__html != null ||
        ["string", "number"].includes(typeof props.children),
    commitUpdate: (node, type, oldProps, props) => update(node, props),
    commitTextUpdate(node, oldText, text) { node.textContent = text; },
    resetTextContent(node) { node.textContent = ""; },
    appendInitialChild: append, appendChild: append, appendChildToContainer: append,
    insertBefore: insert, insertInContainerBefore: insert, removeChild: remove, removeChildFromContainer: remove,
    clearContainer(root) { while (root.childNodes.length) remove(root, root.childNodes[0]); },
    hideInstance(node) { node.hidden = true; }, unhideInstance(node) { node.hidden = false; },
    hideTextInstance(node) { node.hidden = true; }, unhideTextInstance(node) { node.hidden = false; },
    finalizeInitialChildren: () => false, preparePortalMount: noOp, detachDeletedInstance: noOp,
    getInstanceFromNode: tree.instance, shouldAttemptEagerTransition: () => false,
    scheduleTimeout: setTimeout, cancelTimeout: clearTimeout, noTimeout: -1,
    getCurrentUpdatePriority: () => priority, setCurrentUpdatePriority: n => { priority = n; },
    resolveUpdatePriority: () => priority || DefaultEventPriority,
    maySuspendCommit: () => false, maySuspendCommitOnUpdate: () => false,
    maySuspendCommitInSyncRender: () => false, preloadInstance: () => true,
    startSuspendingCommit: noOp, suspendInstance: noOp, waitForCommitToBeReady: () => null,
    getSuspendedCommitReason: () => null, requestPostPaintCallback: fn => setTimeout(fn, 0),
    resolveEventTimeStamp: () => Date.now(), resolveEventType: () => null,
    trackSchedulerEvent: noOp, resetFormInstance: noOp, NotPendingTransition: null
});

export function commit(fn) {
    const previous = priority;
    priority = DiscreteEventPriority;
    try {
        renderer.flushSyncFromReconciler(fn);
        renderer.flushPassiveEffects();
    } finally { priority = previous; }
}

// Re-render only matched components in this worker. The locked React 19.2
// reconciler uses DiscreteEventPriority as its synchronous update lane.
// Reusing the same element at the root lets unrelated subtrees bail out.
export function refreshComponents(target, filter) {
    const fn = Array.isArray(target) ? target[0]?.[target[1]] : target;
    const identity = f => f?.__originalFunction ?? f;
    const original = identity(fn);
    if (typeof original !== "function") return;
    const matches = new Map();
    tree.eachFiber((fiber, root) => {
        if (identity(fiber.type) !== original || (filter && !filter(fiber))) return;
        if (!matches.has(root)) matches.set(root, []);
        matches.get(root).push(fiber);
    });
    if (!matches.size) return;
    commit(() => {
        for (const [root, entries] of matches) {
            const element = root.current.memoizedState?.element;
            if (!element) continue;
            for (const fiber of entries) {
                // React can discard a function's new output if both its
                // props reference and hook state appear unchanged.
                if (fiber.memoizedProps && typeof fiber.memoizedProps === "object")
                    fiber.pendingProps = { ...fiber.memoizedProps };
                for (const part of [fiber, fiber.alternate]) {
                    if (!part) continue;
                    if (part.elementType === part.type) part.elementType = fn;
                    part.type = fn;
                    part.lanes |= DiscreteEventPriority;
                }
                for (let parent = fiber.return; parent; parent = parent.return) {
                    parent.childLanes |= DiscreteEventPriority;
                    if (parent.alternate) parent.alternate.childLanes |= DiscreteEventPriority;
                }
                if (fiber.stateNode?.isReactComponent) fiber.stateNode.forceUpdate();
            }
            renderer.updateContainerSync(element, root, null, null);
        }
    });
}

export function createPortal(child, container, key = null) {
    return renderer.createPortal(child, container, null, key);
}

export function createRendererRoot(container) {
    // Inline styles and text layout still apply without a stylesheet or buttons.
    document.hasReactRoot = true;
    document.commitSelection = commit;
    let failure;
    // React has already handled a caught error by committing the boundary's
    // fallback. Throwing it again here would tear down the entire modal.
    const uncaught = error => { failure = { error }; };
    const report = error => console.error("React render:", error);
    const root = renderer.createContainer(container, 0, null, false, null, "", uncaught, report, report, null);
    return function render(child) {
        failure = undefined;
        if (child != null) tree.attach(root);
        try {
            renderer.updateContainerSync(child, root, null, null);
            renderer.flushSyncWork();
            renderer.flushPassiveEffects();
            if (failure) throw failure.error;
        } finally {
            if (child == null || !root.current?.child) tree.detach(root);
        }
    };
}

export function mount(element, parent = document.body) {
    const container = document.createElement("div");
    parent.appendChild(container);
    const render = createRendererRoot(container);
    const removeRoot = () => {
        try { render(null); }
        finally { if (container.parentNode) container.parentNode.removeChild(container); }
    };
    try { render(element); }
    catch (error) { removeRoot(); throw error; }
    return removeRoot;
}
