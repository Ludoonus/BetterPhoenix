// SPDX-License-Identifier: Apache-2.0
import React from "react";
import { Tooltip, Spinner } from "./feedback";
import { Modal as Dialog } from "./modals";
import ErrorBoundary from "./components-ErrorBoundary";
import { input, RadioInput, SettingItem, SettingGroup } from "./bd-settings";

const classes = (...parts) => parts.filter(Boolean).join(" ");
function names(prefix, values) {
    return Object.freeze(Object.fromEntries(values.split(" ").map(name =>
        [name, prefix + name.toLowerCase().replaceAll("_", "-")])));
}

function Button({ look = Button.Looks.FILLED, color = Button.Colors.BRAND, size = Button.Sizes.MEDIUM,
    disabled, submitting, buttonRef, children, className, style, grow = true, ...props }) {
    const clear = look !== Button.Looks.FILLED || color === Button.Colors.TRANSPARENT;
    const bg = color === Button.Colors.RED ? "var(--control-critical-primary-background-default)" :
        color === Button.Colors.GREEN ? "#248751" : color === Button.Colors.YELLOW ? "#c78116" :
        color === Button.Colors.PRIMARY ? "var(--control-secondary-background-default)" :
        color === Button.Colors.WHITE ? "#ffffff" : "var(--control-primary-background-default)";
    const height = size === Button.Sizes.TINY ? 24 : size === Button.Sizes.SMALL ? 30 :
        size === Button.Sizes.LARGE ? 44 : 36;
    return <button {...props} disabled={!!(disabled || submitting)} ref={buttonRef}
        className={classes("bd-button", look, color, size, className)}
        style={{ textAlign: "center", borderRadius: "6px", fontWeight: 600,
            color: color === Button.Colors.WHITE ? "#18191c" : "var(--text-strong)",
            background: clear ? "transparent" : bg, height: height + "px",
            ...(size === Button.Sizes.ICON ? {width: height + "px"} : grow ? {} : {width:"fit-content"}),
            opacity: disabled || submitting ? 0.5 : 1, ...style }}>
        {submitting ? "…" : children}
    </button>;
}
// Keep link buttons on the local event path. No URL is opened by the worker.
Button.Link = React.forwardRef(function Link({ onClick, disabled, children, ...props }, ref) {
    return <Button {...props} look={Button.Looks.LINK} buttonRef={ref}
        disabled={disabled || !onClick} color={Button.Colors.LINK} onClick={onClick}>{children}</Button>;
});
Button.Looks = names("bd-button-", "FILLED OUTLINED LINK BLANK");
Button.Sizes = Object.freeze({ ...names("bd-button-", "TINY SMALL MEDIUM LARGE ICON"), NONE: "" });
Button.Colors = Object.freeze({ ...names("bd-button-color-", "BRAND BLURPLE RED GREEN YELLOW PRIMARY LINK WHITE TRANSPARENT"), CUSTOM: "" });

function Flex({ direction = Flex.Direction.HORIZONTAL, align = Flex.Align.STRETCH,
    justify = Flex.Justify.START, wrap = Flex.Wrap.NO_WRAP, className, style, children, ...props }) {
    const main = { [Flex.Justify.CENTER]: "center", [Flex.Justify.END]: "flex-end",
        [Flex.Justify.BETWEEN]: "space-between", [Flex.Justify.AROUND]: "space-around" };
    return <div {...props} className={classes("bd-flex", direction, align, justify, wrap, className)}
        style={{ display: "flex", flexDirection: direction === Flex.Direction.VERTICAL ? "column" : "row",
            alignItems: align === Flex.Align.START ? "flex-start" : align === Flex.Align.END ? "flex-end" :
                align.slice("bd-flex-align-".length), justifyContent: main[justify] || "flex-start",
            flexWrap: wrap === Flex.Wrap.NO_WRAP ? "nowrap" : wrap === Flex.Wrap.WRAP ? "wrap" : "wrap-reverse", ...style }}>
        {direction === Flex.Direction.HORIZONTAL_REVERSE ? React.Children.toArray(children).reverse() : children}
    </div>;
}
Flex.Child = props => <Flex {...props} className={classes("bd-flex-child", props.className)} />;
Flex.Direction = Object.freeze({ ...names("bd-flex-", "VERTICAL HORIZONTAL"), HORIZONTAL_REVERSE: "bd-flex-reverse" });
Flex.Justify = names("bd-flex-justify-", "START END CENTER BETWEEN AROUND");
Flex.Align = names("bd-flex-align-", "START END CENTER STRETCH BASELINE");
Flex.Wrap = names("bd-flex-", "NO_WRAP WRAP WRAP_REVERSE");

