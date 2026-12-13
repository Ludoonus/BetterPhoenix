// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
inline bool asyncLifecycle(HWND client, const fs::path& workspace) {
    const auto work = workspace / L"async-start";
    const auto source = work / L"source";
    fs::create_directories(source);
    const auto script = work / L"Example.plugin.js";
    std::ofstream(script) << R"JS(/**
 * @name Example
 * @version 1.0.0
 * @author Test
 * @description Async lifecycle probe
 */
module.exports = class {
    async start() {
        localStorage.setItem("state", "opening");
        await new Promise(resolve => setTimeout(resolve, 3));
        if (!globalThis.allow) throw Error("Setup failed after timer");
        localStorage.setItem("state", "open");
    }
    async stop() {
        await Promise.resolve();
        throw Error("Cleanup failed after yield");
    }
};
)JS";
    {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.loadStorage(work, L"sample") || !app.start() || app.invokeLifecycle("start") ||
            app.lastError().find(L"Setup failed after timer") == std::wstring::npos) return false;
    }
    {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.loadStorage(work, L"sample") || !app.start() ||
            app.debugRun("globalThis.allow = true; localStorage.getItem('state') === null") != "true" ||
            !app.invokeLifecycle("start") || app.debugRun("localStorage.getItem('state')") != "open" ||
            !app.flushStorage(true) || app.invokeLifecycle("stop") ||
            app.lastError().find(L"Cleanup failed after yield") == std::wstring::npos) return false;
    }
    {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.loadStorage(work, L"sample") || !app.start() ||
            app.debugRun("localStorage.getItem('state')") != "open") return false;
    }
    std::ofstream(source / L"index.ts") << R"TS(
        import definePlugin from "@utils/types";
        export default definePlugin({
            name: "SampleAsync",
            async start() {
                await Promise.resolve();
                if (!globalThis.ready) throw Error("Start denied");
            },
            async stop() {
                await Promise.resolve();
                globalThis.stops = (globalThis.stops ?? 0) + 1;
            }
        });
    )TS";
    PluginHost host(work, client);
    if (host.installScript(source) != L"SampleAsync") return false;
    compat::JsCompatRuntime app(client, {}, work / L"plugins/vc-SampleAsync.vencord.js");
    if (!app.start() || app.invokeLifecycle("start") || app.lastError().find(L"Start denied") == std::wstring::npos ||
        app.debugRun("globalThis.ready = true; globalThis.stops") != "1" ||
        !app.invokeLifecycle("start") || !app.invokeLifecycle("stop") ||
        app.debugRun("globalThis.stops") != "2") return false;

    // A permanently unresolved Promise must neither hang the manager nor
    // be reported as a successful activation.
    std::ofstream(script) << "module.exports = { start(){ return new Promise(() => {}); }, stop(){} };";
    compat::JsCompatRuntime stalled(client, {}, script);
    if (!stalled.start() || stalled.invokeLifecycle("start") ||
        stalled.lastError().find(L"unavailable event") == std::wstring::npos) return false;
    std::puts("PASS asynchronous BD and Vencord startup, rollback, retry and stop");
    return true;
}

