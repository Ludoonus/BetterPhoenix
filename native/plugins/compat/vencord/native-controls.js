// SPDX-License-Identifier: Apache-2.0
// The two loaders use the same input and component identities. This module
// has no plugin entry point, store lookup, listener or window of its own.
import React from "react";
import { Components } from "./bd-components";
import { Checkbox, SearchableSelect, Select, TabBar, TextArea, TextInput } from "./inputs";
import { ColorPicker } from "./bd-settings";
import { formComponents } from "./settings-forms";
import { useStateFromStores } from "./hooks";

export function Clickable({ tag = "div", disabled, onClick, ...props }) {
    return React.createElement(tag, {
        role: "button", tabIndex: disabled ? -1 : 0, ...props,
        disabled: !!disabled, onClick: disabled ? undefined : onClick
    });
}

export const Anchor = React.forwardRef(function Anchor({ href, disabled, onClick, children, ...props }, ref) {
    const address = typeof href === "string" && /^https:\/\/[^\s\\/@?#]+(?:[/?#][^\s\\]*)?$/i.test(href) ? href : undefined;
    function activate(event) {
        if (disabled) return;
        onClick?.(event);
        if (!address || event.defaultPrevented || event.button > 0 || event.ctrlKey || event.metaKey || event.altKey || event.shiftKey) return;
        event.preventDefault?.();
        globalThis.BetterPhoenixUI.open(address);
    }
    return React.createElement("a", {
        ...props, ref, href:address, role:"link", "aria-disabled":disabled || undefined,
        tabIndex: disabled ? -1 : props.tabIndex ?? 0,
        onClick: !disabled && (address || onClick) ? activate : undefined
    }, children);
});

export function nativeControls() {
    const { Button, Flex, Text, Tooltip, Spinner } = Components;
    return { Button, Flex, Text, Clickable, Anchor, Tooltip, Spinner, Slider:formComponents.Slider,
        ColorPicker, Checkbox, SearchableSelect, Select, TabBar, TextArea, TextInput, useStateFromStores };
}
