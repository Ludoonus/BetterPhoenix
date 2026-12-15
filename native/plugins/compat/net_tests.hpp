// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "public_data.hpp"

namespace bp::test {
inline bool localFetch(HWND client, const fs::path& workspace) {
    const auto work = workspace / L"local-fetch";
    fs::create_directories(work);
    const auto script = work / L"Offline.plugin.js";
    std::ofstream(script) << R"JS(/**
 * @name Offline
 * @version 1.0.0
 * @author Test
 * @description Original API calls without a network connection
 */
module.exports = {
    async start() {
        const check = (ok, message) => { if (!ok) throw Error(message); };
        const fails = async (operation, expected) => {
            try { await operation(); }
            catch (error) {
                if (error === expected || error?.name === expected) return;
                throw error;
            }
            throw Error("Expected " + expected);
        };
        const net = new BdApi("Offline").Net;
        check(typeof net?.fetch === "function" && typeof BdApi.Net?.fetch === "function", "BdApi.Net missing");
        const address = "data:application/json;base64,eyJhIjo0Mn0=";
        const response = await net.fetch(new URL(address));
        check(response.ok && response.status === 200 && response.statusText === "OK" &&
            response.url === address && !response.redirected && !response.bodyUsed, "Response metadata");
        check(response.headers.get("Content-Type") === "application/json" &&
            response.headers.get("content-length") === "8" && !response.headers.has("missing") &&
            response.headers.get("missing") === null &&
            Object.fromEntries(response.headers)["content-type"] === "application/json", "Response headers");
        const copy = response.clone();
        check((await response.json()).a === 42 && response.bodyUsed && !copy.bodyUsed, "Independent bodies");
        await fails(()=>response.text(), "TypeError");
        await fails(()=>response.clone(), "TypeError");
        const bytes = new Uint8Array(await copy.arrayBuffer());
        check(bytes[0] === 123 && bytes.length === 8, "Byte response");
        const head = await BdApi.Net.fetch(address,{method:"head"});
        check(head.headers.has("content-type") && await head.text() === "" && !head.bodyUsed, "HEAD metadata only");
        const file = new Blob([Uint8Array.of(0,1,2,255)],{type:"application/octet-stream"});
        const url = URL.createObjectURL(file);
        const blobResponse = await BdApi.Net.fetch(url);
        URL.revokeObjectURL(url);
        check((await blobResponse.blob()).size === 4, "Existing read survives revocation");
        await fails(()=>net.fetch(url), "TypeError");
        const first = await window.fetch(address);
        check((await first.clone().bytes())[1] === 34 && (await first.json()).a === 42, "Window fetch parity");
        await fails(()=>fetch("data:text/plain;base64,eA==").then(r=>r.json()), "SyntaxError");
        for (const url of ["https://example.invalid/file", "file:///private", "http://localhost/", ""])
            await fails(()=>net.fetch(url), "TypeError");
        for (const method of ["POST","DELETE","TRACE","PATCH","PUT"])
            await fails(()=>net.fetch(address,{method}), "TypeError");
        await fails(()=>net.fetch(address,{body:"payload"}), "TypeError");
        await fails(()=>net.fetch("data:;base64,"+"A".repeat(5592409)), "RangeError");
        await fails(()=>net.fetch("https://example.invalid/"+"A".repeat(8192)), "RangeError");
        const reason = Error("cancelled by add-on");
        await fails(()=>net.fetch(address,{signal:AbortSignal.abort(reason)}), reason);
        const controller = new AbortController();
        const pending = net.fetch(address,{signal:controller.signal});
        controller.abort();
        await fails(()=>pending,"AbortError");
        const reader = new AbortController();
        const waiting = await net.fetch(address,{signal:reader.signal});
        reader.abort(reason);
        await fails(()=>waiting.json(), reason);
        const timer = AbortSignal.timeout(0);
        await new Promise(resolve=>setTimeout(resolve,5));
        await fails(()=>net.fetch(address,{signal:timer}), "TimeoutError");
        const valid = await net.fetch(address);
        check((await valid.json()).a === 42, "Recovery after timeout");
    }, stop() {}
};
)JS";
    compat::JsCompatRuntime app(client, {}, script);
    if (!app.loadStorage(work,L"offline") || !app.start() || !app.invokeLifecycle("start") ||
        !app.invokeLifecycle("stop")) {
        std::printf("FAIL offline fetch: %ls %ls\n",app.error().c_str(),app.lastError().c_str());
        return false;
    }
    std::puts("PASS scoped and static BdApi.Net offline fetch, headers, clones, refusal, limits and cancellation");
    return true;
}