inline bool webWorkers(HWND client, const fs::path& workspace) {
    const auto work = workspace / L"dedicated-workers";
    const auto source = work / L"typescript";
    fs::create_directories(source);
    const auto script = work / L"Tasks.plugin.js";
    std::ofstream(script) << R"JS(/**
 * @name Tasks
 * @version 1.0.0
 * @author Test
 * @description Dedicated background work
 */
 const run = async () => {
    const assert = (ok, detail) => { if (!ok) throw Error(detail); };
    const rejected = (fn, name) => {
        try { fn(); }
        catch (e) { if (e.name === name) return; throw e; }
        throw Error("Expected " + name);
    };
    const input = Uint8Array.of(9, 65, 66, 67, 9);
    const binary = new Blob([input.subarray(1, 4), "-\u{1F60A}"], {type:"TEXT/PLAIN"});
    input.fill(0);
    const url = URL.createObjectURL(binary);
    const reply = await fetch(url);
    assert(binary.type === "text/plain" && binary.size === 8 && await reply.text() === "ABC-\u{1F60A}", "Blob bytes");
    const buf = new Uint8Array(await reply.arrayBuffer());
    const d = new TextDecoder();
    assert(d.decode(buf.subarray(1, 6), {stream:true}) === "BC-" && d.decode(buf.subarray(6)) === "\u{1F60A}", "Decoder stream");
    assert(await (await reply.blob()).slice(0, -5).text() === "ABC", "Blob slice");
    rejected(() => new TextDecoder("utf-8",{fatal:true}).decode(Uint8Array.of(0xff)), "TypeError");
    rejected(() => new Worker(url), "TypeError");
    URL.revokeObjectURL(url);
    assert(await fetch(url).then(() => false, () => true), "Revoked URL");
    rejected(() => new Worker("https://example.invalid/script.js"), "TypeError");
    const blob = new Blob(["onmessage = async e => {",
        "if (self !== globalThis || typeof BdApi !== 'undefined' || typeof window !== 'undefined' ||",
        " typeof require !== 'undefined' || typeof document !== 'undefined' || typeof fetch !== 'undefined') throw Error('scope');",
        "await Promise.resolve();",
        "if (e.data.self !== e.data || e.data.a !== e.data.b) throw Error('lost identity');",
        "e.data.a[0]++;",
        "setTimeout(() => postMessage({name: self.name, a: e.data.a, n: 2n ** 54n}), 3);",
        "};"
    ], {type:"text/javascript"});
    const uri = URL.createObjectURL(new Blob([blob],{type:blob.type}));
    rejected(() => new Worker(uri, {type:"module"}), "TypeError");
    const one = new Worker(uri, {name:"first"}), two = new Worker(uri, {name:"second"});
    rejected(() => new Worker(uri), "RangeError");
    URL.revokeObjectURL(uri);
    rejected(() => new Worker(uri), "TypeError");
    const big = new Uint8Array(1024 * 1024);
    rejected(() => one.postMessage(big, [big.buffer]), "RangeError");
    rejected(() => one.postMessage(() => {}, [big.buffer]), "DataCloneError");
    assert(big.buffer.byteLength === 1024 * 1024, "A failed send detached its input");
    const once = (worker, n, transfer) => new Promise((resolve, reject) => {
        const fail = () => reject(Error("removed listener fired"));
        worker.onerror = event => reject(event.error);
        worker.addEventListener("message", fail);
        worker.removeEventListener("message", fail);
        worker.addEventListener("message", e => resolve(e.data), {once:true});
        const bytes = Uint8Array.of(n);
        const data = {a:bytes,b:bytes}; data.self = data;
        worker.postMessage(data, transfer ? [bytes.buffer] : []);
        assert(bytes.length === (transfer ? 0 : 1), "Transfer ownership");
        if (!transfer) bytes[0] = 99;
    });
    const [first, second] = await Promise.all([once(one, 7, false), once(two, 91, true)]);
    assert(first.name === "first" && second.name === "second" && first.a[0] === 8 && second.a[0] === 92 &&
        first.n === 2n ** 54n, "Independent clones");
    one.terminate(); two.terminate(); two.terminate();
    const bad = URL.createObjectURL(new Blob(["throw Error('child failed')"]));
    const why = await new Promise(resolve => { new Worker(bad).onerror = e => resolve(e.message); });
    URL.revokeObjectURL(bad);
    assert(why.includes("child failed"), "Unreported child error");
    const late = URL.createObjectURL(new Blob(["postMessage(0)"]));
    const dead = new Worker(late);
    dead.onmessage = () => { globalThis.value = "late"; };
    dead.terminate();
    URL.revokeObjectURL(late);
    const final = URL.createObjectURL(new Blob(["postMessage('finished'); close();"]));
    const worker = new Worker(final);
    worker.onmessage = ({data}) => { globalThis.value = data; };
    URL.revokeObjectURL(final);
 };
 module.exports = { start:run, stop(){} };
)JS";
    {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.start() || !app.invokeLifecycle("start")) {
            std::printf("FAIL local worker: %ls %ls\n", app.error().c_str(), app.lastError().c_str()); return false;
        }
        const auto deadline = GetTickCount64() + 1000;
        while (app.debugRun("globalThis.value") != "finished" && GetTickCount64() < deadline) {
            app.tick();
            Sleep(2);
        }
        if (app.debugRun("globalThis.value") != "finished" || !app.invokeLifecycle("stop")) return false;
    }
    std::puts("PASS Blob URLs, isolated worker messages, binary transfers, bounds, errors and cancellation");

    // Exercise the actual imported library against an independent responder.
    // This protocol lives in the test only. The runtime sees ordinary messages.
    std::ofstream(source / L"index.ts") << R"TS(
        import definePlugin from "@utils/types";
        import { WorkerClient } from "@vap/core/ipc";
        let connection: WorkerClient;
        export default definePlugin({
            name: "AsyncClient",
            async start() {
                if (!IS_DISCORD_DESKTOP || !IS_UPDATER_DISABLED || IS_DEV || IS_WEB || IS_EXTENSION ||
                    IS_REPORTER || IS_ANTI_CRASH_TEST || IS_STANDALONE || IS_USERSCRIPT || IS_VESKTOP)
                    throw Error("Wrong desktop build flags");
                const script = [
                    "self.addEventListener('message', ({data: {event, data}}) => {",
                    "if (event !== 'vapIpc:message') return;",
                    "postMessage({event, data: {name:data.name, source:self.name, destination:data.source,",
                    "nonce:data.nonce, data:data.data.reduce((a,b) => a+b,0)}});",
                    "});",
                    "postMessage({event:'vapIpc:handshake',data:{id:self.name,channelIds:[]}});"
                ].join("\n");
                connection = new WorkerClient("client", "calculator", new Blob([script]), {name:"calculator"});
                await connection.init();
                globalThis.answer = await connection.run("sum", 15, 19, 8);
            },
            stop() { connection?.destroy(); }
        });
    )TS";
    PluginHost host(work, client);
    if (host.installScript(source) != L"AsyncClient") return false;
    compat::JsCompatRuntime app(client, {}, work / L"plugins/vc-AsyncClient.vencord.js");
    if (!app.start() || !app.invokeLifecycle("start") || app.debugRun("globalThis.answer") != "42" ||
        !app.invokeLifecycle("stop")) {
        std::printf("FAIL compiled WorkerClient: %ls %ls\n",app.error().c_str(), app.lastError().c_str());
        return false;
    }
    std::puts("PASS original IPC WorkerClient handshake, request, response and destroy");
    return true;
}

