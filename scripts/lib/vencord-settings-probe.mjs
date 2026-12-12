// SPDX-License-Identifier: Apache-2.0
// Test-only harness. No third-party source is shipped. The caller verifies the
// repository digest before extracting these two files into memory.
export function settingsProbe(tags, activities) {
  const commands = tags.slice(tags.indexOf('export interface Tag'));
  const toggle = activities.match(/^function handleActivityToggle\([^\n]*\) \{[\s\S]*?^\}/m)?.[0];
  if (!commands.includes('export function addTag(') || !commands.includes('export function removeTag(') ||
      !toggle?.includes('ignoredActivities.splice(')) throw Error('Missing pinned settings handlers.');
  return String.raw`import { definePluginSettings } from "@api/Settings";
import definePlugin, { OptionType } from "@utils/types";
const registrations = new Set();
function unregisterCommand(name) { registrations.delete(name); }
function registerTagCommand(tag) { registrations.add(tag.name); }
${commands}
${toggle}
const settings = definePluginSettings({
    edit: { type: OptionType.BOOLEAN, default: false, description: "Edit both settings",
        onChange(enabled) {
            if (enabled) addTag({ name: "greet", message: "hello" });
            else removeTag("greet");
            if (registrations.has("greet") !== enabled) throw Error("Tag callback failed");
            handleActivityToggle({ stopPropagation() {} }, { id: "42" });
        } },
    result: { type: OptionType.STRING, description: "Last render", disabled: true, default: "pending" },
    tagsList: { type: OptionType.CUSTOM, default: {} },
    ignoredActivities: { type: OptionType.CUSTOM, default: [] }
});
export default definePlugin({
    name: "NestedSettings", description: "Original settings handlers", settings,
    patches: [{ find: "#{intl::USER_PROFILE_ACCOUNT_POPOUT_BUTTON_A11Y_LABEL}",
        replacement: { match: /(AccountPanel),\{/, replace: "$self.Readout,{Base:$1," } }],
    Readout() {
        const s = settings.use(["tagsList", "ignoredActivities"]);
        const count = getTags().length, items = s.ignoredActivities;
        // Updating plain deliberately avoids a second save or notification.
        settings.plain.result = count === 0 && !items.length ? "empty" :
            count === 1 && items.length === 1 ? getTag("greet")?.message + "/" + items[0]?.id : "invalid";
        return null;
    }
});`;
}
