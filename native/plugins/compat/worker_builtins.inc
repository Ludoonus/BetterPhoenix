// SPDX-License-Identifier: Apache-2.0
// One set of pure helpers per CommonJS worker. Never pass module names
// through to a host resolver. Local paths such as ./events stay local.
#include "node_events.inc"
R"BUILTIN(
    let events,utility;
    function builtinName(request) {
        switch (request) {
            case "events": case "node:events": return "events";
            case "util": case "node:util": return "util";
        }
    }
    function builtin(request) {
        switch (builtinName(request)) {
            case "events": return events ??= eventsModule();
            case "util": return utility ??= BdApi.Webpack.getById("util");
        }
        throw new TypeError("Node modules are unavailable in this plugin worker.");
    }
)BUILTIN"
