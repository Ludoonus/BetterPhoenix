// SPDX-License-Identifier: Apache-2.0
import React, { useEffect, useState } from "react";
import { commit } from "./renderer";

// https://docs.discord.com/developers/reference#timestamp-styles
const styles = {
    t: { timeStyle: "short" }, T: { timeStyle: "medium" },
    d: { dateStyle: "short" }, D: { dateStyle: "long" },
    s: { dateStyle: "short", timeStyle: "short" }, S: { dateStyle: "short", timeStyle: "medium" },
    f: { dateStyle: "long", timeStyle: "short" }, F: { dateStyle: "full", timeStyle: "short" }
};
const formats = new Map();
function absolute(ms, code) {
    if (!formats.has(code)) formats.set(code, new Intl.DateTimeFormat(undefined, styles[code]));
    return formats.get(code).format(ms);
}

const units = [
    [31536000, "year"], [2592000, "month"], [604800, "week"],
    [86400, "day"], [3600, "hour"], [60, "minute"], [1, "second"]
];
let relative;
function describe(ms) {
    const seconds = (ms - Date.now()) / 1000;
    const magnitude = Math.abs(seconds);
    const [size, unit] = units.find(([n]) => magnitude >= n) ?? units.at(-1);
    const rounded = Math.round(magnitude / size);
    const amount = Math.sign(seconds) * rounded;
    const untilRounding = seconds > 0 ? magnitude - (rounded - 0.5) * size : (rounded + 0.5) * size - magnitude;
    const untilUnit = seconds > 0 && size > 1 ? magnitude - size : Infinity;
    relative ??= new Intl.RelativeTimeFormat();
    return {
        label: relative.format(amount, unit),
        next: Date.now() + Math.max(1000, Math.min(untilRounding, untilUnit, 3600) * 1000 + 25)
    };
}

// A worker has at most one timer for relative labels. Static text, absolute
// timestamps and unmounted dialogs never keep a clock running.
const listeners = new Set();
let timer;
function schedule() {
    if (timer !== undefined) clearTimeout(timer);
    timer = undefined;
    if (!listeners.size) return;
    let next = Infinity;
    for (const item of listeners) next = Math.min(next, item.next);
    timer = setTimeout(() => {
        timer = undefined;
        const now = Date.now();
        commit(() => {
            for (const item of listeners) {
                if (item.next > now) continue;
                const value = describe(item.ms);
                item.next = value.next;
                item.set(value.label);
            }
        });
        schedule();
    }, Math.max(1, Math.ceil(next - Date.now())));
}

function Relative({ ms }) {
    const [label, set] = useState(() => describe(ms).label);
    useEffect(() => {
        const first = describe(ms);
        set(first.label);
        const item = { ms, set, next: first.next };
        listeners.add(item);
        schedule();
        return () => { listeners.delete(item); schedule(); };
    }, [ms]);
    return label;
}

function timestamp(raw, seconds, style, key) {
    const ms = Number(seconds) * 1000;
    if (!Number.isFinite(ms) || ms < -62135596800000 || ms > 253402300799000) return raw;
    try {
        const full = absolute(ms, "F");
        return <time key={key} dateTime={new Date(ms).toISOString()} title={full}
            className="timestamp" style={{ display: "inline-block", borderRadius: "3px",
                backgroundColor: "var(--background-modifier-accent, #404047)", padding: "0 2px" }}>
            {style === "R" ? <Relative ms={ms} /> : absolute(ms, style || "f")}
        </time>;
    } catch { return raw; }
}

// Keep unsupported markup literal. In particular, a reference to a user or
// channel cannot be resolved from any local plugin state.
export function parse(value) {
    const text = String(value ?? "");
    if (!text || text.length > 32768) return [text];
    const result = [];
    let from = 0;
    const tokens = /\\([\\`<>])|(`{1,3})([^`]{1,4096})\2|<t:(-?\d{1,12})(?::([tTdDsSfFR]))?>/g;
    for (const match of text.matchAll(tokens)) {
        if (result.length >= 256) break;
        const [raw, escaped, ticks, code, seconds, style] = match;
        if (match.index > from) result.push(text.slice(from, match.index));
        if (escaped) result.push(escaped);
        else if (ticks) result.push(<code key={match.index} style={{ fontFamily: "monospace" }}>{code}</code>);
        else result.push(timestamp(raw, seconds, style, match.index));
        from = match.index + raw.length;
    }
    if (from < text.length) result.push(text.slice(from));
    return result;
}
