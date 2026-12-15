// SPDX-License-Identifier: Apache-2.0
import React from "react";

const badgeStyles = {
    HEADER_BAR_BADGE_BOTTOM: "bp-header-badge-bottom",
    HEADER_BAR_BADGE_TOP: "bp-header-badge-top"
};

// Keep the title-bar icon as a normal toolbar control. Plugins supply
// the glyph, label, selected state, click handler and optional badge.
export const HeaderBarIcon = React.forwardRef(function HeaderBarIcon({
    icon: Icon, tooltip, selected, className, iconClassName, onClick, onContextMenu,
    disabled, children, badge, badgePosition = "bottom", ...other
}, ref) {
    const label = other["aria-label"] ?? (typeof tooltip === "string" ? tooltip : undefined);
    const placement = { position:"bottom", ...other.tooltipPosition && { position: other.tooltipPosition } };
    return <button ref={ref} className={["bp-header-icon", className].filter(Boolean).join(" ")}
        aria-label={label} aria-pressed={selected} title={typeof tooltip === "string" ? tooltip : undefined}
        data-tooltip-position={placement.position} onClick={onClick} onContextMenu={onContextMenu}
        disabled={disabled} style={{display:"flex",justifyContent:"center",alignItems:"center",
            width:24,height:24,padding:0,borderRadius:5,backgroundColor:selected ? "var(--background-modifier-selected)" : "transparent"}}>
        {Icon ? <Icon className={iconClassName} width={18} height={18} /> : children}
        {badge && <span className={[badgePosition === "top" ? badgeStyles.HEADER_BAR_BADGE_TOP :
            badgeStyles.HEADER_BAR_BADGE_BOTTOM, "bp-header-badge"].join(" ")}
            style={{position:"absolute",right:0,[badgePosition==="top" ? "top" : "bottom"]:0}}>{badge}</span>}
    </button>;
});

function Body({ render, close }) {
    return render({ closePopout: close });
}

// Mount the original React menu inside a separate native popup. Its hooks
// belong to that popup. Never run its render function during event dispatch.
export function Popout({ children, renderPopout, shouldShow, onRequestClose,
    targetElementRef, position = "bottom", align = "left" }) {
    const [visible, update] = React.useState(false);
    const open = shouldShow ?? visible;
    const anchorRef = React.useRef(null);
    const close = () => { update(false); onRequestClose?.(); };
    React.useLayoutEffect(() => {
        if (!open) return;
        const host = globalThis.VencordHost;
        const target = targetElementRef?.current ?? anchorRef.current;
        const owner = {};
        host.openContextMenu(null, () => <Body render={renderPopout} close={close} />, {
            owner, target, position, align, onRequestClose: close
        });
        return () => host.cancelOwnedMenu(owner);
    }, [open]);
    return children({ ref: anchorRef, onClick: () => update(value => !value) }, { isShown: open });
}
Popout.Animation = Object.freeze({ NONE: 0 });
