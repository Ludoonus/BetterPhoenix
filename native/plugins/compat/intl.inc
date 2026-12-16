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
    let zones;
    function supportedValuesOf(key) {
        if (key !== "timeZone") throw RangeError("Only timeZone enumeration is available");
        zones ??= Array.from(new Set(output(native(8, "")).split("\n"))).sort();
        return zones.slice();
    }
    function timeZone(value) {
        if (value === undefined) return undefined;
        const raw=String(value);
        if (raw.length>=128 || !/^[A-Za-z0-9_+\/-]+$/.test(raw)) throw RangeError("Invalid time zone");
        if (/^(?:Etc\/)?(?:UTC|GMT)$/i.test(raw)) return "UTC";
        let zone=native(8, "", raw);
        if (!zone) {
            const lower=raw.toLowerCase();
            zone=supportedValuesOf("timeZone").find(unit=>unit.toLowerCase()===lower);
        }
        if (!zone) throw RangeError("Invalid time zone");
        return zone;
    }
    function resolvedZone(zone) {
        const name=zone ?? native(8, "", undefined);
        return name ? {timeZone:name} : {};
    }
    function DateTimeFormat(locales, options = {}) {
        if (!new.target) return new DateTimeFormat(locales, options);
        const locale = choose(locales), zone = timeZone(options.timeZone), utc = zone === "UTC";
        if (options.dateStyle !== undefined || options.timeStyle !== undefined) {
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
            this.resolvedOptions = () => ({locale, ...resolvedZone(zone),
                ...(date >= 0 && {dateStyle:styles[date]}), ...(time >= 0 && {timeStyle:styles[time]})});
            const render = (value = Date.now(), parts) => {
                const ms = +new Date(Number(value));
                if (!Number.isFinite(ms)) throw RangeError("Invalid time value");
                return output(native(4, locale, ms, date, time, zone, parts));
            };
            this.format = value => render(value, false);
            this.formatToParts = value => render(value, true);
            return;
        }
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
            const names = {short:"z",long:"zzzz",shortOffset:"O",longOffset:"OOOO",shortGeneric:"v",longGeneric:"vvvv"};
            if (!Object.hasOwn(names, options.timeZoneName)) throw RangeError("Invalid time zone name");
            fields += names[options.timeZoneName];
            selected.timeZoneName = options.timeZoneName;
        }
        if (selected.hour) {
            if (options.hour12 !== undefined) selected.hour12 = !!options.hour12;
            else if (options.hourCycle) selected.hourCycle = options.hourCycle;
        }
        // Cache the field pattern so text and parts use the same calendar.
        const pattern = native(6, locale, fields);
        if (!pattern && (fields !== "yMd" || (zone && !utc))) output(pattern);
        this.resolvedOptions = () => ({locale, ...selected, ...resolvedZone(zone)});
        const render = (value = Date.now(), parts) => {
            const date = new Date(Number(value));
            if (!Number.isFinite(+date)) throw RangeError("Invalid time value");
            if (pattern) return output(native(7, locale, +date, pattern, zone, parts));
            if (parts) throw RangeError("Date fields unavailable");
            const packed = utc
                ? date.getUTCFullYear()*10000 + (date.getUTCMonth()+1)*100 + date.getUTCDate()
                : date.getFullYear()*10000 + (date.getMonth()+1)*100 + date.getDate();
            return output(native(2, locale, packed));
        };
        this.format = value => render(value, false);
        this.formatToParts = value => render(value, true);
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
    class PluralRules {
        constructor(locales, options = {}) {
            const locale=choose(locales);
            const type=options.type ?? "cardinal";
            if (!["cardinal","ordinal"].includes(type)) throw RangeError("Invalid plural type");
            const minimumFractionDigits=Number(options.minimumFractionDigits ?? 0);
            const maximumFractionDigits=Number(options.maximumFractionDigits ?? Math.max(minimumFractionDigits,3));
            if (!Number.isInteger(minimumFractionDigits) || !Number.isInteger(maximumFractionDigits) ||
                minimumFractionDigits<0 || maximumFractionDigits>20 || minimumFractionDigits>maximumFractionDigits)
                throw RangeError("Invalid fraction digits");
            const ordinal=type==="ordinal";
            this.select = value => {
                const n=+value;
                return Number.isFinite(n) ?
                    output(native(10,locale,ordinal,Math.abs(n),minimumFractionDigits,maximumFractionDigits)) : "other";
            };
            this.resolvedOptions = () => {
                const keys=output(native(10,locale,ordinal)).split("\n");
                const pluralCategories=["zero","one","two","few","many","other"].filter(key=>keys.includes(key));
                return {locale,type,minimumIntegerDigits:1,minimumFractionDigits,maximumFractionDigits,pluralCategories};
            };
        }
    }
    class DisplayNames {
        constructor(locales, options) {
            const type=options?.type, fallback=options?.fallback ?? "code";
            const id=["language","region","script"].indexOf(type);
            if (id<0 || !["code","none"].includes(fallback)) throw RangeError("Invalid display name options");
            const locale=choose(locales);
            this.resolvedOptions=()=>({locale,type,fallback,style:"long"});
            this.of=value=>{
                const code=String(value);
                const valid=[/^[a-z]{2,8}(?:-[a-z0-9]{1,8})*$/i,/^(?:[a-z]{2}|\d{3})$/i,/^[a-z]{4}$/i][id];
                if (code.length>84 || !valid.test(code)) throw RangeError("Invalid display name code");
                const normalized=id===1 ? code.toUpperCase() :
                    id===2 ? code[0].toUpperCase()+code.slice(1).toLowerCase() : code;
                let label=native(9,locale,normalized,id);
                if (!label && !id && (/^en(-|$)/i.test(locale) || locale===choose())) label=native(3,locale,code);
                if (label && label.toLowerCase()!==code.toLowerCase()) return label;
                return fallback==="code" ? normalized : undefined;
            };
        }
    }
    return { NumberFormat, DateTimeFormat, RelativeTimeFormat, DisplayNames, PluralRules, supportedValuesOf };
}))intl"
