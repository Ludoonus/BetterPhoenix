// SPDX-License-Identifier: Apache-2.0
import path from "node:path";

export const aliases = {
    "@api/ContextMenu": "api-ContextMenu.js",
    "@api/Commands": "api-Commands.js",
    "@api/Settings": "api-Settings.js",
    "@api/Styles": "api-Styles.js",
    "@api/PluginManager": "api-PluginManager.js",
    "@components/ErrorBoundary": "components-ErrorBoundary.jsx",
    "@components/Flex": "components-Flex.jsx",
    "@components/Icons": "components-Icons.jsx",
    "@components/Paragraph": "components-text.jsx",
    "@components/Span": "components-text.jsx",
    "@shared/debounce": "shared-debounce.js",
    "@utils/constants": "utils-constants.js",
    "@utils/css": "utils-css.js",
    "@utils/discord": "utils-discord.js",
    "@utils/lazyReact": "utils-lazyReact.js",
    "@utils/Logger": "utils-Logger.js",
    "@utils/misc": "utils-misc.js",
    "@utils/react": "utils-react.js",
    "@utils/text": "utils-text.js",
    "@utils/types": "utils-types.js",
    "@webpack/common": "webpack-common.js",
    "@webpack": "webpack.js",
};

// A host module may be imported by an alias and a relative path in the
// same graph. Resolve both through esbuild so the package module type
// cannot depend on which import finishes first.
export function registerHostAliases(builder, directory) {
    builder.onResolve({ filter: /^@/ }, request => {
        if (!Object.hasOwn(aliases, request.path)) return;
        return builder.resolve(path.join(directory, aliases[request.path]), {
            resolveDir: directory, kind: request.kind
        });
    });
}
