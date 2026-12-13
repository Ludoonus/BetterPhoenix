// SPDX-License-Identifier: Apache-2.0
// BetterDiscord ReactUtils operates only on the worker's own reconciler.
import React from "react";
import { instance, activeRoot } from "./react-tree";
import { refreshComponents } from "./renderer";

const memo = Symbol.for("react.memo");
const forward = Symbol.for("react.forward_ref");
const lazy = Symbol.for("react.lazy");
const skippedOwners = ["Popout", "Tooltip", "Scroller", "BackgroundFlash"];

function getOwnerInstance(node, options = {}) {
    const { include, exclude = skippedOwners, filter } = options;
    for (let fiber = instance(node)?.return; fiber; fiber = fiber.return) {
        const component = fiber.stateNode;
        if (!component?.isReactComponent) continue;
        const name = fiber.type?.displayName || fiber.type?.name;
        if (!name || (include ? !include.includes(name) : exclude?.includes(name))) continue;
        if (!filter || filter(component)) return component;
    }
    return null;
}

function wrapElement(input) {
    const children = Array.isArray(input) ? input : [input];
    return class ReactWrapper extends React.Component {
        container = React.createRef();
        componentDidMount() {
            for (const child of children) this.container.current.appendChild(child);
        }
        componentWillUnmount() {
            const parent = this.container.current;
            if (parent) for (const child of children) {
                if (child.parentNode === parent) parent.removeChild(child);
            }
        }
        render() {
            return <div className="react-wrapper" ref={this.container} />;
        }
    };
}

function getType(type) {
    for (let i = 0; i < 32; ++i) {
        if (type?.$$typeof === memo) type = type.type;
        else if (type?.$$typeof === forward) type = type.render;
        else if (type?.$$typeof === lazy) {
            if (type._payload?._status !== 1) return () => undefined;
            type = type._payload._result?.default;
        } else return type;
    }
    throw TypeError("Cyclic or excessively nested React wrappers");
}

// Component inspection is synchronous. Hooks used in a preview must never
// subscribe a listener, mutate a mounted tree or run an effect.
const noop = () => {};
const identity = value => value;
const actionState = (_, initial) => [initial, noop, false];
const suspended = {};
let nextId = 0;
const preview = {
    useState: initial => [typeof initial === "function" ? initial() : initial, noop],
    useReducer: (_, initial) => [initial, noop],
    useMemo: create => create(),
    useRef: (current = null) => ({current}),
    useCallback: identity,
    useContext: context => context._currentValue,
    useDeferredValue: identity,
    useSyncExternalStore: (_, snapshot) => snapshot(),
    useTransition: () => [false, run => run()],
    useOptimistic: current => [current, noop],
    useFormState: actionState,
    useActionState: actionState,
    useId: () => "bp-" + (++nextId).toString(36),
    useEffect: noop, useLayoutEffect: noop, useImperativeHandle: noop, useInsertionEffect: noop, useDebugValue: noop,
    use(value) {
        if (typeof value?.then !== "function") return value?._currentValue;
        if (value.status === "fulfilled") return value.value;
        if (value.status === "rejected") throw value.reason;
        throw suspended;
    }
};
function wrapInHooks(component, overrides = {}) {
    const render = getType(component);
    return props => {
        const react = React.__CLIENT_INTERNALS_DO_NOT_USE_OR_WARN_USERS_THEY_CANNOT_UPGRADE;
        const previous = react.H;
        try {
            react.H = { ...preview, ...overrides };
            return render(props);
        } catch (error) {
            if (error !== suspended) throw error;
        } finally {
            react.H = previous;
        }
    };
}

function createNodePatcher() {
    let replacements = new WeakMap();
    function wrap(type, callback) {
        const finish = (props, output, owner) => {
            if (!replacements) return output;
            if (typeof output?.then === "function") return output.then(value => finish(props, value, owner));
            const result = callback(props, output, owner);
            return result === undefined ? output : result;
        };
        if (type?.$$typeof === memo) return React.memo(wrap(type.type, callback), type.compare);
        if (type?.$$typeof === forward)
            return React.forwardRef((props, ref) => finish(props, type.render(props, ref)));
        if (type?.$$typeof === lazy) {
            // Resolve only if React actually renders the patched element.
            return React.lazy(async () => {
                let component;
                try { component = type._init(type._payload); }
                catch (pending) {
                    if (typeof pending?.then !== "function") throw pending;
                    await pending;
                    component = type._init(type._payload);
                }
                return {default: wrap(component, callback)};
            });
        }
        if (type?.prototype?.isReactComponent) return class extends type {
            render() { return finish(this.props, super.render(), this); }
        };
        if (typeof type !== "function") throw TypeError("Expected a React component");
        return props => finish(props, type(props));
    }
    return {
        patch(element, callback) {
            if (!replacements) return;
            const { type } = element;
            if (!replacements.has(type)) {
                const replacement = wrap(type, callback);
                const descriptors = Object.getOwnPropertyDescriptors(type);
                for (const name of Reflect.ownKeys(descriptors)) {
                    if (name in replacement || name === "prototype") continue;
                    Object.defineProperty(replacement, name, descriptors[name]);
                }
                if (!replacement.displayName) replacement.displayName = type.displayName || type.name;
                replacements.set(type, replacement);
                replacements.set(replacement, replacement);
            }
            element.type = replacements.get(type);
        },
        destroy() { replacements = undefined; }
    };
}

export const ReactUtils = Object.freeze({
    get rootInstance() { return activeRoot(); },
    getInternalInstance: instance, getOwnerInstance, getType, wrapElement, wrapInHooks,
    createNodePatcher, rerenderComponent: refreshComponents
});
