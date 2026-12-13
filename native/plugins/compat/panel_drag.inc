// SPDX-License-Identifier: Apache-2.0
// Dragging stays inside a single worker and surface. No Windows clipboard,
// file drops, system drag loop or other plugin's payload is involved.
R"panel(    let gesture;
    function transfer() {
        const values=new Map();
        let access="";
        function kind(key) {
            const name=String(key).toLowerCase();
            return name==="text" ? "text/plain" : name==="url" ? "text/uri-list" : name;
        }
        const data={
            effectAllowed:"all",dropEffect:"move",files:Object.freeze([]),
            get types(){return [...values.keys()];},
            setData(key,value) {
                if (access!=="dragstart") return;
                key=kind(key);
                value=String(value);
                if (key.length>128 || value.length>8192 || (values.size>=16 && !values.has(key)))
                    throw RangeError("Drag payload is too large");
                values.set(key,value);
            },
            getData(key) { return access==="dragstart" || access==="drop" ? values.get(kind(key))??"" : ""; },
            clearData(key) {
                if (access!=="dragstart") return;
                if (key==null) values.clear(); else values.delete(kind(key));
            }
        };
        return {
            data, permit(type){access=type;},
            close(){access="";values.clear();}
        };
    }
    function dragEvent(state,hit,prop,x,y,relatedTarget=null) {
        const type=prop.slice(2).toLowerCase();
        const e={type,clientX:x,clientY:y,pageX:x,pageY:y,button:0,buttons:type==="drop"||type==="dragend"?0:1,
            target:hit.node,relatedTarget,currentTarget:null,dataTransfer:state.transfer.data,
            defaultPrevented:false,cancelBubble:false,bubbles:true,
            preventDefault(){this.defaultPrevented=true;},
            stopPropagation(){this.cancelBubble=true;},
            isDefaultPrevented(){return this.defaultPrevented;},
            isPropagationStopped(){return this.cancelBubble;}};
        state.transfer.permit(type);
        try {
            for (const node of hit.path) {
                if (node.props?.[prop] || node["on"+type] || node.listeners?.[type]?.length) {
                    e.currentTarget=node;
                    send(node,prop,e);
                    if (e.cancelBubble) break;
                }
            }
            return e.defaultPrevented;
        } finally {
            state.transfer.permit("");
            e.currentTarget=null;
        }
    }
    function finishDrag(x,y,drop) {
        const state=gesture;
        if (!state) return false;
        gesture=undefined;
        const {source,target,transfer}=state;
        try {
            try {
                if (drop && target && state.accepted && transfer.data.dropEffect!=="none" &&
                    styleRoot.contains(source.node) && styleRoot.contains(target.node))
                    dragEvent(state,target,"onDrop",x,y);
                else {
                    transfer.data.dropEffect="none";
                    if (target) dragEvent(state,target,"onDragLeave",x,y);
                }
            } finally {
                dragEvent(state,source,"onDragEnd",x,y);
            }
        } finally { transfer.close(); }
        return true;
    }
    function dragEventAt(x,y,type,id) {
        if (type==="dragstart") {
            finishDrag(x,y,false);
            const source=hits.find(h=>h.dragId===id);
            if (!source || !styleRoot.contains(source.node)) return false;
            const state={source,transfer:transfer(),accepted:false};
            try {
                if (!dragEvent(state,source,"onDragStart",x,y)) gesture=state;
            } finally { if (!gesture) state.transfer.close(); }
            return true;
        }
        const state=gesture;
        if (!state) return false;
        if (state.source.dragId!==id || !styleRoot.contains(state.source.node))
            return finishDrag(x,y,false);
        try {
            const next=dropTargets.findLast(h=>x>=h.x && x<h.x+h.w && y>=h.y && y<h.y+h.h &&
                styleRoot.contains(h.node));
            if (state.target?.node!==next?.node) {
                const old=state.target;
                state.target=next;
                state.accepted=false;
                if (old) dragEvent(state,old,"onDragLeave",x,y,next?.node);
                if (next) dragEvent(state,next,"onDragEnter",x,y,old?.node);
            }
            if (next && (type!=="drop" || x!==state.x || y!==state.y))
                state.accepted=dragEvent(state,next,"onDragOver",x,y);
            state.x=x;
            state.y=y;
            if (type==="drop") return finishDrag(x,y,true);
            return true;
        } catch (error) {
            finishDrag(x,y,false);
            throw error;
        }
    }
)panel"
