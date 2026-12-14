// SPDX-License-Identifier: Apache-2.0
// Each worker owns one document. Only its active native text field can
// contribute a range. Never obtain text from the client or the clipboard.
R"selection(
    let nativeRange;
    const activeRange = () => {
        const node = nativeRange?.node;
        if (node && (node !== document.activeElement || !node.isConnected ||
                     !document.bpDialog?.contains(node))) nativeRange = undefined;
        return nativeRange;
    };
    const selection = {
        get anchorNode() { return activeRange()?.node ?? null; },
        get focusNode() { return this.anchorNode; },
        get anchorOffset() { return activeRange()?.start ?? 0; },
        get focusOffset() { return activeRange()?.end ?? 0; },
        get isCollapsed() { return !activeRange()?.text; },
        get rangeCount() { return activeRange() ? 1 : 0; },
        get type() { return !this.rangeCount ? "None" : this.isCollapsed ? "Caret" : "Range"; },
        toString() { return activeRange()?.text ?? ""; }
    };
    document.getSelection = window.getSelection = globalThis.getSelection = () => selection;
    document.bpFieldSelection = (node, start, text) => {
        const previous = nativeRange;
        if (!node) {
            if (!previous) return false;
            nativeRange = undefined;
        } else {
            if (previous?.node === node && previous.start === start && previous.text === text) return false;
            nativeRange = { node, start, end: start + text.length, text };
        }
        if (document.listeners?.selectionchange?.length || document.onselectionchange) {
            const emit = () => document.dispatchEvent(new Event("selectionchange"));
            if (document.commitSelection) document.commitSelection(emit);
            else emit();
        }
        return true;
    };
)selection"
