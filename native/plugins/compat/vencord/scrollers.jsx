// SPDX-License-Identifier: Apache-2.0
import * as React from "react";

// The same CSS module works on a plugin's own div and the forwarded
// components. The renderer measures and clips these in the current dialog.
export const scrollClasses = Object.freeze({
    scrollerBase: "bp-scrollerBase", thin: "bp-thin", auto: "bp-scrollAuto",
    none: "bp-scrollNone", fade: "bp-scrollFade", scrollbarGutterStable: "bp-scrollbarGutterStable"
});

function scroller(variant) {
    return React.forwardRef(function Scroller({
        children, className, onScroll, fade, scrollbarGutter, orientation,
        style, paddingFix, ...props
    }, ref) {
        const element = React.useRef(null);
        const last = React.useRef(-Infinity);
        const horizontal = orientation === "horizontal";
        React.useImperativeHandle(ref, () => {
            const node = element.current;
            function scrollTo(options) {
                const to = typeof options === "number" ? options : options?.to;
                if (typeof to === "number") {
                    if (horizontal) node.scrollLeft = to;
                    else node.scrollTop = to;
                } else if (options) node.scrollTo(options);
                options?.callback?.();
            }
            return {
                getScrollerNode: () => node,
                getScrollerState: () => ({
                    scrollTop: node.scrollTop, scrollLeft: node.scrollLeft,
                    scrollHeight: node.scrollHeight, scrollWidth: node.scrollWidth,
                    offsetHeight: node.offsetHeight, offsetWidth: node.offsetWidth
                }),
                isScrolling: () => Date.now() - last.current < 150,
                isScrolledToTop: () => (horizontal ? node.scrollLeft : node.scrollTop) <= 0,
                isScrolledToBottom: () => horizontal
                    ? node.scrollLeft + node.clientWidth >= node.scrollWidth - 1
                    : node.scrollTop + node.clientHeight >= node.scrollHeight - 1,
                scrollTo,
                scrollToTop: options => scrollTo({ ...options, to: 0 }),
                scrollToBottom: options => scrollTo({ ...options, to: horizontal ? node.scrollWidth : node.scrollHeight }),
                scrollIntoViewNode: ({ node: target, callback }) => {
                    if (target && node.contains(target)) {
                        target.scrollIntoView({ block: "nearest", container: "nearest" });
                        callback?.();
                    }
                }
            };
        }, [horizontal]);
        const classes = [scrollClasses.scrollerBase, variant, fade && scrollClasses.fade,
            (paddingFix || scrollbarGutter === "stable") && scrollClasses.scrollbarGutterStable, className];
        return <div {...props} ref={element} className={classes.filter(Boolean).join(" ")}
            style={horizontal ? { overflow: "auto hidden", ...style } : style}
            onScroll={event => { last.current = Date.now(); onScroll?.(event); }}>
            {children}
        </div>;
    });
}

export const ScrollerThin = scroller(scrollClasses.thin);
export const ScrollerAuto = scroller(scrollClasses.auto);
export const ScrollerNone = scroller(scrollClasses.none);
export function scrollerBindings() {
    return { ScrollerAuto, ScrollerThin, ScrollerNone };
}
