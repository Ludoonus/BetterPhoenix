// SPDX-License-Identifier: Apache-2.0
import { cloneElement, isValidElement } from "react";
import { Logger } from "./utils-Logger";

// A worker is a plugin's lifetime boundary. Never share React objects with
// another worker, the desktop manager or a different popup.
export const navPatches = new Map();
export const globalPatches = new Set();
const logger = new Logger("ContextMenu");

function check(callback) {
    if (typeof callback !== "function") throw TypeError("Expected a menu patch function");
}

export function addContextMenuPatch(navId, callback) {
    check(callback);
    const ids = Array.isArray(navId) ? navId : [navId];
    if (ids.some(id => typeof id !== "string" || !id)) throw TypeError("Expected a menu ID");
    for (const id of ids) {
        if (!navPatches.has(id)) navPatches.set(id, new Set());
        navPatches.get(id).add(callback);
    }
}

export function removeContextMenuPatch(navId, callback) {
    if (Array.isArray(navId)) return navId.map(id => removeContextMenuPatch(id, callback));
    const patches = navPatches.get(navId);
    if (!patches?.delete(callback)) return false;
    if (!patches.size) navPatches.delete(navId);
    return true;
}

export function addGlobalContextMenuPatch(callback) {
    check(callback);
    globalPatches.add(callback);
}

export function removeGlobalContextMenuPatch(callback) {
    return globalPatches.delete(callback);
}

export function findGroupChildrenByChildId(id, children, matchSubstring = false) {
    const ids = Array.isArray(id) ? id : [id];
    const visited = new Set();
    function search(group) {
        if (!Array.isArray(group) || visited.has(group)) return null;
        visited.add(group);
        for (const child of group) {
            if (!child) continue;
            const props = child.props;
            const key = props?.id;
            if (typeof key === "string" && ids.some(value => matchSubstring ? key.includes(value) : key === value))
                return group;
            let nested = Array.isArray(child) ? child : props?.children;
            if (!nested) continue;
            // Callers splice the returned array. A detached wrapper would
            // report a match but silently discard the inserted items.
            if (!Array.isArray(nested)) nested = props.children = [nested];
            const found = search(nested);
            if (found) return found;
        }
        return null;
    }
    return search(children);
}

export function copyTree(child) {
    if (Array.isArray(child)) return child.map(copyTree);
    if (!isValidElement(child)) return child;
    const nested = child.props.children;
    return nested == null ? cloneElement(child) : cloneElement(child, {}, copyTree(nested));
}

export function _usePatchContextMenu(props, alias) {
    const { navId } = props;
    const children = copyTree(Array.isArray(props.children) ? props.children : [props.children]);
    const args = props.contextMenuAPIArguments ?? [];
    // A callback may change the registry. Apply those changes on the next
    // render and let the remaining callbacks run if one of them fails.
    const local = new Set(navPatches.get(navId));
    if (alias) for (const callback of navPatches.get(alias) ?? []) local.add(callback);
    const global = Array.from(globalPatches);
    for (const callback of local) {
        try { callback(children, ...args); }
        catch (error) { logger.error("Patch failed for", navId, error); }
    }
    for (const callback of global) {
        try { callback(navId, children, ...args); }
        catch (error) { logger.error("Global patch failed for", navId, error); }
    }
    return { ...props, children, contextMenuAPIArguments: args };
}