function Text({ tag: Tag = "div", className, color = Text.Colors.STANDARD, size = Text.Sizes.SIZE_14,
    variant, fontScaling = 1, children, strong, style, ...props }) {
    const [token, weight] = typeof variant === "string" ? variant.split("/") : [];
    const scale = typeof fontScaling === "number" && Number.isFinite(fontScaling)
        ? Math.max(0.5, Math.min(3, fontScaling)) : 1;
    const sizes = { xs:12, sm:14, md:16, lg:20, xl:24, xxl:32 };
    const pixels = sizes[token?.split("-").at(-1)] || parseInt(size?.slice(8), 10) || 14;
    const bold = strong || weight === "bold" || weight === "semibold";
    const ink = { "bd-text-muted": "var(--interactive-icon-default)", "bd-text-error": "var(--status-danger)",
        "bd-text-brand": "var(--brand-500)", "bd-header-primary": "var(--text-strong)",
        "bd-header-secondary": "var(--interactive-icon-default)", "bd-text-link": "var(--brand-500)",
        "bd-text-yellow": "#ebc57e", "bd-text-green": "#63d99e", "bd-text-red": "var(--status-danger)",
        "bd-text-white": "#fff" };
    return <Tag {...props} data-text-variant={variant} className={classes("bd-text", color, size, className)}
        style={{ color: ink[color] ?? "var(--text-default)", fontSize: pixels * scale + "px",
            ...(bold ? { fontWeight: weight === "bold" ? 700 : 600 } : {}), ...style }}>{children}</Tag>;
}
Text.Colors = Object.freeze({ ...names("bd-text-", "MUTED ERROR BRAND LINK"), STANDARD: "bd-text-normal",
    HEADER_PRIMARY: "bd-header-primary", HEADER_SECONDARY: "bd-header-secondary", STATUS_YELLOW: "bd-text-yellow",
    STATUS_GREEN: "bd-text-green", STATUS_RED: "bd-text-red", ALWAYS_WHITE: "bd-text-white", CUSTOM: null });
Text.Sizes = Object.freeze(Object.fromEntries([10, 12, 14, 16, 20, 24, 32].map(n => ["SIZE_" + n, "bd-text-" + n])));

const keyNames = { "⌘": "Command", "⌥": "Option", "⇧": "Shift", "⌃": "Control" };
function KeyboardShortcut({ keys, className }) {
    return <kbd className={classes("bd-keyboard-shortcut", className)}
        style={{ display: "flex", alignItems: "center", gap: 4 }}>
        {keys.map((key, index) => <span key={index} className={"bd-keyboard-shortcut-" +
            (Object.hasOwn(keyNames, key) ? "symbol" : "key")}
            aria-label={Object.hasOwn(keyNames, key) ? keyNames[key] : undefined}
            style={{ padding: "2px 5px", borderRadius: 4, background: "var(--background-mod-strong)" }}>{key}</span>)}
    </kbd>;
}

const Checkbox = input("checkbox");
function Modal({ actions, checkboxProps, onCloseCallback, onClose, size, ...props }) {
    const [checked, setChecked] = React.useState(!!checkboxProps?.defaultValue);
    const [pending, setPending] = React.useState(-1);
    const [error, setError] = React.useState("");
    const lock = React.useRef(false);
    const alive = React.useRef(true);
    React.useLayoutEffect(() => {
        alive.current = true;
        return () => { alive.current = false; };
    }, []);
    React.useLayoutEffect(() => { onCloseCallback?.({ checked }); }, [checked, onCloseCallback]);
    async function run(action, index) {
        if (lock.current || action.disabled) return;
        lock.current = true;
        setPending(index);
        setError("");
        try {
            const result = await action.onClick?.();
            if (alive.current && result !== false && action.closeOnClick !== false) onClose?.();
        } catch (reason) {
            if (alive.current) setError(String(reason?.message || reason).slice(0, 160));
        } finally {
            lock.current = false;
            if (alive.current) setPending(-1);
        }
    }
    return <Dialog {...props} size={size} onClose={onClose}
        notice={error ? { message: error, type: "critical" } : props.notice}
        actionBarInput={checkboxProps && <Checkbox label={checkboxProps.note} value={checked}
            disabled={!!checkboxProps.disabled} onChange={value => {
                checkboxProps.onChange?.(value);
                setChecked(value);
            }} />}
        actions={actions?.map((action, index) => ({
            text: action.label, variant: action.color === "danger" ? "danger" :
                action.look === "link" || action.color === "default" ? "secondary" : undefined,
            disabled: action.disabled || pending >= 0, loading: index === pending,
            "aria-label": typeof action.label === "string" ? action.label : undefined,
            onClick: () => run(action, index)
        }))} />;
}

export const Components = Object.freeze({
    SettingItem, SettingGroup, Button, ErrorBoundary, Text, Flex, Tooltip, Spinner,
    ColorInput: input("color"), DropdownInput: input("dropdown"), KeybindInput: input("keybind"),
    NumberInput: input("number"), RadioInput, SearchInput: input("text"),
    SliderInput: input("slider"), SwitchInput: input("switch"), TextInput: input("text"), TextArea: input("textarea"),
    Checkbox, KeyboardShortcut, Modal, TableInput: input("table")
});