// The first approved resource is supplied by the immutable catalog. No
// downloads run here. A caller can pass the exact file for a successful read.
inline bool localFetchData(HWND client, const fs::path& workspace, std::string_view approved = {}) {
    const auto& entry = data_files::catalog[0];
    const auto run = [&](const wchar_t* name, std::string_view content, bool wantNotice,
                         std::string_view operation) {
        const auto root = workspace / L"offline-public" / name;
        if (!fs::create_directories(root)) return false;
        if (!content.empty()) {
            const auto path = data_files::path(root,entry);
            fs::create_directories(path.parent_path());
            std::ofstream output(path,std::ios::binary);
            if (!output.write(content.data(),static_cast<std::streamsize>(content.size()))) return false;
        }
        const auto script = root / L"Snapshot.plugin.js";
        std::ofstream(script) << R"JS(/**
 * @name Snapshot
 * @version 1.0.0
 * @author Test
 * @description Public resource permission boundary
 */
module.exports = {
    async start() {
        const url = ")JS" << entry.address << R"JS(";
        const api = new BdApi("Snapshot").Net;
        const reject = async (operation, name) => {
            try { await operation; }
            catch (error) { if (error.name === name) return; throw error; }
            throw Error("Unexpected local response");
        };
)JS" << operation << R"JS(
    }, stop() {}
};
)JS";
        compat::JsCompatRuntime test(client, {}, script);
        if (!test.loadStorage(root,L"snapshot") || !test.start() || !test.invokeLifecycle("start") ||
            test.requestedData() != (wantNotice ? 1u : 0u) || !test.invokeLifecycle("stop")) {
            std::printf("FAIL offline data %ls: request=%u %ls %ls\n",name,test.requestedData(),
                        test.error().c_str(),test.lastError().c_str());
            return false;
        }
        return true;
    };
    const auto denied = R"JS(await reject(api.fetch(url),"TypeError");)JS";
    if (!run(L"unapproved", {}, false, R"JS(
        await reject(api.fetch(url+"?other"), "TypeError");
        await reject(api.fetch(url,{method:"POST"}), "TypeError");
        const controller = new AbortController();
        const pending = api.fetch(url,{signal:controller.signal});
        controller.abort();
        await reject(pending, "AbortError");
    )JS") || !run(L"absent", {}, true, denied) ||
        !run(L"changed", std::string(entry.bytes,'!'), true, denied) ||
        !run(L"oversize", std::string(entry.bytes+1,'!'), true, denied)) return false;
    std::puts("PASS cancelled and unknown URLs leave no data request, missing and invalid snapshots request approval");
    if (approved.empty()) return true;
    if (!data_files::verified(entry,approved)) return false;
    if (!run(L"valid", approved, false, R"JS(
        const response = await api.fetch(url);
        const bytes = await response.clone().bytes();
        if (response.headers.get("content-type") !== "application/json" ||
            response.headers.get("content-length") !== String(bytes.length) ||
            !Object.keys(await response.json()).length) throw Error("Public JSON snapshot");
    )JS")) return false;
    std::puts("PASS exact approved snapshot via bound BdApi.Net, binary clone and parsed JSON");
    return true;
}
} // namespace bp::test
