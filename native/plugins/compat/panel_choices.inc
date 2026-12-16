// SPDX-License-Identifier: Apache-2.0
R"CHOICEMENU(
    function choiceDisabled(option) {
        return !!((option.props||option).disabled ||
            (option.parentNode?.tagName==="OPTGROUP" && (option.parentNode.props||option.parentNode).disabled));
    }
    function changeChoice(node,option,toggle=false) {
        const props=node.props||node;
        if (!node.isConnected || props.disabled || !option || choiceDisabled(option) ||
            ![...node.options].includes(option)) return true;
        if (toggle && props.multiple) option.selected=!option.selected;
        else {
            if (option.selected && !props.multiple) return true;
            node.selectedIndex=option.index;
        }
        for (const name of ["input","change"]) {
            if (!node.isConnected) break;
            if (node.props) {
                send(node,name==="input"?"onInput":"onChange",{type:name,target:node,currentTarget:node,
                    preventDefault(){},stopPropagation(){}});
            } else node.dispatchEvent(new Event(name,{bubbles:true}));
        }
        return true;
    }
    function choiceKey(node,key) {
        const direction=key==="ArrowUp" || key==="ArrowLeft" || key==="End" ? -1 : 1;
        const list=node.options;
        let n=key==="Home" ? 0 : key==="End" ? list.length-1 : node.selectedIndex+direction;
        if (n<0 && node.selectedIndex<0) n=list.length-1;
        for (;n>=0 && n<list.length;n+=direction) {
            if (!choiceDisabled(list[n])) return changeChoice(node,list[n]);
        }
        return true;
    }
    function openChoice(node,event) {
        if (node.props) {
            send(node,"onClick",event);
            if (event.defaultPrevented) return true;
        } else if (!node.dispatchEvent(new MouseEvent("click",{...event,bubbles:true,cancelable:true}))) return true;
        if (!node.isConnected || (node.props||node).disabled) return true;
        const menu=globalThis.BdApi?.ContextMenu;
        if (!menu || !node.options.length) return true;
        const selected=new Set(node.selectedOptions);
        const many=!!(node.props||node).multiple;
        const entries=[...node.options].map((item,index)=>{
            const parent=item.parentNode, group=parent.tagName==="OPTGROUP" ? (parent.props||parent).label : null;
            return {id:"option-"+index,type:many?"toggle":"radio",active:selected.has(item),
                label:((group ? group+" · " : "")+item.label).slice(0,256)||" ",
                disabled:choiceDisabled(item),action:()=>changeChoice(node,item,true)};
        });
        menu.open(event,menu.buildMenu(entries),{owner:node,target:node,position:"bottom"});
        return true;
    }
)CHOICEMENU"
