// SPDX-License-Identifier: Apache-2.0
R"JS(
    // The worker never opens a socket. resource() resolves exact, reviewed URLs
    // and verifies local files in the native host. Preserve its missing-data
    // request so the manager can offer the user the approved download.
    function offlineHeaders(type, size) {
        const values = new Map();
        if (type) values.set("content-type", type);
        if (size !== undefined) values.set("content-length", String(size));
        const key = name => String(name).toLowerCase();
        const readOnly = () => { throw TypeError("Response headers are read-only"); };
        const headers = {
            get: name => values.get(key(name)) ?? null,
            has: name => values.has(key(name)),
            entries: () => values.entries(),
            [Symbol.iterator]: () => values.entries(),
            keys: () => values.keys(),
            values: () => values.values(),
            forEach: (fn, receiver) => values.forEach((v,k) => fn.call(receiver, v, k, headers)),
            set: readOnly, append: readOnly, delete: readOnly
        };
        return Object.freeze(headers);
    }
    function offlineResponse(url, payload, head, signal) {
        let used = false;
        const available = () => { if (used) throw TypeError("Response body already used"); };
        const read = async kind => {
            available();
            used = !head;
            await Promise.resolve();
            signal?.throwIfAborted();
            if (kind === "text") return head ? "" : payload.text();
            const data = head ? new Blob([]) : payload.blob();
            return kind === "blob" ? data : data[kind]();
        };
        return {
            ok: true, status: 200, statusText: "OK", url, redirected: false,
            get headers() { return payload.headers(); },
            get bodyUsed() { return used; },
            clone() { available(); return offlineResponse(url, payload, head, signal); },
            text: () => read("text"), json: async () => parse(await read("text")),
            blob: () => read("blob"), arrayBuffer: () => read("arrayBuffer"), bytes: () => read("bytes")
        };
    }
    async function offlineFetch(input, options) {
        const signal = options?.signal;
        signal?.throwIfAborted();
        const method = String(options?.method ?? "GET").toUpperCase();
        if ((method !== "GET" && method !== "HEAD") || options?.body != null)
            throw TypeError("Offline resources only support GET or HEAD without a request body.");
        const url = String(input);
        const inline = url.startsWith("data:");
        if (!inline && url.length > 8192) throw RangeError("Resource URL exceeds 8192 characters.");
        // Retain a local object URL before it can be revoked. Yield before
        // decoding or reading from disk so a synchronous abort cancels the read.
        let blob = workerApi?.lookup(url);
        await Promise.resolve();
        signal?.throwIfAborted();
        if (inline) blob = localWorkers().inlineBlob(url);
        const text = blob ? undefined : resource(url);
        if (!blob && text === undefined) throw TypeError("This resource is unavailable offline.");
        const type = blob?.type ?? (url === sheetAddress ? "text/css" :
            url.endsWith(".json") ? "application/json" : url.endsWith(".js") ? "text/javascript" : "text/plain");
        // The common path for large cached JSON is a text read. Do not encode
        // it again unless a caller needs a binary copy or the exact byte count.
        const binary = () => blob ??= new Blob([text], {type});
        let headers;
        return offlineResponse(url, {
            blob: binary, text: () => text ?? blob.text(),
            headers: () => headers ??= offlineHeaders(type, binary().size)
        }, method === "HEAD", signal);
    }
    window.fetch = globalThis.fetch = offlineFetch;
    const net = Object.freeze({ fetch: offlineFetch });
)JS"
