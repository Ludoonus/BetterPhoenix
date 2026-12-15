// SPDX-License-Identifier: Apache-2.0
import * as React from "react";
import { mountVoiceSurface } from "./native-surfaces";

// These are roles of the shared local tree. They never represent native
// Discord text, window handles, or permission to navigate the user's client.
const status = Object.freeze({ rtcConnectionStatus: "bp-rtcConnectionStatus", ping: "bp-ping" });
const classes = Object.freeze({ connection: "bp-connection", inner: "bp-inner", channel: "bp-channel" });
const router = {
    createHref(to) {
        const href = typeof to === "string" ? to : to?.hash;
        return typeof href === "string" && /^#[\w-]{1,128}$/.test(href) ? href : undefined;
    },
    follow(event, href) {
        if (!href || event.defaultPrevented || event.button > 0 || event.ctrlKey || event.metaKey ||
            event.altKey || event.shiftKey) return;
        const target = document.getElementById(href.slice(1));
        if (!target || typeof target.focus !== "function") return;
        event.preventDefault?.();
        target.focus();
    }
};
const Link = React.forwardRef(function Link({ to, href, onClick, children, ...props }, ref) {
    const local = router.createHref(to ?? href);
    function activate(event) {
        onClick?.(event);
        if (!event.defaultPrevented) router.follow(event, local);
    }
    return <a {...props} ref={ref} href={local} onClick={local || onClick ? activate : undefined}>{children}</a>;
});
Link.displayName = "Link";

function textMenu(event) {
    const text = event.currentTarget?.textContent?.trim();
    if (!text || event.defaultPrevented) return;
    const menu = globalThis.BdApi.ContextMenu;
    menu.open(event, menu.buildMenu([{
        id: "copy-text", label: "Copy text",
        action: () => globalThis.BetterPhoenixUI.copy(text)
    }]));
}

// Phoenix already draws the connection icon and label. Leave their native
// slots empty and render the nodes contributed by the registered patches.
const NativeSlot = () => null;
function statusLink() {
    return (
        <div className={classes.connection}>
            <div className={classes.inner}>
                <Link className={classes.channel} onContextMenu={textMenu}>
                    <NativeSlot key="icon" />
                    <div className={status.rtcConnectionStatus}><NativeSlot key="label" /></div>
                </Link>
            </div>
        </div>
    );
}
export function statusSurfaces() {
    let detach;
    function clear() {
        const previous = detach;
        detach = undefined;
        previous?.();
    }
    return {
        modules: [["routing", { Link }], ["rtc-status", status], ["voice-panel", classes]],
        change(target, key, installed) {
            if (target !== Link || key !== "render") return;
            if (installed) detach ??= mountVoiceSurface(statusLink);
            else clear();
        },
        clear
    };
}
