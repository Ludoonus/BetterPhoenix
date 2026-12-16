// SPDX-License-Identifier: Apache-2.0
import React from "react";

// The native tooltip draws plain text. Read only children already supplied by
// the caller, without mounting a second tree or calling component functions.
function tooltipText(value) {
    let text = "", remaining = 128;
    function visit(node, depth) {
        if (--remaining < 0 || depth > 12 || text.length >= 1024) return;
        if (typeof node === "string" || typeof node === "number")
            text += String(node).slice(0, 1024 - text.length);
        else if (Array.isArray(node)) {
            for (const child of node) {
                if (remaining <= 0 || text.length >= 1024) break;
                visit(child, depth + 1);
            }
        } else if (React.isValidElement(node)) {
            if (node.type === "br") text += "\n";
            else visit(node.props.children ?? node.props.alt ?? node.props["aria-label"], depth + 1);
        }
    }
    visit(value, 0);
    return text.trim();
}

export function Tooltip({ text, children, position = "top", hide, disabled }) {
    const title = hide || disabled ? "" : tooltipText(text);
    const side = ["top","bottom","left","right"].includes(position) ? position : "top";
    const props = title ? { title, "data-tooltip-position":side } : {};
    const child = typeof children === "function" ? children(props) : children;
    if (!title || !React.isValidElement(child) || child.type === React.Fragment) return child;
    return React.cloneElement(child, props);
}

// Animation is sampled by the panel clock. Loading indicators never create
// JS timers or request additional React renders when they are idle or hidden.
const variants = Object.freeze({
    CHASING_DOTS: "chasing-dots", LOW_MOTION: "low-motion", PULSING_ELLIPSIS: "pulsing-ellipsis",
    SPINNING_CIRCLE: "spinning-circle", SPINNING_CIRCLE_SIMPLE: "spinning-circle-simple",
    WANDERING_CUBES: "wandering-cubes"
});
export function Spinner({ type = variants.WANDERING_CUBES, className, style, children, ...props }) {
    const line = type === variants.PULSING_ELLIPSIS || type === variants.LOW_MOTION;
    const squares = type === variants.WANDERING_CUBES;
    const count = line ? 3 : squares ? 4 : type === variants.CHASING_DOTS ? 6 : 8;
    const size = squares ? 7 : line ? 5 : 4;
    return <span role="status" aria-label="Loading" {...props}
        className={["bd-spinner", "bd-spinner-" + type, className].filter(Boolean).join(" ")}
        style={{ display:"inline-flex", position:"relative", width:"24px", height:"24px", ...style }}>
        {Array.from({length:count}, (_, i) => {
            const angle = 2 * Math.PI * i / count - (squares ? Math.PI * 0.75 : Math.PI / 2);
            const x = line ? i * 8 - 8 : Math.cos(angle) * 8;
            const y = line ? 0 : Math.sin(angle) * 8;
            return <span key={i} className="bd-spinner-item" style={{
                position:"absolute", width:size+"px", height:size+"px",
                left:(12 + x - size/2)+"px", top:(12 + y - size/2)+"px",
                borderRadius:squares ? "1px" : "50%", backgroundColor:"currentColor", pointerEvents:"none",
                opacity:0.4 + 0.6 * (i+1) / count,
                animation:type === variants.LOW_MOTION ? "none" :
                    "bp-loading 900ms ease-in-out " + Math.round((i/count-1)*900) + "ms infinite"
            }} />;
        })}
        {children}
    </span>;
}
Spinner.Type = variants;
