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
        if ((options.timeZone && !utc) || Object.keys(options).some(key =>
            !["timeZone","localeMatcher","year","month","day"].includes(key) ||
            (["year","month","day"].includes(key) && options[key] !== "numeric")))
            throw RangeError("Only numeric calendar dates are available");
        this.resolvedOptions = () => ({locale, year:"numeric", month:"numeric", day:"numeric", ...(utc && {timeZone:"UTC"})});
        this.format = (value = Date.now()) => {
            const date = new Date(Number(value));
            if (!Number.isFinite(+date)) throw RangeError("Invalid time value");
            const packed = utc
                ? date.getUTCFullYear()*10000 + (date.getUTCMonth()+1)*100 + date.getUTCDate()
                : date.getFullYear()*10000 + (date.getMonth()+1)*100 + date.getDate();
            return output(native(2, locale, packed));
        };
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
    return { NumberFormat, DateTimeFormat, DisplayNames };
}))intl"
