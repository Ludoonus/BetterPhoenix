// SPDX-License-Identifier: Apache-2.0
// Shared BDFDB menu entry points, backed by the same worker-owned trees,
// link broker and dialog host as direct BdApi calls.
R"BDCFG(
        const context=BdApi.ContextMenu;
        function MenuIcon({icon:name,...props}) { return element(SvgIcon,{...props,name}); }
        const MenuItems={
            MenuItem:context.Item, MenuGroup:context.Group, MenuSeparator:context.Separator,
            MenuCheckboxItem:context.CheckboxItem, MenuRadioItem:context.RadioItem,
            MenuControlItem:context.ControlItem, MenuIcon
        };
        function findItem(root,query) {
            if (!root || (!query?.id && !query?.label)) return [null,-1];
            const ids=new Set([query.id].flat().filter(Boolean));
            const labels=new Set([query.label].flat().filter(Boolean));
            const visited=new Set();
            let remaining=1024;
            // A single React child becomes an editable list only if the search
            // needs it. Keep replacements connected to the original menu.
            function walk(node,group,depth) {
                if (!node || depth>24 || visited.has(node) || remaining<=0) return;
                visited.add(node);
                const children=Array.isArray(node) ? node : node.props?.children;
                if (!children) return;
                const many=Array.isArray(children);
                const list=many ? children : [children];
                for (let i=0;i<list.length && --remaining>=0;++i) {
                    const child=list[i];
                    if (!child) continue;
                    const field=child.props;
                    if (field && (ids.has(field.id) || labels.has(field.label))) {
                        if (query.group && group) return group;
                        if (!many) {
                            if (Object.isFrozen(node.props)) continue;
                            node.props.children=list;
                        }
                        return [list,i];
                    }
                    const parent=child.type===context.Group ? [list,i] : group;
                    const match=walk(child,parent,depth+1);
                    if (match) {
                        if (!many && match[0]===list) {
                            if (Object.isFrozen(node.props)) continue;
                            node.props.children=list;
                        }
                        return match;
                    }
                }
            }
            const result=walk(root,null,0);
            if (result) return result;
            const rows=Array.isArray(root) ? root : root.props?.children;
            return [Array.isArray(rows) ? rows : null,-1];
        }
        const ContextMenuUtils={
            findItem,
            close:()=>context.close(),
            createItemId(...tokens) {
                return tokens.filter(v=>typeof v==="string" || typeof v==="number")
                    .map(v=>String(v).toLowerCase().replace(/\s/,"-")).join("-");
            },
            createItem(component,props={}) {
                if (!component) return null;
                const {persisting,...fields}=props;
                if (persisting) fields.dontCloseOnAction=true;
                return element(component,fields);
            }
        };
        function TextArea({value,placeholder,disabled,onChange,className,autoFocus,rows,maxLength,
                           "aria-label":title,style}) {
            const [draft,setDraft]=React.useState(()=>String(value??""));
            React.useEffect(()=>setDraft(String(value??"")),[value]);
            return element("textarea",{
                className:"bd-setting-input "+(className??""), "aria-label":title || placeholder || "Text",
                value:draft,placeholder,disabled,autoFocus,maxLength,
                style:{minHeight:Math.max(72,Math.min(320,(Number(rows)||5)*20))+"px",...style},
                onChange:e=>{
                    if (disabled) return;
                    const next=e.currentTarget.value;
                    onChange?.(next);
                    setDraft(next);
                }
            });
        }
        function openDialog(plugin,options={}) {
            const name=owned(plugin).name;
            const buttons=options.buttons ?? [];
            if (!Array.isArray(buttons) || buttons.length>3 || buttons.some(b=>!b || typeof b!=="object"))
                throw TypeError("Expected a library dialog with up to three buttons.");
            const {openModal,Modal}=BdApi.Webpack.getByKeys("openModal","Modal","ConfirmModal");
            const size=String(options.size??"small").toLowerCase();
            // Use the same modal stack as the rest of the worker. Its footer
            // holds real button instances, including disabled and repeatable
            // actions. Escape dismisses without running a plugin action.
            return openModal(({onClose})=>{
                const actions=buttons.map((button,index)=>{
                    const danger=button.color==="RED" || button.color==="DANGER";
                    return element(Button,{
                        key:index,ref:button.ref,disabled:button.disabled,
                        className:"bp-dialog-action"+(danger ? " bp-dialog-danger" : ""),
                        onClick:event=>{
                            button.onClick?.(event);
                            if (button.close!==false) onClose();
                        }
                    },button.contents || "Okay");
                });
                if (buttons.length<2) actions.unshift(element(Button,{
                    key:"close",className:"bp-dialog-action bp-dialog-secondary",onClick:onClose
                },buttons.length ? "Cancel" : "Close"));
                return element(Modal,{title:options.header || name,subtitle:options.subHeader,
                    size,onClose,actionBarInput:actions},options.children);
            },{onCloseCallback:()=>options.onClose?.()});
        }

        // The draft is a real, local edit field. Only register component
        // names exported by its renderer. An unknown patch blocks startup.
        const fieldNames=new Set(["ChannelTextAreaContainer","ChannelTextAreaEditor","ChannelTextAreaButtons"]);
        let fields;
        const editor=()=>fields??=BdApi.Webpack.getByKeys("ChannelTextAreaContainer","ChannelTextAreaEditor");
        const caller="BDFDB/"+meta.id;
        const PatchUtils={
            forceAllUpdates(plugin) {
                owned(plugin);
                if (!activeHooks.has(plugin)) return;
                refresh.get(plugin)?.();
                fields?.refreshTextArea();
            },
            patch(plugin,target,key,callbacks) {
                if (!activeHooks.has(owned(plugin)) || !target || typeof target[key]!=="function")
                    throw Error("This plugin needs a method unavailable in a local draft.");
                const off=[];
                try {
                    for (const phase of ["before","instead","after"]) {
                        const fn=callbacks?.[phase];
                        if (typeof fn!=="function") continue;
                        const cancel=BdApi.Patcher[phase](caller,target,key,(receiver,args,next)=>{
                            const event={instance:receiver,methodArguments:args,methodName:key};
                            if (phase==="after") event.returnValue=next;
                            if (phase==="instead") event.callOriginalMethod=()=>next.apply(receiver,args);
                            const result=fn(event);
                            if (phase==="after") return result===undefined ? event.returnValue : result;
                            return result;
                        });
                        if (typeof cancel!=="function") throw Error("Could not register this local draft callback.");
                        off.push(cancel);
                    }
                } catch (error) {
                    for (const cancel of off.reverse()) cancel();
                    throw error;
                }
                return ()=>{ while (off.length) off.pop()(); };
            }
        };
        function connectFields(plugin) {
            const patches=plugin.modulePatches ?? plugin.patchedModules ?? {};
            const hooks=[];
            for (const [phase,names] of Object.entries(patches)) {
                if (!["before","after"].includes(phase) || !Array.isArray(names))
                    throw Error("This BDFDB plugin needs a Discord component connection for its component patches.");
                for (const name of new Set(names)) {
                    const process=plugin["process"+name];
                    if (!fieldNames.has(name) || typeof process!=="function")
                        throw Error("This BDFDB plugin needs a Discord component connection for its component patches.");
                    hooks.push({name,phase,process});
                }
            }
            for (const {name,phase,process} of hooks) {
                PatchUtils.patch(plugin,editor(),name,{[phase]:event=>{
                    const e={instance:event.instance,methodArguments:event.methodArguments,returnvalue:event.returnValue};
                    const result=process.call(plugin,e);
                    if (phase==="after") return result===undefined ? e.returnvalue : result;
                }});
            }
            return hooks.length;
        }
        function connectMenus(plugin,dispose) {
            const bindings=[
                ["image-context","onImageContextMenu"],
                ["user-context","onUserContextMenu"],["guild-context","onGuildContextMenu"],
                ["guild-settings-role-context","onRoleContextMenu"],
                ["channel-context","onChannelContextMenu"],["expression-picker","onExpressionPickerContextMenu"],
                ["textarea-context",typeof plugin.onTextAreaContextMenu==="function" ? "onTextAreaContextMenu" : "onTextContextMenu"]
            ];
            const hooks=bindings.filter(([,key])=>typeof plugin[key]==="function");
            dispose.push(()=>BdApi.Patcher.unpatchAll(caller));
            if (!connectFields(plugin) && !hooks.length)
                throw Error("No supported native connection for this BDFDB plugin.");
            for (const [navId,key] of hooks) {
                const off=context.patch(navId,(menu,props,owner)=>{
                    // Local text is neither an account message nor a user object.
                    // The menu provider supplies only the selected reference.
                    plugin[key]({instance:owner || {props},returnvalue:menu,methodArguments:[props]});
                });
                dispose.push(off);
            }
        }
        const activeHooks=new WeakMap();
        function disconnect(plugin) {
            const handlers=activeHooks.get(plugin);
            if (!handlers) return false;
            activeHooks.delete(plugin);
            for (const off of handlers.reverse()) {
                try { off(); } catch (error) { console.error("BDFDB cleanup",error); }
            }
            return true;
        }
)BDCFG"