// This test is only called by the opt-in, digest-checked Vencord archive
// harness. A successful compile must not hide a missing runtime resource.
inline bool originalAsyncFailure(HWND client) {
    const auto root = fs::current_path();
    const auto workspace = root / L"async-approval";
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root / L"portable.flag") ||
        !fs::create_directory(workspace)) return false;
    PluginArchive source(root / L"Vencord.zip");
    for (size_t i = 0; i < source.entries().size(); ++i) {
        if (source.entries()[i].label != "shikiCodeblocks.desktop") continue;
        PluginHost host(workspace, client);
        const auto id = host.installArchive(source, i);
        if (id != L"ShikiCodeblocks") return false;
        const auto plugins = host.scan();
        if (plugins.size() != 1 || plugins[0].enabled || plugins[0].running) return false;
        if (host.start(id) || host.status(id).find(L"unavailable offline") == std::wstring::npos) {
            std::printf("FAIL original async start: %ls\n", host.status(id).c_str());
            return false;
        }
        const auto after = host.scan();
        if (after.size() != 1 || after[0].enabled || after[0].running || after[0].jsRuntime) return false;
        std::puts("PASS original ShikiCodeblocks import and unavailable offline resource rollback");
        return true;
    }
    return false;
}

// No explicit terminate in the plugin. The host owns shutdown on both a
// normal disable and the abrupt close of the whole plugin realm.
inline bool workerReloads(HWND client, const fs::path& workspace) {
    const auto script = workspace / L"Repeated.plugin.js";
    std::ofstream(script) << R"JS(
        module.exports = {
            async start() {
                const source = new Blob(["postMessage(41); onmessage = e => postMessage(e.data + 1)"]);
                const url = URL.createObjectURL(source);
                const worker = new Worker(url);
                URL.revokeObjectURL(url);
                await new Promise((resolve, reject) => {
                    worker.onerror = e => reject(e.error);
                    worker.onmessage = ({data}) => {
                        if (data === 41) worker.postMessage(data);
                        else if (data === 42) resolve();
                        else reject(Error("wrong reply"));
                    };
                });
            },
            stop() {}
        };
    )JS";
    const auto cycle = [&](int index) {
        compat::JsCompatRuntime app(client, {}, script);
        if (!app.start() || !app.invokeLifecycle("start") || (index % 2 && !app.invokeLifecycle("stop"))) {
            std::printf("FAIL worker cycle %d: %ls %ls\n", index, app.error().c_str(), app.lastError().c_str());
            return false;
        }
        return true;
    };
    if (!cycle(0) || !cycle(1)) return false;
    DWORD before{}, after{};
    if (!GetProcessHandleCount(GetCurrentProcess(), &before)) return false;
    const auto start = GetTickCount64();
    for (int n = 0; n < 100; ++n) if (!cycle(n)) return false;
    if (!GetProcessHandleCount(GetCurrentProcess(), &after)) return false;
    std::printf("Worker reloads: %llu ms, handles %lu to %lu\n", GetTickCount64()-start, before, after);
    if (after > before + 2) return false;

    // Interrupt a busy child even when its owner dies before a reply.
    std::ofstream(script) << R"JS(
        module.exports = {
            async start() {
                const worker = new Worker(URL.createObjectURL(new Blob(["postMessage(1); for (;;) {}"])));
                await new Promise(resolve => worker.onmessage = resolve);
            }, stop() {}
        };
    )JS";
    const auto busy = GetTickCount64();
    if (!cycle(0) || GetTickCount64() - busy > 1500) return false;
    std::puts("PASS 100 worker reloads and busy child cancellation");
    return true;
}
} // namespace bp::test
