// SPDX-License-Identifier: Apache-2.0
// The supported subset uses the operating system's separators, grouping,
// calendar order and language names. It never loads browser resources.
R"intl((native => {
    function choose(locales) {
        if (locales == null || (Array.isArray(locales) && !locales.length)) return native(0, "");
        for (const name of Array.isArray(locales) ? locales : [locales]) {
            if (typeof name !== "string" || !/^[a-z]{2,8}(?:-[a-z0-9]{1,8})*$/i.test(name))
                throw RangeError("Invalid language tag");
            const resolved = native(0, name);
            if (resolved) return resolved;
        }
        return native(0, "");
    }
    function output(value) {
        if (value == null) throw RangeError("Windows could not format this value");
        return value;
    }
    function NumberFormat(locales, options = {}) {
        if (!new.target) return new NumberFormat(locales, options);
        if ((options.style ?? "decimal") !== "decimal" || (options.notation ?? "standard") !== "standard")
            throw RangeError("Only decimal number formatting is available");
        const locale = choose(locales);
        const min = Number(options.minimumFractionDigits ?? 0);
        const max = Number(options.maximumFractionDigits ?? Math.max(min, 3));
        if (!Number.isInteger(min) || !Number.isInteger(max) || min < 0 || max < min || max > 20)
            throw RangeError("Invalid fraction digits");
        const useGrouping = options.useGrouping !== false;
        this.resolvedOptions = () => ({locale, style:"decimal", useGrouping,
            minimumFractionDigits:min, maximumFractionDigits:max});
        this.format = (value) => {
            let text;
            if (typeof value === "bigint") text = String(value);
            else {
                value = Number(value);
                if (Number.isNaN(value)) return "NaN";
                if (!Number.isFinite(value)) return value < 0 ? "-\u221e" : "\u221e";
                // Round decimal strings, including negative ties, before
                // applying locale separators. Avoid converting BigInt to Number.
                const [mantissa, exponent] = String(Math.abs(value)).split("e");
                const [whole, fraction = ""] = mantissa.split(".");
                const digits = whole + fraction;
                const keep = whole.length + Number(exponent ?? 0) + max;
                let rounded = keep < 0 ? "0" : digits.slice(0, keep).padEnd(keep,"0") || "0";
                if (digits[keep] >= "5") rounded = String(BigInt(rounded) + 1n);
                rounded = rounded.padStart(max+1,"0");
                text = max ? rounded.slice(0,-max) + "." + rounded.slice(-max) : rounded;
                if (value < 0 || Object.is(value, -0)) text = "-" + text;
            }
            const [integer, raw = ""] = text.split(".");
            const decimal = raw.replace(/0+$/, "").padEnd(min, "0");
            return output(native(1, locale, integer + (decimal ? "." + decimal : ""), decimal.length, useGrouping));
        };
    }
    function DateTimeFormat(locales, options = {}) {
        if (!new.target) return new DateTimeFormat(locales, options);
        const locale = choose(locales), utc = options.timeZone === "UTC";
        if (options.dateStyle !== undefined || options.timeStyle !== undefined) {
            if (options.timeZone !== undefined && !utc) throw RangeError("Only local time and UTC are available");
            if (Object.keys(options).some(key => !["timeZone","localeMatcher","dateStyle","timeStyle"].includes(key)))
                throw TypeError("Do not mix date and time styles with individual fields");
            const styles = ["full","long","medium","short"];
            function style(name) {
                if (name === undefined) return -1;
                const id = styles.indexOf(name);
                if (id < 0) throw RangeError("Invalid date or time style");
                return id;
            }
            const date = style(options.dateStyle), time = style(options.timeStyle);
            this.resolvedOptions = () => ({locale, ...(utc && {timeZone:"UTC"}),
                ...(date >= 0 && {dateStyle:styles[date]}), ...(time >= 0 && {timeStyle:styles[time]})});
            this.format = (value = Date.now()) => {
                const ms = +new Date(Number(value));
                if (!Number.isFinite(ms)) throw RangeError("Invalid time value");
                return output(native(4, locale, ms, date, time, utc));
            };
            return;
        }
        if (options.timeZone !== undefined && !utc) throw RangeError("Only local time and UTC are available");
        const selected = {};
        const digits = {numeric:1, "2-digit":2}, names = {short:3, long:4, narrow:5};
        const hour = options.hour12 !== undefined ? (options.hour12 ? "h" : "H")
            : {h11:"K", h12:"h", h23:"H", h24:"k"}[options.hourCycle] ?? "j";
        if (options.hourCycle != null && !["h11","h12","h23","h24"].includes(options.hourCycle))
            throw RangeError("Invalid hour cycle");
        let fields = "";
        for (const [key, letter, widths] of [
            ["weekday","E",names], ["era","G",names], ["year","y",digits],
            ["month","M",{...digits,...names}], ["day","d",digits],
            ["hour",hour,digits], ["minute","m",digits], ["second","s",digits]
        ]) {
            if (options[key] === undefined) continue;
            const value = String(options[key]);
            if (!Object.hasOwn(widths, value)) throw RangeError("Invalid date field " + key);
            selected[key] = value;
            fields += letter.repeat(widths[value]);
        }
        if (options.fractionalSecondDigits !== undefined) {
            const digits = Number(options.fractionalSecondDigits);
            if (!Number.isInteger(digits) || digits < 1 || digits > 3) throw RangeError("Invalid fractional seconds");
            fields += "S".repeat(digits);
            selected.fractionalSecondDigits = digits;
        }
        if (!fields || fields === "yMd") {
            Object.assign(selected,{year:"numeric",month:"numeric",day:"numeric"});
            fields = "yMd";
        }
        if (options.timeZoneName !== undefined) {
            const zone = {short:"z",long:"zzzz",shortOffset:"O",longOffset:"OOOO",shortGeneric:"v",longGeneric:"vvvv"};
            if (!Object.hasOwn(zone, options.timeZoneName)) throw RangeError("Invalid time zone name");
            fields += zone[options.timeZoneName];
            selected.timeZoneName = options.timeZoneName;
        }
        if (selected.hour) {
            if (options.hour12 !== undefined) selected.hour12 = !!options.hour12;
            else if (options.hourCycle) selected.hourCycle = options.hourCycle;
        }
        // Numeric dates retain the small Windows NLS path. For custom field
        // lists ask the system ICU library once for this locale's field order.
        const pattern = fields === "yMd" ? null : output(native(6, locale, fields));
        this.resolvedOptions = () => ({locale, ...selected, ...(utc && {timeZone:"UTC"})});
        this.format = (value = Date.now()) => {
            const date = new Date(Number(value));
            if (!Number.isFinite(+date)) throw RangeError("Invalid time value");
            if (pattern) return output(native(7, locale, +date, pattern, utc));
            const packed = utc
                ? date.getUTCFullYear()*10000 + (date.getUTCMonth()+1)*100 + date.getUTCDate()
                : date.getFullYear()*10000 + (date.getMonth()+1)*100 + date.getDate();
            return output(native(2, locale, packed));
        };
    }
    const relativeUnits = ["year","quarter","month","week","day","hour","minute","second"];
    class RelativeTimeFormat {
        constructor(locales, options = {}) {
            const locale = choose(locales);
            const style = options.style ?? "long", numeric = options.numeric ?? "always";
            const width = ["long","short","narrow"].indexOf(style);
            if (width < 0 || !["always","auto"].includes(numeric)) throw RangeError("Invalid relative time options");
            this.resolvedOptions = () => ({locale, style, numeric});
            this.format = (value, unit) => {
                const code = relativeUnits.indexOf(String(unit).replace(/s$/, ""));
                const amount = Number(value);
                if (code < 0 || !Number.isFinite(amount)) throw RangeError("Invalid relative time");
                return output(native(5, locale, amount, code, width, numeric === "auto"));
            };
        }
    }
    class DisplayNames {
        constructor(locales, options) {
            if (options?.type !== "language") throw RangeError("Only language names are available");
            const locale = choose(locales), fallback = options.fallback ?? "code";
            if (!/^en(-|$)/i.test(locale) && locale !== choose())
                throw RangeError("Language names use English or the Windows display language");
            this.resolvedOptions = () => ({locale, type:"language", fallback});
            this.of = tag => native(3, locale, String(tag)) ?? (fallback === "code" ? String(tag) : undefined);
        }
    }
    return { NumberFormat, DateTimeFormat, RelativeTimeFormat, DisplayNames };
}))intl"
