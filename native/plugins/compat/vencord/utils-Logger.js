// SPDX-License-Identifier: Apache-2.0
// The worker console supplies severity and retention. Native text controls
// display the label and message without browser console CSS.
export class Logger {
    constructor(name, color = "white") {
        this.name = name;
        this.color = color;
    }
    static makeTitle(color, title) {
        return ["%c%s%c", "background: " + color + "; color: black; font-weight: bold;", title, ""];
    }
    log(...args) { console.log("[Vencord]", this.name + ":", ...args); }
    info(...args) { console.info("[Vencord]", this.name + ":", ...args); }
    debug(...args) { console.debug("[Vencord]", this.name + ":", ...args); }
    warn(...args) { console.warn("[Vencord]", this.name + ":", ...args); }
    error(...args) { console.error("[Vencord]", this.name + ":", ...args); }
    errorCustomFmt(format, ...args) {
        let index = 0;
        const message = String(format).replace(/%[%csdifoO]/g, token => {
            if (token === "%%") return "%";
            if (index >= args.length) return token;
            const value = args[index++];
            if (token === "%c") return "";
            if (token === "%i" || token === "%d") return String(parseInt(value, 10));
            if (token === "%f") return String(parseFloat(value));
            return String(value);
        });
        this.error(message, ...args.slice(index));
    }
}
