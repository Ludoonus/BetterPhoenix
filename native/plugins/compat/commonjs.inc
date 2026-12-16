// SPDX-License-Identifier: Apache-2.0
// Local imports only see the plugin snapshot. Standalone scripts and
// folder packages share the same list of worker-provided modules.
R"pkg(((entry, files, main) => {
)pkg"
#include "worker_builtins.inc"
R"pkg(
    const cache=new Map();
    const resolve=(from, request)=>{
        if (typeof request!=="string" || request.length>1024 || !/^\.\.?\//.test(request) ||
            /[\\:\0]/.test(request)) throw Error("Expected a relative plugin import in "+from);
        const parts=from.split("/");
        parts.pop();
        for (const part of request.split("/")) {
            if (!part || part===".") continue;
            if (part==="..") {
                if (!parts.length) throw Error("Import leaves the plugin folder in "+from);
                parts.pop();
            } else parts.push(part);
        }
        const path=parts.join("/");
        for (const tail of ["",".js",".cjs",".json","/index.js","/index.cjs","/index.json"]) {
            if (Object.hasOwn(files,path+tail)) return path+tail;
        }
        throw Error("Missing plugin module "+request+" in "+from);
    };
    function load(file) {
        if (cache.has(file)) return cache.get(file).exports;
        const mod=file===entry ? main : { exports:{} };
        cache.set(file,mod); // A cycle observes the current partial exports.
        mod.id=mod.filename=file;
        mod.loaded=false;
        const require=request=>builtinName(request) ? builtin(request) : load(resolve(file,request));
        require.resolve=request=>builtinName(request) ? request : resolve(file,request);
        mod.require=require;
        try {
            const source=files[file].replace(/^\uFEFF/,"");
            if (file.endsWith(".json")) mod.exports=JSON.parse(source);
            else if (file.endsWith(".css")) mod.exports=source;
            else {
                const fn=Function("exports","require","module","__filename","__dirname",
                    source.replace(/^#![^\n]*/,""));
                fn.call(mod.exports,mod.exports,require,mod,file,file.includes("/") ? file.slice(0,file.lastIndexOf("/")) : ".");
            }
            mod.loaded=true;
            return mod.exports;
        } catch (err) {
            cache.delete(file);
            throw err;
        }
    }
    load(entry);
}))pkg"
