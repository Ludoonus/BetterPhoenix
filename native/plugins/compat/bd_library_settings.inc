// SPDX-License-Identifier: Apache-2.0
// The same BDFDB declarations supply a disabled editor and a running
// plugin. Only start() on the live instance may bind callbacks. No external
// dependency installer, library download or Discord code is executed.
R"BDCFG(((meta, active) => {
    let provider, prepare;
    function load() {
        if (provider) return provider;
        const {React, UI, Data} = BdApi;
        const element = React.createElement;
        const plugins = new WeakSet();
        const field = key => {
            if ((typeof key !== "string" && typeof key !== "number") || !String(key) ||
                ["__proto__","constructor","prototype"].includes(String(key)))
                throw TypeError("Invalid settings key");
            return String(key);
        };
        function owned(plugin) {
            if (!plugins.has(plugin)) throw TypeError("Unknown settings owner");
            return plugin;
        }
        // The native data store limits each worker to its own profile. Keep
        // library records distinct from any pre-existing direct BdApi data.
        const scope = name => "BDFDB/" + field(name);
        const read = name => Data.load(meta.id, scope(name));
        const store = (name,data) => Data.save(meta.id, scope(name), data);
        const DataUtils = {
            get(plugin, name, key) {
                const schema=owned(plugin).defaults;
                if (name==null) return readSettings(schema);
                const section=field(name);
                if (schema==null || !Object.hasOwn(schema,section)) return key==null ? {} : null;
                const values=readSettings({[section]:schema[section]})[section];
                if (key==null) return values ?? {};
                const id=field(key);
                return values && Object.hasOwn(values,id) ? values[id] : null;
            },
            load(plugin, name, key) {
                owned(plugin);
                const value = read(name);
                return key == null ? value ?? {} : value?.[field(key)];
            },
            save(value, plugin, name, key) {
                owned(plugin);
                if (key == null) store(name, value);
                else store(name, {...read(name), [field(key)]:value});
            },
            remove(plugin, name, key) {
                owned(plugin);
                if (key == null) Data.delete(meta.id,scope(name));
                else {
                    const value=read(name);
                    if (value) {
                        delete value[field(key)];
                        store(name,value);
                    }
                }
            }
        };
        function defaults(schema,saved,depth=0) {
            if (depth>12) throw RangeError("Settings are nested too deeply");
            const values=Object.create(null);
            for (const [key,definition] of Object.entries(schema ?? {})) {
                field(key);
                if (!definition || typeof definition!=="object") continue;
                if (Object.hasOwn(definition,"value"))
                    values[key]=saved && Object.hasOwn(saved,key) ? saved[key] : definition.value;
                else values[key]=defaults(definition,saved?.[key],depth+1);
            }
            return values;
        }
        // SettingsSaveItem groups options by the first path segment. Read
        // and write that section through the same API as direct DataUtils
        // calls so a reset or a custom control is visible on the next open.
        function readSettings(schema) {
            const source=Object.create(null);
            for (const key of Object.keys(schema ?? {})) {
                const value=read(key);
                if (value!==undefined) source[field(key)]=value;
            }
            return defaults(schema,source);
        }
        function save(plugin,keys,value) {
            owned(plugin);
            if (!Array.isArray(keys) || !keys.length || keys.length>12)
                throw TypeError("Missing settings path");
            const path=keys.map(field);
            let dest=plugin.settings;
            for (const k of path.slice(0,-1)) {
                if (!Object.hasOwn(dest,k) || !dest[k] || typeof dest[k]!=="object")
                    throw TypeError("Unknown settings path");
                dest=dest[k];
            }
            const last=path.at(-1);
            if (!Object.hasOwn(dest,last)) throw TypeError("Unknown setting");
            // Persist just the changed leaf, retaining unknown siblings from
            // older versions and any writes made by other original controls.
            const section=path[0];
            const update=(obj,index)=>{
                if (index===path.length) return value;
                const k=path[index], next=Array.isArray(obj) ? obj.slice() : {...obj};
                next[k]=update(obj?.[k],index+1);
                return next;
            };
            store(section,update(read(section),1));
            dest[last]=value;
            plugin.SettingsUpdated=true;
        }
        const types={Switch:"switch",Checkbox:"checkbox",TextInput:"text",NumberInput:"number",
            Slider:"slider",Select:"dropdown",RadioGroup:"radio",Button:"button",ColorPicker:"color"};
        function Setting(props, persist) {
            const {plugin,keys,label,note,type,children,onChange,onClick,buttonProps}=props;
            if (!Object.hasOwn(types,type)) throw TypeError("Unsupported settings field: "+String(type));
            const input=props.inputProps ?? {};
            const control=type==="TextInput" && input.type==="number" ? "number" : types[type];
            const options=props.options?.map(o => ({...o,label:o.label ?? o.name ?? String(o.value)}));
            const id=Array.isArray(keys) ? keys.map(field).join(".") : props.id;
            return UI.buildSettingItem({
                ...props,...input,id,options,type:control,name:label ?? input.placeholder ?? id,
                children:buttonProps?.children ?? children,label:undefined,note,disabled:!!(props.disabled || input.disabled || buttonProps?.disabled),
                onClick:buttonProps?.onClick ?? onClick,
                onChange(next) {
                    if (persist) save(plugin,keys,next);
                    onChange?.(next);
                }
            });
        }
        const SettingsSaveItem=props => Setting(props,true);
        const SettingsItem=props => Setting(props,false);
        // Expose a mounted React instance to upstream callback refs. A library
        // button can be enabled by a sibling input without rebuilding its form.
        class Button extends React.Component {
            render() {
                const {children,onClick,color,style,className,look,"aria-label":label}=this.props;
                const disabled=!!(this.state?.disabled ?? this.props.disabled);
                const icon=React.isValidElement(children) && children.type===SvgIcon ? children.props.name : "";
                return element("button",{
                    className:"bd-setting-action "+(className || "")+(disabled ? " bd-setting-disabled" : ""),
                    onClick:disabled ? undefined : onClick, disabled,
                    "aria-label":label || (icon && icon.replaceAll("_"," ").toLowerCase()) || undefined,
                    style:{backgroundColor:look==="blank" ? "transparent" : color,...style}
                },children);
            }
        }
        Button.Colors={RED:"var(--button-danger-background)",GREEN:"var(--button-positive-background)",PRIMARY:"var(--brand-500)"};
        Button.Sizes={TINY:"tiny",SMALL:"small",MEDIUM:"medium",NONE:"none"};
        Button.Looks={BLANK:"blank",FILLED:"filled",OUTLINED:"outlined"};
        const Flex=({children,align,direction="row",justify,style}) =>
            element("div",{style:{display:"flex",flexDirection:direction,alignItems:align,justifyContent:justify,gap:8,...style}},children);
        Flex.Direction={HORIZONTAL:"row",VERTICAL:"column"};
        Flex.Align={START:"flex-start",END:"flex-end",CENTER:"center",STRETCH:"stretch"};
        Flex.Child=({children,style})=>element("div",{style},children);
        const FormTitle=({children,tag="h3"})=>element(tag,null,children);
        FormTitle.Title=FormTitle;
        FormTitle.Tags={H2:"h2",H3:"h3",H4:"h4",H5:"h5"};
        const FormText=({children})=>element("div",{className:"bd-setting-note"},children);
        FormText.Text=FormText;
        FormText.Types={DESCRIPTION:"description"};
        const section=({title,children})=>element("div",null,title && element(FormTitle,null,title),children);
        function CollapseContainer({title,children,collapseStates,collapsed}) {
            const [open,set]=React.useState(()=>!(collapseStates?.[title] ?? collapsed));
            return element("div",{className:"bd-settings-group"},
                element("button",{"aria-expanded":open,className:"bd-setting-control",onClick:()=>{
                    if (collapseStates && title) collapseStates[field(title)]=open;
                    set(!open);
                }},title),open && children);
        }
        function FormItem({title,children}) {
            // Label the actual input, including in a modal with several fields.
            if (typeof title==="string" && children?.type===TextInput && !children.props.label)
                return React.cloneElement(children,{label:title});
            return element(section,{title},children);
        }
        function TextInput(props) {
            const [error,show]=React.useState(props.errorMessage);
            const previous=React.useRef(props.errorMessage);
            const control=React.useRef({});
            const instance=control.current;
            // Plugins write to instance.props.errorMessage. Never hand out
            // React's own potentially frozen view of the component props.
            instance.props={...props,errorMessage:error};
            instance.forceUpdate=()=>show(instance.props.errorMessage);
            React.useLayoutEffect(()=>{
                if (!Object.is(previous.current,props.errorMessage)) {
                    previous.current=props.errorMessage;
                    show(props.errorMessage);
                }
            },[props.errorMessage]);
            const input=Setting({...props,type:"TextInput",inputProps:{type:props.type},
                label:props.label || props["aria-label"] || props.placeholder || "Text",
                note:props.note,onChange(value) {
                    instance.props.value=value;
                    props.onChange?.(value,instance);
                    show(instance.props.errorMessage);
                }},false);
            return element("div",null,input,
                error && element("div",{role:"alert",style:{color:"var(--text-danger)"}},error),
                props.inputChildren);
        }
        TextInput.Sizes={MINI:"mini",SMALL:"small"};
)BDCFG"
R"BDCFG(        function Switch(props) {
            return Setting({...props,type:"Switch",value:props.value ?? props.checked},false);
        }
        function Slider(props) {
            return Setting({...props,type:"Slider",value:props.value ?? props.defaultValue,
                step:props.step ?? 10**-(props.digits || 0),
                onChange:props.onValueChange ?? props.onChange},false);
        }
        function KeybindRecorder({label,value,disabled,onChange,reset}) {
            return UI.buildSettingItem({type:"keybind",name:label || "Key combination",
                value,disabled,onChange,numericKeys:true,clearable:!!reset});
        }
        function Card({children,onRemove,noRemove,disabled,cardId,style}) {
            return element("div",{style},children,onRemove && !noRemove &&
                element(Button,{disabled,onClick:e=>onRemove(e,{props:{cardId}})},"Remove"));
        }
        function SettingsList(props) {
            const {data,settings,title,renderLabel,onCheckboxChange,getCheckboxValue}=props;
            if (!data?.length) return null;
            const list={props};
            return element("div",null,title && element(FormTitle,null,title),
                data.map(row=>element(Card,{...props,key:row.key,cardId:row.key,disabled:row.disabled},
                    renderLabel ? renderLabel(row,list) : row.label,
                    settings.map(id=>{
                        const name=field(id);
                        const cell={props:{cardId:row.key,settingId:id,value:row[name],disabled:row.disabled}};
                        const value=getCheckboxValue ? getCheckboxValue(row[name],null,cell) : row[name];
                        return element(SettingsItem,{key:name,type:"Checkbox",label:name,
                            value,disabled:row.disabled || !onCheckboxChange,
                            onChange:next=>onCheckboxChange(next,cell)});
                    }))));
        }

        // DateInput exposes these five fields as one object. Keep the author's
        // tokens intact, including tokens the local preview cannot expand.
        function sampleDate(data,when) {
            const {formatString,dateString,timeString,timeOffset,language}=data;
            const offset=timeOffset == null ? 0 : (timeOffset+when.getTimezoneOffset()/60)*3600000;
            const date=new Date(+when+offset);
            const local=options=>new Intl.DateTimeFormat(language,options).format(date);
            const pad=n=>String(n).padStart(2,"0");
            const replace=(format,fields)=>format.replace(/\$([a-zA-Z0-9]+)/g,(all,key)=>
                Object.hasOwn(fields,key) ? fields[key] : all);
            const month={month:local({month:"long"}),monthS:local({month:"short"})};
            const d=date.getDate(),m=date.getMonth()+1,y=date.getFullYear();
            const stamp=dateString ? replace(dateString,{...month,d,dd:pad(d),m,mm:pad(m),
                yyyy:y,yy:pad(y%100)}) : local({dateStyle:"short"});
            function clock(hour12) {
                if (!timeString) return local({hour:"numeric",minute:"2-digit",second:"2-digit",hour12});
                const hours=date.getHours(),h=hour12 ? hours%12||12 : hours;
                const m=date.getMinutes(),s=date.getSeconds();
                return replace(timeString,{h,hh:pad(h),m,mm:pad(m),s,ss:pad(s)})+
                    (hour12 ? hours<12 ? " AM" : " PM" : "");
            }
            return replace(formatString || "$date $time",{...month,date:stamp,time:clock(false),time12:clock(true),
                day:local({weekday:"long"}),dayS:local({weekday:"short"})});
        }
        function DateInput(props) {
            const {label,disabled,noPreview,onChange}=props;
            const [data,setData]=React.useState(()=>{
                const {formatString,dateString,timeString,timeOffset,language}=props;
                return {formatString,dateString,timeString,timeOffset,language};
            });
            const [at]=React.useState(()=>new Date());
            function input(key,name,placeholder) {
                return element(SettingsItem,{key,type:"TextInput",label:name,disabled,placeholder,
                    value:String(data[key] ?? ""),onChange:value=>{
                        if (key==="timeOffset" && value!=="") {
                            value=Number(value);
                            if (!Number.isFinite(value) || value< -12 || value>14)
                                throw RangeError("Use a UTC offset between -12 and +14 hours.");
                        }
                        const next={...data,[key]:value==="" ? undefined : value};
                        if (key==="language") new Intl.DateTimeFormat(next.language);
                        onChange?.(next);
                        setData(next);
                    }});
            }
            let preview;
            if (!noPreview) {
                try { preview=sampleDate(data,at); }
                catch { preview="Preview unavailable for this date format"; }
            }
            return element("div",null,element(FormTitle,null,label),
                input("formatString","Format","$date $time"),input("dateString","Date","$yyyy-$mm-$dd"),
                input("timeString","Time","$hh:$mm:$ss"),input("language","Language","System default"),
                input("timeOffset","UTC offset in hours","Local time"),preview && element(FormText,null,preview));
        }
)BDCFG"
R"BDCFG(        // One entry per accepted native edit. Keep punctuation and whitespace
        // inside an item and do not mutate the caller's input array.
        function ListInput({items,value,disabled,readOnly,placeholder,label,maxLength,onChange,validate}) {
            const initial=items ?? value;
            const [list,setList]=React.useState(()=>Array.isArray(initial) ? initial.slice() : []);
            const previous=React.useRef(initial);
            React.useLayoutEffect(()=>{
                if (initial!==previous.current) {
                    previous.current=initial;
                    setList(Array.isArray(initial) ? initial.slice() : []);
                }
            },[initial]);
            const locked=disabled || readOnly;
            const name=label || placeholder || "Add item";
            const change=next=>{
                if (locked) return;
                onChange?.(next.slice());
                setList(next);
            };
            return element("div",{className:"bd-setting-options"},
                list.map((text,i)=>element("button",{key:i,disabled:locked,
                    className:"bd-setting-control","aria-label":"Remove "+text,
                    onClick:()=>change(list.filter((_,index)=>index!==i))},String(text)+" ×")),
                element("input",{className:"bd-setting-control","aria-label":name,
                    value:"",type:"text",placeholder,maxLength,disabled:locked,
                    onChange:event=>{
                        const field=event.currentTarget;
                        const text=field.value.trim();
                        field.value="";
                        if (text && !list.includes(text) && (!validate || validate(text)))
                            change([...list,text]);
                    }}));
        }

        const symbols={
            TRASH:"M3 6H21 M9 6V3H15V6 M6 6L7 21H17L18 6 M10 10V17 M14 10V17",
            CLOSE:"M5 5L19 19 M19 5L5 19",
            CLOSE_CIRCLE:"M8 8L16 16 M16 8L8 16 M12 2A10 10 0 1 0 12 22A10 10 0 1 0 12 2",
            FOLDER:"M2 6H10L12 8H22V20H2Z",
            SEARCH:"M16 16L21 21 M10 3A7 7 0 1 0 10 17A7 7 0 1 0 10 3",
            WARNING:"M12 3L22 21H2Z M12 9V14 M12 17V18",
            LOCK_OPEN:"M5 10H19V21H5Z M8 10V7A4 4 0 0 1 16 7",
            LOCK_CLOSED:"M5 10H19V21H5Z M8 10V7A4 4 0 0 1 16 7V10",
            QUESTIONMARK:"M8 8A4 4 0 1 1 14 11L12 13V15 M12 18V19"
        };
        function SvgIcon({name,width=20,height=20,color="currentColor",className,style}) {
            if (!Object.hasOwn(symbols,name)) return null;
            return element("svg",{width,height,className,style,viewBox:"0 0 24 24","aria-hidden":true},
                element("path",{d:symbols[name],stroke:color,strokeWidth:2,fill:"none",strokeLinecap:"round",strokeLinejoin:"round"}));
        }
        SvgIcon.Names=Object.freeze(Object.fromEntries(Object.keys(symbols).map(id=>[id,id])));
        const TextElement=props=>element(BdApi.Components.Text,props);
        const TooltipContainer=({text,position,children,disabled})=>
            element(BdApi.Components.Tooltip,{text,position,disabled},children);
)BDCFG"
#include "bd_library_menus.inc"
#include "bd_library_utils.inc"
R"BDCFG(        const LibraryComponents={SettingsSaveItem,SettingsItem,Button,Flex,FormTitle,FormText,CollapseContainer,
            MenuItems,TextArea,
            TextElement,ListInput,SvgIcon,TooltipContainer,
            DateInput,SettingsList,KeybindRecorder,Switch,Slider,Card,
            SettingsPanelList:section,FormItem,TextInput,Select:props=>Setting({...props,type:"Select"},false),
            FormDivider:()=>element("div",{style:{height:1,backgroundColor:"var(--border-subtle)"}}),
            SettingsLabel:({label,children})=>element(FormTitle,null,label ?? children),
            TextScroller:section,Clickable:Button,Anchor:({href,children})=>element("a",{href},children)};
        const refresh=new WeakMap();
        function Panel({plugin,source}) {
            const [,render]=React.useReducer(n=>n+1,0);
            React.useLayoutEffect(()=>{
                refresh.set(plugin,render);
                return ()=>{
                    refresh.delete(plugin);
                    if (activeHooks.has(plugin)) plugin.onSettingsClosed?.();
                };
            },[plugin]);
            const children=Array.isArray(source) ? source : source?.children;
            return element("div",{className:"bd-settings-panel"},
                typeof children==="function" ? children() : children);
        }
        class Plugin {
            constructor() {
                plugins.add(this);
                this.name=meta.name || meta.id;
                this.version=meta.version;
                this.description=meta.description;
                this.author=meta.author;
            }
            getName() { return this.name; }
            getVersion() { return this.version; }
            getDescription() { return this.description; }
            getAuthor() { return this.author; }
            async start() {
                if (!active) throw Error("A disabled editor cannot start a plugin.");
                if (activeHooks.has(this)) return;
                const dispose=[];
                activeHooks.set(this,dispose);
                try {
                    connectMenus(this,dispose);
                    if (this.css) {
                        const style="library-"+meta.id;
                        BdApi.DOM.addStyle(style,this.css);
                        dispose.push(()=>BdApi.DOM.removeStyle(style));
                    }
                    await this.onStart?.();
                } catch (error) {
                    disconnect(this);
                    releaseUtilities();
                    throw error;
                }
            }
            async stop() {
                refresh.delete(this);
                if (!disconnect(this)) return;
                try { await this.onStop?.(); }
                finally { releaseUtilities(); }
            }
        }
        const PluginUtils={
            buildPlugin() { return [Plugin,library]; },
            createSettingsPanel(plugin,source) { return element(Panel,{plugin:owned(plugin),source}); },
            refreshSettingsPanel(plugin) { refresh.get(owned(plugin))?.(); }
        };
)BDCFG"
R"BDCFG(        // Basic editor labels only. Unknown identifiers must fail a
        // lookup so the original plugin can use its own translated copy.
        const dictionary=entries=>Object.freeze(Object.assign(Object.create(null),entries));
        const available=entries=>new Proxy(Object.create(null),{
            get:(_,name)=>Object.hasOwn(entries,name)
        });
        const LanguageStrings=dictionary({
            RESET:"Reset",ADD:"Add",DELETE:"Delete",REMOVE:"Remove",HELP:"Help",SAVE:"Save",
            USERS:"Users",NOTE:"Note",
            NONE:"None",ALL:"All",UNPIN:"Unpin",ENABLE:"Enable",DISABLE:"Disable",NOTHING:"Nothing",
            CONNECT:"Connect",SETTINGS:"Settings",FRIENDS:"Friends",BLOCKED:"Blocked",GROUPS:"Groups",
            CHANNELS:"Channels",MEMBERS:"Members",ROLES:"Roles",DIRECT_MESSAGES:"Direct Messages",
            SERVERS:"Servers",SERVER_OWNER:"Server owner",UNKNOWN_USER:"Unknown user",USERNAME:"Username",
            HOME:"Home",FAVORITES:"Favorites",USER_PROFILE:"User profile",MESSAGES:"Messages",
            FOLDER:"Folder",FOLDER_NAME:"Folder name",LANGUAGE:"Language",PRIMARY:"Primary",ACCENT:"Accent",
            LINK_COPIED:"Link copied",COPY_LINK:"Copy link",OPEN_LINK:"Open link",COPY:"Copy",
            DATE:"Date",NEVER:"Never",TODAY:"Today",CLOSE:"Close",DONE:"Done",CLEAR:"Clear",OKAY:"Okay"
        });
        const LibraryStrings=dictionary({
            ascending:"Ascending",descending:"Descending",sort_by:"Sort by",order:"Order",from:"From",to:"To",
            guildicon:"Server icon",guildbanner:"Server banner",status:"Status",server:"Server",please_wait:"Please wait"
        });
        const LanguageUtils={
            LanguageStrings,LanguageStringsCheck:available(LanguageStrings),
            LibraryStrings,LibraryStringsCheck:available(LibraryStrings),
            LibraryStringsFormat(key,...args) {
                if (key==="add_to") return "Add to "+String(args[0]??"");
                const text=LibraryStrings[key];
                return typeof text==="string" ? text.replace(/%s/g,()=>String(args.shift()??"")) : text;
            },
            getLanguage:()=>({id:"en",name:"English"}),
            getName:locale=>String(locale?.name ?? locale?.nativeName ?? locale?.id ?? locale ?? "")
        };
        const record=value=>value!=null && !Array.isArray(value) && !(value instanceof Set) &&
            (typeof value==="object" || typeof value==="function");
        const ObjectUtils={
            is:record,
            isEmpty:value=>!record(value) || !Object.getOwnPropertyNames(value).length,
            get(source,path) {
                if (!record(source) || !path || typeof path!=="string") return null;
                let cur=source.nodeType ? BdApi.ReactUtils.getInternalInstance(source) : source;
                for (const part of path.split(".")) {
                    if (!part) continue;
                    if (cur==null || part==="__proto__" || part==="constructor" || part==="prototype") return null;
                    cur=cur[part];
                }
                return cur;
            },
            toArray:value=>record(value) ? Object.values(value) : [],
            map(value,mapper) {
                if (!record(value)) return {};
                if (typeof mapper!=="function" && typeof mapper!=="string") return value;
                const pairs=[];
                for (const [key,item] of Object.entries(value)) if (record(item))
                    pairs.push([key,typeof mapper==="string" ? item[mapper] : mapper(item,key)]);
                return Object.fromEntries(pairs);
            },
            filter(value,keep,byKey=false) {
                if (!record(value)) return {};
                if (typeof keep!=="function") return value;
                return Object.fromEntries(Object.entries(value).filter(([k,v])=>keep(byKey ? k : v)));
            },
            extract(value,...keys) {
                if (!record(value)) return {};
                const chosen=keys.flat(10).filter(k=>k && Object.hasOwn(value,k) && value[k]!=null);
                return Object.fromEntries(chosen.map(k=>[k,value[k]]));
            },
            exclude(value,...keys) {
                const copy={...value};
                for (const key of keys.flat(10)) if (key) delete copy[key];
                return copy;
            },
            copy:value=>record(value) ? Object.fromEntries(Object.getOwnPropertyNames(value).map(k=>[k,value[k]])) : value
        };
        const classes=(prefix,suffix)=>new Proxy(Object.create(null),{
            get(_,key) {
                if (typeof key==="string" && /^[A-Za-z_][A-Za-z0-9_-]*$/.test(key))
                    return prefix+key+suffix;
            }
        });
        const library={
            PluginUtils, LibraryComponents, DataUtils, ContextMenuUtils, PatchUtils,
            SlateUtils:{toRichValue:value=>editor().toRichValue(value),toTextValue},
            LibraryStores:{SlowmodeStore:{getSlowmodeCooldownGuess(id) {
                if (editor()?.ownsTextArea(id)) return 0;
                throw Error("Only a local preview has a known cooldown.");
            }}},
            DiscordUtils:{openLink:url=>window.open(url,"_blank")},
            BDUtils:{isPluginEnabled:name=>BdApi.Plugins.isEnabled(name)},
            StringUtils:{
                upperCaseFirstChar:s=>s.charAt(0).toUpperCase()+s.slice(1),
                regEscape:s=>typeof s==="string" && s.replace(/[-/\\^$*+?.()|[\]{}]/g,"\\$&"),
                insertNRST:s=>typeof s==="string" && s.replace(/\\([rnts])/g,(whole,c)=>
                    ({r:"\r",n:"\n",t:"\t",s:" "})[c]??whole),
                equalCase(match,value) {
                    if (typeof match!=="string" || typeof value!=="string") return "";
                    const first=match.charAt(0);
                    if (first.toLowerCase()===first.toUpperCase()) return value;
                    const char=value.charAt(0);
                    return (first===first.toUpperCase()?char.toUpperCase():char.toLowerCase())+value.slice(1);
                }
            },
            NotificationUtils:{toast:(text,options)=>UI.showToast(text,options)},
            DOMUtils,TimeUtils,
            DiscordConstants:{ChannelTextAreaTypes:{NORMAL:"normal",SIDEBAR:"sidebar",EDIT:"edit"},MenuItemColors:{DEFAULT:"default",DANGER:"danger"},Colors:Object.freeze({
                RED:"#ed4245",GREEN:"#57f287",YELLOW:"#fee75c",BLURPLE:"#5865f2",
                WHITE:"#ffffff",BLACK:"#000000",SPOTIFY:"#1db954"
            })},
            ArrayUtils:{
                is:Array.isArray,
                removeCopies:a=>Array.from(new Set(a)),
                sum:a=>a.reduce((total,value)=>total+Number(value),0),
                remove(a,value) { const index=a.indexOf(value); if (index!==-1) a.splice(index,1); return a; }
            },
            ReactUtils:{createElement:element,createRef:React.createRef,Fragment:React.Fragment,
                isValidElement:React.isValidElement,
                findParent:(root,query)=>findElement(root,query,true),
                findChild:(root,query)=>findElement(root,query,false),
                getInstance:node=>BdApi.ReactUtils.getInternalInstance(node),
                findOwner:(node,query)=>BdApi.ReactUtils.getOwnerInstance(node,query),
                forceUpdate(component) {
                    if (plugins.has(component)) refresh.get(component)?.();
                    else if (typeof component?.forceUpdate==="function") component.forceUpdate();
                }},
            LanguageUtils,ObjectUtils,
            ModalUtils:{open:openDialog,confirm:(plugin,body,onConfirm)=>UI.showConfirmationModal(owned(plugin).name,body,{onConfirm})},
            disCN:classes("",""), disCNS:classes(""," "), dotCN:classes(".",""),
            dotCNS:classes("."," "), notCN:classes(":not(.",")")
        };
        prepare=plugin=>{
            if (!plugins.has(plugin) || (!active && typeof plugin.getSettingsPanel!=="function")) return;
            plugin.onLoad?.();
            plugin.settings=readSettings(plugin.defaults);
            if (typeof plugin.setLabelsByLanguage==="function") plugin.labels=plugin.setLabelsByLanguage();
            return true;
        };
        return provider=Object.freeze({started:true,loaded:true,PluginUtils});
    }
    for (const target of new Set([globalThis,window])) {
        if (!Object.hasOwn(target,"BDFDB_Global"))
            Object.defineProperty(target,"BDFDB_Global",{get:load,configurable:true});
    }
    return plugin=>prepare?.(plugin);
}))BDCFG"
