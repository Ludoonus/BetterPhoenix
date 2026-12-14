// SPDX-License-Identifier: Apache-2.0
// No filesystem paths cross this boundary. Native code accepts a single
// chooser request from a direct settings action, never an arbitrary path.
R"FILES(
    function fileChange(node, prop, type) {
        node.dispatchEvent(new Event(type, {bubbles:true}));
        if (typeof node.props?.[prop] !== "function") return;
        const event = {type, target:node, currentTarget:node};
        if (globalThis.VencordHost?.event) VencordHost.event(node,prop,event);
        else if (document.commitEvent) document.commitEvent(node,prop,event);
        else node.props[prop](event);
    }
    dom.installFileClick(node => {
        const owner = document.bpDialog;
        if (!owner || !node.isConnected) return;
        if (node.tagName === "A") {
            const url = String(node.href ?? node.props?.href ?? "");
            const name = String(node.download ?? node.props?.download ?? "");
            const blob = workerApi?.lookup(url);
            if (!blob || !/\.json$/i.test(name)) return;
            requestFiles(result => {
                if (!result) showToast("Could not save this JSON file. Choose a writable local folder.",{type:"error"});
            }, name.slice(0,128), workerApi.contents(blob));
            return;
        }
        const props = node.props || node;
        if (node.tagName !== "INPUT" || props.type !== "file" || props.bpPaths ||
            props.disabled || !owner.contains(node)) return;
        const validTarget = () => {
            const current = node.props || node;
            return owner === document.bpDialog && node.isConnected && owner.contains(node) &&
                !current.disabled && !current.bpPaths && current.type === "file";
        };
        requestFiles(rows => {
            if (!validTarget()) return;
            if (!rows) {
                showToast("Choose local files totaling 4 MiB or less.",{type:"error"});
                return;
            }
            if (!rows.length) {
                node.dispatchEvent(new Event("cancel",{bubbles:true}));
                return;
            }
            const api = localWorkers();
            let selection = api.fileList(rows);
            Object.defineProperties(node, {
                files: {configurable:true, get() { return selection; }},
                value: {
                    configurable:true,
                    get() { return selection.length ? "C:\\fakepath\\" + selection[0].name : ""; },
                    set(v) {
                        if (String(v)) throw TypeError("File inputs can only be cleared");
                        selection = api.fileList([]);
                    }
                }
            });
            fileChange(node,"onInput","input");
            if (validTarget()) fileChange(node,"onChange","change");
        },!!props.multiple,String(props.accept ?? "").slice(0,512));
    });
)FILES"
