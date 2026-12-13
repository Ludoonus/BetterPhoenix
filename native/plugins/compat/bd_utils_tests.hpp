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
    std::puts("PASS BetterDiscord utilities tree settings classes live aliases and debounce");
    return true;
}
}
