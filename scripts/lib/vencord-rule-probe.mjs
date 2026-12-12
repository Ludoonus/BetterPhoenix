// SPDX-License-Identifier: Apache-2.0
// The caller validates the repository digest. Exercise the actual offline
// handlers with local draft objects, never Discord's live composer.
export function ruleProbe(source) {
  const parser = source.match(/^function stringToRegex\([^\n]*\) \{[\s\S]*?^\}/m)?.[0];
  const rules = source.match(/^function applyRules\([\s\S]*?^const TEXT_REPLACE_RULES_CHANNEL_ID = .*;$/m)?.[0];
  const handler = source.match(/^    onBeforeMessageSend\([\s\S]*?^    \}/m)?.[0];
  if (!parser || !rules || !handler) throw Error('Missing pinned TextReplace source.');
  return String.raw`import definePlugin from "@utils/types";
import { Logger } from "@utils/Logger";
const settings = { store: {
    stringRules: [{ find: "hello", replace: "good morning", onlyIfIncludes: "friend" }],
    regexRules: [{ find: "/friend/gi", replace: "world" }, { find: "[" }]
} };
${parser}
${rules}
const hooks = {
${handler}
};
export default definePlugin({
    name: "RuleProbe", description: "Offline rule test",
    start() {
        const draft = { content: "hello friend\nFRIEND" };
        hooks.onBeforeMessageSend(TEXT_REPLACE_RULES_CHANNEL_ID, draft);
        if (draft.content !== "hello friend\nFRIEND") throw Error("Changed the exempt channel");
        hooks.onBeforeMessageSend("fixture", draft);
        if (draft.content !== "good morning world\nworld") throw Error("Multiline rules did not run");
        const other = { content: "hello" };
        hooks.onBeforeMessageSend("fixture", other);
        if (other.content !== "hello") throw Error("Ignored conditional rule");
    }
});`;
}
