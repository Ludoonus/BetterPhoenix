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
            const buttons=options.buttons || [];
            if (!Array.isArray(buttons) || buttons.length>2)
                throw Error("This library dialog needs more actions than the native host provides.");
            const [submit,cancel]=buttons;
            if (buttons.some(b=>!b || b.close===false))
                throw Error("Persistent library actions are unavailable.");
            const body=options.subHeader ? [options.subHeader,options.children] : options.children;
            const size=String(options.size??"small").toLowerCase();
            return UI.showConfirmationModal(options.header || name,body,{
                size, confirmText:submit ? submit.contents || "Okay" : "Close",
                cancelText:cancel?.contents ?? (submit ? "Cancel" : null),
                danger:submit?.color==="RED" || submit?.color==="DANGER",
                onConfirm:()=>submit?.onClick?.(), onCancel:()=>cancel?.onClick?.(),
                onClose:()=>options.onClose?.()
            });
        }
        function connectMenus(plugin,dispose) {
            const bindings=[
                ["image-context","onImageContextMenu"],
                ["user-context","onUserContextMenu"],["guild-context","onGuildContextMenu"],
                ["channel-context","onChannelContextMenu"],["expression-picker","onExpressionPickerContextMenu"],
                ["textarea-context",typeof plugin.onTextAreaContextMenu==="function" ? "onTextAreaContextMenu" : "onTextContextMenu"]
            ];
            const hooks=bindings.filter(([,key])=>typeof plugin[key]==="function");
            if (!hooks.length) throw Error("No supported native connection for this BDFDB plugin.");
            if (Object.keys(plugin.modulePatches??{}).length || Object.keys(plugin.patchedModules??{}).length)
                throw Error("This BDFDB plugin needs a Discord component connection for its component patches.");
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
