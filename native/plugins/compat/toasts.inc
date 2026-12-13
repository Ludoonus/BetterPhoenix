// SPDX-License-Identifier: Apache-2.0
// Two detached roots keep short-lived feedback independent of the worker's
// interactive panel and prevent transient text from changing its hit regions.
R"TOAST(
    const stacks = [null, null];
    function showToast(message, options = {}) {
        const text = String(message);
        const top = options.position === "top";
        const edge = Number(top);
        const type = ["info","success","warning","error"].includes(options.type) ? options.type : "default";
        const delay = Number.isFinite(options.timeout) ? Math.max(1, Math.min(60000, options.timeout)) : 3000;
        let stack = stacks[edge];
        if (!stack) {
            const root = document.createElement("div");
            root.id = "bd-toasts";
            root.baseCss = [
                "#bd-toasts{display:flex;flex-direction:column;align-items:center;gap:10px;pointer-events:none}",
                ".bd-toast{display:flex;align-items:center;width:fit-content;padding:10px;gap:5px;border-radius:12px;" +
                "font-size:16px;font-weight:500;background-color:var(--toast-bg,#21252c);color:var(--toast-fg,var(--text-default))}",
                ".bd-toast span{line-height:1.3}",
                ".bd-toast-icon{width:20px;height:20px;text-align:center}",
                ".bd-toast.toast-info{--toast-bg:#181e2b;--toast-fg:#4285e5}",
                ".bd-toast.toast-success{--toast-bg:#172622;--toast-fg:#39c272}",
                ".bd-toast.toast-warning{--toast-bg:#2c261c;--toast-fg:#fabe23}",
                ".bd-toast.toast-error{--toast-bg:#25181d;--toast-fg:#d06161}"
            ].join("\n")+"\n";
            stack = stacks[edge] = {root, items: []};
        }
        const {root, items} = stack;
        const row = document.createElement("div");
        row.className = "bd-toast toast-" + type;
        let iconRoot;
        if (typeof options.icon === "function" || options.icon?.$$typeof) {
            const box = document.createElement("div");
            box.className = "bd-toast-icon";
            if (typeof options.iconColor === "string") box.style.color = options.iconColor;
            row.append(box);
            const {React,ReactDOM} = react();
            iconRoot = ReactDOM.createRoot(box);
            try { iconRoot.render(React.createElement(options.icon, {width:20,height:20,color:"currentColor"})); }
            catch (error) { iconRoot.unmount(); throw error; }
        } else if (type !== "default" && options.icon !== false) {
            const mark = document.createElement("span");
            mark.className = "bd-toast-icon";
            mark.textContent = {info:"ⓘ", success:"✓", warning:"⚠", error:"⊗"}[type];
            row.append(mark);
        }
        const label = document.createElement("span");
        label.textContent = text;
        row.append(label);
        function remove() {
            const index = items.indexOf(remove);
            if (index < 0) return;
            items.splice(index,1);
            row.remove();
            clearTimeout(timer);
            if (!items.length) stacks[edge] = null;
            toast(undefined, top, items.length ? root : null);
            iconRoot?.unmount();
        }
        let timer;
        try {
            timer = setTimeout(remove,delay);
            root.append(row);
            toast(text, top, root);
        } catch (error) {
            clearTimeout(timer);
            row.remove();
            iconRoot?.unmount();
            throw error;
        }
        items.push(remove);
        if (items.length > 5) items[0]();
    }
)TOAST"
