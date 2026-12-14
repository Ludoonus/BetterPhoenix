// SPDX-License-Identifier: Apache-2.0
// Standalone folders may omit @utils/text. Complete imports use their own copy.
export function formatDuration(ms, human = false) {
    const days = Math.floor(ms / 86400000);
    const hours = Math.floor(ms % 86400000 / 3600000);
    const minutes = Math.floor(ms % 3600000 / 60000);
    const seconds = Math.floor(ms % 60000 / 1000);
    const fields = [];
    if (days || hours) fields.push([hours, "h"]);
    if (!human || fields.length || minutes) fields.push([minutes, "m"]);
    fields.push([seconds, "s"]);
    const value = fields.map(([n, unit]) => human ? n + unit : String(n).padStart(2, "0"));
    return (days ? days + "d " : "") + value.join(human ? " " : ":");
}
