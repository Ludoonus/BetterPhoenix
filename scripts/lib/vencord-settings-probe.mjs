// SPDX-License-Identifier: Apache-2.0
// First-party regression fixture for deep settings updates in the manager.
// Original plugin settings are exercised separately by the native ZIP test.
export function settingsProbe() {
  return String.raw`import { definePluginSettings } from "@api/Settings";
import definePlugin, { OptionType } from "@utils/types";

const settings = definePluginSettings({
    edit: { type: OptionType.BOOLEAN, default: false, description: "Edit both settings",
        onChange(enabled) {
            const { messages, queue } = settings.store;
            if (enabled) {
                messages.greeting = { text: "hello" };
                if (queue.push({ id: "42" }) !== 1) throw Error("push result");
            } else {
                if (!delete messages.greeting || "greeting" in messages) throw Error("delete result");
                if (queue.splice(0, 1)[0]?.id !== "42") throw Error("splice result");
            }
        } },
    result: { type: OptionType.STRING, description: "Last render", disabled: true, default: "pending" },
    messages: { type: OptionType.CUSTOM, default: {} },
    queue: { type: OptionType.CUSTOM, default: [] }
});
export default definePlugin({
    name: "NestedSettings", description: "Nested settings regression fixture", settings,
    patches: [{ find: "#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}",
        replacement: { match: /(AccountPanel),\{/, replace: "$self.Readout,{Base:$1," } }],
    Readout() {
        const { messages, queue } = settings.use(["messages", "queue"]);
        const count = Object.keys(messages).length;
        // Updating plain deliberately avoids a second save or notification.
        settings.plain.result = !count && !queue.length ? "empty" :
            count === 1 && queue.length === 1 ? messages.greeting?.text + "/" + queue[0]?.id : "invalid";
        return null;
    }
});`;
}
