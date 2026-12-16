// SPDX-License-Identifier: Apache-2.0
// Each worker owns one document. Only its active native text field can
// contribute a range. Never obtain text from the client or the clipboard.
R"selection(
    const setNativeRange=document.bpSetFieldRange;
    delete document.bpSetFieldRange;
    // Expose a programmatic change synchronously. Dispatch DOM events on
    // the queued input frame, coalescing intermediate requests as usual.
    let nativeRange, announcedRange;
    function fieldRange(node) {
        const current=activeRange();
        return current?.node===node ? current : undefined;
    }
    function setRange(node,start,end,direction) {
        const current=fieldRange(node);
        if (!current?.id || !setNativeRange) return;
        direction=direction==="backward" || direction==="forward" ? direction : "none";
        const a=Number(start)>>>0, b=Number(end)>>>0;
        if (fieldRange(node)!==current) return;
        const result=setNativeRange(current.id,a,b,direction==="backward");
        if (!result) return;
        const [index,text]=result;
        nativeRange={node,id:current.id,start:index,end:index+text.length,text,direction};
    }
    const activeRange = () => {
        const node = nativeRange?.node;
        if (node && (node !== document.activeElement || !node.isConnected ||
                     !document.bpDialog?.contains(node))) nativeRange=announcedRange=undefined;
        return nativeRange;
    };
    const selection = {
        get anchorNode() { return activeRange()?.node ?? null; },
        get focusNode() { return this.anchorNode; },
        get anchorOffset() {
            const r=activeRange();
            return r?.direction==="backward" ? r.end : r?.start ?? 0;
        },
        get focusOffset() {
            const r=activeRange();
            return r?.direction==="backward" ? r.start : r?.end ?? 0;
        },
        get isCollapsed() { return !activeRange()?.text; },
        get rangeCount() { return activeRange() ? 1 : 0; },
        get type() { return !this.rangeCount ? "None" : this.isCollapsed ? "Caret" : "Range"; },
        toString() { return activeRange()?.text ?? ""; }
    };
    document.getSelection = window.getSelection = globalThis.getSelection = () => selection;
    document.bpFieldSelection = (node, start, text, id) => {
        const previous=announcedRange;
        if (!node) {
            nativeRange=announcedRange=undefined;
            if (!previous) return false;
        } else {
            const matches=r=>r?.node===node && r.id===id && r.start===start && r.text===text;
            const direction=matches(nativeRange) ? nativeRange.direction : "none";
            nativeRange=announcedRange={ node, id, start, end:start+text.length, text, direction };
            if (matches(previous) && previous.direction===direction) return false;
        }
        if (document.listeners?.selectionchange?.length || document.onselectionchange) {
            const emit = () => document.dispatchEvent(new Event("selectionchange"));
            if (document.commitSelection) document.commitSelection(emit);
            else emit();
        }
        return true;
    };
)selection"
