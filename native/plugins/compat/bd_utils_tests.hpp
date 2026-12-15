// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
inline bool betterDiscordUtils(HWND client, const fs::path& workspace) {
    const auto source = workspace / L"Utilities.plugin.js";
    std::ofstream(source) << R"JS(
        /** @name Utilities */
        module.exports = {
            start() {
                const {Utils: U} = new BdApi("Utilities");
                const check = (pass, name) => { if (!pass) throw Error(name); };
                const item = {props: {id: 0, children: ["hello"]}};
                const tree = {private: {id: 1}, children: [null, item]};
                tree.children.unshift(tree);
                check(U.findInTree(tree, "id", {ignore: ["private"]}) === 0, "falsy lookup");
                check(BdApi.Utils.findInTree(tree, node => node?.id === 0,
                    {walkable: ["children", "props"]}) === item.props, "filtered tree");
                check(U.findInTree(tree, "missing") === undefined, "cycle");
                check(U.getNestedValue(item, "props.children.0") === "hello" &&
                    U.getNestedValue(item, "") === item, "nested value");
                check(U.className("a", [0, "b", [null, {c: true, d: false}]], 7) === "a b c 7", "classes");
                check(U.escapeHTML('<a href="&">') === '&lt;a href="&amp;"&gt;', "text escaping");
                const settings = {font: {weight: 300}, rows: [{x: 2}]};
                const current = {font: {size: 14}};
                check(U.extend(current, settings) === current && current.font.size === 14 &&
                    current.font.weight === 300 && current.rows[0] !== settings.rows[0], "merge settings");
                const mod = {a: 1, b: 2};
                const aliases = U.mapObject(mod, {first: Number.isInteger, absent: Array.isArray});
                mod.a = 3;
                check(aliases.first === 3 && Object.keys(aliases).includes("absent"), "live read");
                aliases.first = 5;
                check(mod.a === 5 && mod.b === 2, "live write");
                check(U.semverCompare("1.0.0-rc.2","1.0.0-rc.10") === 1 &&
                    U.semverCompare("2.0.0","2.0.0-rc") === -1 &&
                    U.semverCompare("1.0.0+x","1.0.0+y") === 0, "version comparison");
                check(U.Store === BdApi.Utils.Store && U.cache === BdApi.Utils.cache &&
                    Object.isFrozen(U.cache), "shared utility functions");
                class Preferences extends U.Store {
                    set(n) { this.value = n; this.emitChange(); }
                }
                const first = new Preferences(), other = new Preferences(), observed = [];
                const listener = () => observed.push(first.value);
                const off = first.addChangeListener(listener);
                first.addChangeListener(listener);
                first.initialize();
                other.set(1);
                first.set(2);
                off();
                first.set(3);
                check(observed.join() === "2", "store subscriptions");
                let runs = 0;
                const result = U.cache(() => { ++runs; return undefined; });
                check(!result.hasValue() && result() === undefined && result.hasValue() &&
                    result.get === undefined && runs === 1, "cache undefined");
                result.reset();
                check(!result.hasValue(), "cache reset");
                result.CALL_LIMIT = 2;
                result();
                result();
                check(runs === 2, "cache hit");
                result();
                check(runs === 3, "cache limit");
                let states = 0;
                const state = U.cache.proxy(() => ({ generation: ++states, enabled: false,
                    toggle() { this.enabled = !this.enabled; } }), true);
                const owner = state[Symbol.for("betterdiscord.cache.proxy")];
                check(!states && !owner.hasValue(), "lazy object");
                state.toggle();
                check(state.enabled && state.generation === 1 && Object.keys(state).includes("enabled"), "lazy set");
                owner.reset();
                check(!state.enabled && state.generation === 2, "lazy reset");
                const ClassRef = U.cache.proxy(() => class Option { constructor(n) { this.value = n; } });
                const instance = new ClassRef(17);
                check(instance instanceof ClassRef && instance.value === 17 &&
                    U.cache.proxy(() => n => 2 * n)(21) === 42, "lazy call and construct");
                const listeners = new Set();
                class Settings extends Preferences {
                    addChangeListener(fn) { listeners.add(fn); return super.addChangeListener(fn); }
                    removeChangeListener(fn) { listeners.delete(fn); super.removeChangeListener(fn); }
                }
                const view = new Settings(), slot = document.body.appendChild(document.createElement("div"));
                const {React, ReactDOM, Hooks} = BdApi;
                const renderer = ReactDOM.createRoot(slot);
                let paints = 0;
                function Label() {
                    ++paints;
                    const value = Hooks.useStateFromStores([view], () => view.value);
                    return React.createElement("span", null, "Number " + value);
                }
                view.set(11);
                renderer.render(React.createElement(Label));
                check(slot.textContent === "Number 11" && listeners.size === 1, "subscribed label");
                ReactDOM.flushSync(() => view.set(19));
                check(slot.textContent === "Number 19" && paints === 2 && listeners.size === 1, "changed label");
                ReactDOM.flushSync(() => view.set(19));
                check(paints === 2, "unchanged label");
                renderer.unmount();
                slot.remove();
                view.set(23);
                check(!listeners.size && paints === 2, "store detached after unmount");
                globalThis.calls = [];
                const send = U.debounce((x, y) => calls.push(x + y), 35);
                send("early", 1);
                send("last", 2);
                check(!calls.length, "debounce should defer");
            },
            stop() {}
        };
    )JS";
    compat::JsCompatRuntime runtime(client, {}, source);
    if (!runtime.start() || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL utility adapter: %ls %ls\n", runtime.error().c_str(), runtime.lastError().c_str());
        return false;
    }
    if (!pumpPanel(runtime, 170)) return false;
    runtime.tick();
    if (runtime.debugRun("calls.join()") != "last2") return false;
    runtime.stop();
    std::puts("PASS BetterDiscord cache lazy objects and Store hook subscription update and unmount");
    std::puts("PASS BetterDiscord utilities tree settings classes live aliases and debounce");
    return true;
}
}
