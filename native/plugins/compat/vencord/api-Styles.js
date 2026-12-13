// SPDX-License-Identifier: Apache-2.0
import { classNameToSelector } from "./utils-css";
export { classNameFactory } from "./utils-css";

// Each plugin has a private document. Its head is the native panel's CSS
// source, in insertion order. Never attach sheets to another worker.
export const managedStyleRootNode = document.head;
export const styleMap = new Map();

export function requireStyle(name) {
    if (!styleMap.has(name)) throw Error("Unknown managed stylesheet: " + name);
    return styleMap.get(name);
}

export function compileStyle(style) {
    if (!style.dom) throw Error("Enable the stylesheet before compiling it");
    style.dom.textContent = style.source.replace(/\[--(\w+)\]/g, (token, key) =>
        Object.hasOwn(style.classNames, key) && style.classNames[key]
            ? classNameToSelector(style.classNames[key]) : token);
}

export function isStyleEnabled(name) {
    return !!requireStyle(name).dom?.isConnected;
}

export function setStyleClassNames(name, names, recompile = true) {
    const style = requireStyle(name);
    style.classNames = names;
    if (recompile && style.dom?.isConnected) compileStyle(style);
}

export function enableStyle(name) {
    const style = requireStyle(name);
    if (style.dom?.isConnected) return false;
    style.dom ??= document.createElement("style");
    compileStyle(style);
    managedStyleRootNode.appendChild(style.dom);
    return true;
}

export function disableStyle(name) {
    const style = requireStyle(name);
    if (!style.dom?.isConnected) return false;
    style.dom.remove();
    style.dom = null;
    return true;
}

export function toggleStyle(name) {
    return isStyleEnabled(name) ? disableStyle(name) : enableStyle(name);
}
