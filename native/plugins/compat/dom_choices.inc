// SPDX-License-Identifier: Apache-2.0
// The option nodes remain ordinary plugin DOM. Only the selected label is
// measured as part of the collapsed control, regardless of the list size.
R"FORMELEMENT(
    const choiceLists=new WeakMap(), selections=new WeakMap(), selectedLists=new WeakMap();
    const optionSelection=new WeakMap();
    function ownerSelect(option) {
        const parent=option.parentNode;
        const owner=parent?.tagName==="OPTGROUP" ? parent.parentNode : parent;
        return owner?.tagName==="SELECT" ? owner : null;
    }
    function optionsFor(node) {
        if (!choiceLists.has(node)) choiceLists.set(node,liveElements(node,
            item=>item.tagName==="OPTION" && ownerSelect(item)===node));
        return choiceLists.get(node);
    }
    function choices(node) {
        const list=[...optionsFor(node)];
        const saved=selections.get(node);
        const many=!!(node.props?.multiple ?? node.multiple);
        if (saved && (node.props?.value==null || saved.value===node.props.value)) {
            const selected=list.filter(item=>saved.has(item));
            if (selected.length || !saved.size) return many ? selected : selected.slice(-1);
            // A removed option must not keep the control unselected.
            selections.delete(node);
        }
        const initial=node.props?.value ?? node.props?.defaultValue;
        if (initial!=null) {
            const values=new Set((Array.isArray(initial) ? initial : [initial]).map(String));
            const selected=list.filter(item=>values.has(item.value));
            return many ? selected : selected.slice(0,1);
        }
        const selected=list.filter(item=>item.props?.selected ?? optionSelection.get(item) ?? item.defaultSelected);
        if (many) return selected;
        if (selected.length) return selected.slice(-1);
        if (Number(node.size)>1) return [];
        const first=list.find(item=>!item.disabled && !item.props?.disabled && !item.parentNode?.disabled);
        return first ? [first] : [];
    }
    function choose(node,items) {
        // A controlled React update supersedes the most recent local input.
        const saved=new Set(items);
        saved.value=node.props?.value;
        selections.set(node,saved);
        ++collectionVersion;
    }
    function optionField(option,key,value) {
        Object.defineProperty(option,key,{configurable:true,enumerable:true,writable:true,value:String(value)});
    }
    class HTMLOptionElement extends HTMLElement {
        get text() { return this.textContent.replace(/[\t\n\f\r ]+/g," ").trim(); }
        set text(value) { this.textContent=String(value); }
        get value() { return String(this.props?.value ?? this.text); }
        set value(value) { optionField(this,"value",value); }
        get label() { return String(this.props?.label || this.text); }
        set label(value) { optionField(this,"label",value); }
        get index() {
            const owner=ownerSelect(this);
            return owner ? [...owner.options].indexOf(this) : 0;
        }
        get selected() {
            const owner=ownerSelect(this);
            return owner ? choices(owner).includes(this) : (optionSelection.get(this) ?? !!this.defaultSelected);
        }
        set selected(on) {
            const owner=ownerSelect(this);
            optionSelection.set(this,!!on);
            if (!owner) return;
            const rest=choices(owner).filter(item=>item!==this);
            choose(owner,on ? ((owner.props?.multiple ?? owner.multiple) ? [...rest,this] : [this]) : rest);
        }
        setAttribute(name,value) {
            if (name!=="selected") return super.setAttribute(name,value);
            this.defaultSelected=true;
            this.selected=true;
        }
        removeAttribute(name) {
            if (name!=="selected") return super.removeAttribute(name);
            this.defaultSelected=false;
            this.selected=false;
        }
        getAttribute(name) {
            return name==="selected" ? (this.defaultSelected ? "" : null) : super.getAttribute(name);
        }
    }
    class HTMLSelectElement extends HTMLElement {
        get options() { return optionsFor(this); }
        get length() { return this.options.length; }
        get type() { return (this.props?.multiple ?? this.multiple) ? "select-multiple" : "select-one"; }
        get selectedOptions() {
            if (!selectedLists.has(this)) selectedLists.set(this,collectionView(()=>choices(this)));
            return selectedLists.get(this);
        }
        get selectedIndex() { return choices(this)[0]?.index ?? -1; }
        set selectedIndex(value) {
            const item=this.options[Number(value)|0];
            choose(this,item ? [item] : []);
        }
        get value() { return choices(this)[0]?.value ?? ""; }
        set value(value) {
            const text=String(value), item=[...this.options].find(entry=>entry.value===text);
            choose(this,item ? [item] : []);
        }
        item(index) { return this.options.item(index); }
        namedItem(name) { return this.options.namedItem(name); }
        add(option,before=null) {
            if (!["OPTION","OPTGROUP"].includes(option?.tagName)) throw TypeError("Expected an option or group");
            const next=typeof before==="number" ? this.item(before) : before;
            if (next && !this.contains(next)) throw Error("Missing option");
            (next?.parentNode ?? this).insertBefore(option,next);
        }
        remove(index) {
            if (!arguments.length) super.remove();
            else this.item(index)?.remove();
        }
    }
    class HTMLOptGroupElement extends HTMLElement {}
    function Option(text, value, defaultSelected=false, selected=false) {
        if (!new.target) throw TypeError("Use new Option()");
        const item=document.createElement("option");
        if (text!==undefined) item.text=text;
        if (value!==undefined) item.value=value;
        item.defaultSelected=!!defaultSelected;
        optionSelection.set(item,!!selected);
        return item;
    }
    Option.prototype=HTMLOptionElement.prototype;
)FORMELEMENT"
