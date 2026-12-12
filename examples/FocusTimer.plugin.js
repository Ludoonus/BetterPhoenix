/**
 * @name FocusTimer
 * @author BetterPhoenix
 * @version 1.0.0
 * @description Start a 25-minute timer and keep the deadline across plugin reloads.
 */
// SPDX-License-Identifier: Apache-2.0
const { React, ReactDOM, DOM, UI, Hooks, Data } = new BdApi("FocusTimer");
const h = React.createElement;
const duration = 25 * 60 * 1000;

function Timer() {
    const deadline = Hooks.useData("deadline");
    React.useEffect(() => {
        if (!deadline) return;
        const timeout = setTimeout(() => {
            Data.delete("deadline");
            UI.showToast("Focus timer finished. Time for a break!");
        }, Math.max(0, deadline - Date.now()));
        return () => clearTimeout(timeout);
    }, [deadline]);

    const toggle = () => {
        if (deadline) Data.delete("deadline");
        else Data.save("deadline", Date.now() + duration);
    };
    const end = new Date(deadline);
    const clock = [end.getHours(), end.getMinutes()].map(n => String(n).padStart(2, "0")).join(":");
    return h(React.Fragment, null,
        h("button", {className:"focus-button", onClick:toggle},
            deadline ? "Cancel focus timer" : "Focus for 25 minutes"),
        deadline ? h("div", {className:"focus-until"}, "Ends at " + clock) : null);
}

module.exports = class FocusTimer {
    start() {
        DOM.addStyle(".focus-button{height:36px;background:#214b43;color:#ffffff}" +
            ".focus-until{height:22px;background:#152e29;color:#b9ede0}");
        this.node = document.createElement("div");
        document.body.appendChild(this.node);
        this.root = ReactDOM.createRoot(this.node);
        this.root.render(h(Timer));
    }

    stop() {
        this.root?.unmount();
        this.node?.remove();
        DOM.removeStyle();
    }
};
