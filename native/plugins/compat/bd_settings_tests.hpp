// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "panel_access.hpp"
#include <commctrl.h>
#include <oleacc.h>
#include <wrl/client.h>

namespace bp::test {

struct SettingControl {
    RECT box{};
    long role{}, state{};
};
inline bool findSetting(compat::JsCompatRuntime& runtime, const wchar_t* name, SettingControl& control, bool activate=false) {
    const auto window=runtime.keyboardPanel();
    Microsoft::WRL::ComPtr<IAccessible> reader;
    if (!window || FAILED(AccessibleObjectFromWindow(window,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&reader)))) return false;
    long count{};
    RECT offset{};
    if (FAILED(reader->get_accChildCount(&count)) || !GetWindowRect(window,&offset)) return false;
    VARIANT child{};
    child.vt=VT_I4;
    for (child.lVal=1;child.lVal<=count;++child.lVal) {
        BSTR label{};
        reader->get_accName(child,&label);
        const bool match=label && !std::wcscmp(name,label);
        SysFreeString(label);
        if (!match) continue;
        VARIANT role{},state{};
        long x{},y{},w{},h{};
        if (reader->get_accRole(child,&role)!=S_OK || reader->get_accState(child,&state)!=S_OK ||
            role.vt!=VT_I4 || state.vt!=VT_I4 || reader->accLocation(&x,&y,&w,&h,child)!=S_OK)
            return false;
        control={{x-offset.left,y-offset.top,x-offset.left+w,y-offset.top+h},role.lVal,state.lVal};
        if (activate) {
            RECT client{};
            if (!GetClientRect(window,&client)) return false;
            // The first native action brings an off-screen choice into view.
            const int actions=control.box.top<0 || control.box.bottom>client.bottom ? 2 : 1;
            for (int i=0;i<actions;++i) {
                if (reader->accDoDefaultAction(child)!=S_OK) return false;
                MSG message{};
                const auto action=compat::panel::accessAction;
                if (!PeekMessageW(&message,window,action,action,PM_REMOVE)) return false;
                DispatchMessageW(&message);
                runtime.tick();
            }
        }
        return true;
    }
    return false;
}
inline bool switchState(compat::JsCompatRuntime& runtime, const wchar_t* label, bool checked) {
    std::vector<uint8_t> pixels;
    int width{},height{};
    SettingControl control;
    if (!findSetting(runtime,label,control) || control.role!=ROLE_SYSTEM_CHECKBUTTON ||
        !!(control.state&STATE_SYSTEM_CHECKED)!=checked ||
        !runtime.paintCompositorSurface(pixels,width,height)) return false;
    const auto r=control.box;
    if (r.left<0 || r.top<0 || r.right>width || r.bottom>height || r.right-r.left<12) return false;
    const auto white=[&](long x) {
        const auto i=static_cast<size_t>((r.top+r.bottom)/2*width+x)*4;
        return pixels.at(i)>245 && pixels.at(i+1)>245 && pixels.at(i+2)>245 && pixels.at(i+3)>245;
    };
    const auto dx=(r.right-r.left)/4;
    return white(r.left+dx)!=checked && white(r.right-dx)==checked;
}

inline bool focusSetting(compat::JsCompatRuntime& runtime,const char* label) {
    for (int n=0;n<36;++n) {
        if (runtime.debugRun("String((document.activeElement?.props??document.activeElement)?.['aria-label'])")==label) return true;
        dialogKey(runtime,VK_TAB);
    }
    return false;
}
inline HWND testEdit(compat::JsCompatRuntime& runtime,const wchar_t* expected=L"Edit") {
    struct Lookup { HWND owner, result; const wchar_t* expected; } find{runtime.keyboardPanel(),nullptr,expected};
    EnumThreadWindows(GetCurrentThreadId(),[](HWND w,LPARAM lp) -> BOOL {
        auto& item=*reinterpret_cast<Lookup*>(lp);
        wchar_t type[24]{};
        GetClassNameW(w,type,24);
        if (item.owner && GetPropW(w,L"BetterPhoenix.PopupOwner")==item.owner &&
            IsWindowVisible(w) && !_wcsicmp(type,item.expected)) { item.result=w; return FALSE; }
        return TRUE;
    },reinterpret_cast<LPARAM>(&find));
    return find.result;
}
inline bool typeSetting(compat::JsCompatRuntime& runtime,const wchar_t* text,WPARAM key) {
    HWND field=testEdit(runtime);
    if (!field) return false;
    SendMessageW(field,EM_SETSEL,0,-1);
    for (;*text;++text) SendMessageW(field,WM_CHAR,*text,1);
    SendMessageW(field,WM_KEYDOWN,key,0);
    runtime.tick();
    return !IsWindow(field);
}

// Optional interactive Windows check. Only operate on the native picker
// owned by this process and this specific offscreen test dialog.
inline bool chooseTestFile(compat::JsCompatRuntime& runtime, std::wstring_view prompt,const fs::path& path) {
    const auto owner=runtime.keyboardPanel();
    if (!owner || runtime.fileDialogOpen()) return false;
    const auto until=[&](auto predicate) {
        const auto limit=GetTickCount64()+6000;
        do {
            MSG event{};
            while (PeekMessageW(&event,nullptr,0,0,PM_REMOVE)) {
                TranslateMessage(&event);
                DispatchMessageW(&event);
            }
            runtime.tick();
            if (predicate()) return true;
            MsgWaitForMultipleObjectsEx(0,nullptr,12,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        } while (GetTickCount64()<limit);
        return false;
    };
    dialogKey(runtime,VK_RETURN);
    HWND dialog=nullptr,edit=nullptr;
    if (!until([&] {
        dialog=GetWindow(owner,GW_ENABLEDPOPUP);
        if (!dialog || dialog==owner || GetWindow(dialog,GW_OWNER)!=owner || !IsWindowVisible(dialog)) return false;
        DWORD pid{};
        GetWindowThreadProcessId(dialog,&pid);
        if (pid!=GetCurrentProcessId()) return false;
        wchar_t title[120]{};
        GetWindowTextW(dialog,title,120);
        if (!std::wstring_view(title).starts_with(prompt)) return false;
        EnumChildWindows(dialog,[](HWND child,LPARAM param)->BOOL {
            wchar_t name[40]{},parent[40]{};
            GetClassNameW(child,name,40);
            GetClassNameW(GetParent(child),parent,40);
            if (!_wcsicmp(name,L"Edit") && !_wcsicmp(parent,L"ComboBox") && IsWindowVisible(child)) {
                *reinterpret_cast<HWND*>(param)=child;
                return FALSE;
            }
            return TRUE;
        },reinterpret_cast<LPARAM>(&edit));
        return !!edit;
    })) { std::puts("FAIL test-owned picker was not ready"); return false; }
    // A shell dialog may expose its edit child during initialization. Wait
    // for its actual enabled button and a stable input pair before acting.
    HWND submit=nullptr;
    ULONGLONG readyAt{};
    if (!until([&] {
        const auto button=GetDlgItem(dialog,IDOK);
        if (!button || !IsWindowEnabled(dialog) || !IsWindowVisible(button) ||
            !IsWindowEnabled(button) || !IsChild(dialog,edit) || !IsWindowEnabled(edit) ||
            GetWindow(dialog,GW_OWNER)!=owner) {
            readyAt=0;
            return false;
        }
        if (button!=submit || !readyAt) {
            submit=button;
            readyAt=GetTickCount64();
        }
        return GetTickCount64()-readyAt>=100;
    })) { std::puts("FAIL test-owned picker controls were not ready"); return false; }
    if (!path.empty()) {
        if (!path.is_absolute() || !SetWindowTextW(edit,path.c_str()) ||
            !IsChild(dialog,submit) || !PostMessageW(submit,BM_CLICK,0,0)) return false;
    } else if (!PostMessageW(dialog,WM_CLOSE,0,0)) return false;
    if (!until([&] { return !IsWindow(dialog) && !runtime.fileDialogOpen(); })) {
        std::puts("FAIL test-owned picker did not complete");
        return false;
    }
    return true;
}

inline bool exerciseFilePicker(compat::JsCompatRuntime& runtime,const fs::path& folder) {
    if (!fs::is_regular_file(folder/L"settings.png")) return false;
    for (int select=0;select<=1;++select) {
        if (!focusSetting(runtime,"Basic Filepicker")) return false;
        const auto count=runtime.pluginLog().size();
        if (!chooseTestFile(runtime,L"BetterPhoenix — Share selected file paths",
            select ? folder/L"settings.png" : fs::path{})) return false;
        if (select) {
            if (runtime.pluginLog().size()<=count) return false;
            const auto& log=runtime.pluginLog().back();
            if (log.find("settings.png")==log.npos || log.find("basic file")==log.npos) return false;
        } else if (runtime.pluginLog().size()!=count) return false;
    }
    std::puts("PASS original BetterDiscord file dialog cancel and selection of test-owned PNG");
    return true;
}

inline bool originalSettingsDemo(HWND client,bool picker) {
    const auto folder=fs::canonical(fs::current_path());
    if (!folder.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(folder/L"portable.flag")) return false;
    const auto source=folder/L"data/plugins/DemoPlugin.plugin.js";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    for (int pass=0;pass<2;++pass) {
        compat::JsCompatRuntime runtime(client,{},source);
        runtime.enableNativePanel();
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        const auto fail=[&](const char* stage) {
            std::printf("FAIL original settings %s %ls %ls\n",stage,runtime.error().c_str(),runtime.lastError().c_str());
            for (const auto& entry:runtime.pluginLog()) std::printf("  %s\n",entry.c_str());
            return false;
        };
        if (!runtime.loadStorage(folder,L"settings-demo-test") || !runtime.start() ||
            !runtime.invokeLifecycle("start") || !runtime.flushStorage(true) || !runtime.hasSettings()) return fail("start");
        RECT r{};
        runtime.tick();
        if (!pass) {
            if (!centeredDialog(runtime,client,560,r) ||
                runtime.debugRun("document.bpDialog.querySelectorAll('.bd-changelog-title').length")!="4" ||
                runtime.debugRun("document.bpDialog.querySelector('.bp-dialog-title').textContent")!="Demo Plugin")
                return fail("changelog");
            if (!saveDialog(runtime,r,folder/L"changelog.png")) return fail("changelog frame");
            dialogKey(runtime,VK_ESCAPE);
        }
        if (dialogShade(client)) return fail("changelog persistence");
        const auto response=runtime.editSettings({});
        if (response.find("\"dialog\":true")==response.npos || !centeredDialog(runtime,client,560,r)) {
            std::printf("Settings result %s\n",response.c_str());
            return fail("open");
        }
        if (runtime.debugRun("document.bpDialog.querySelectorAll('.bd-settings-group').length")!="3" ||
            runtime.debugRun("document.bpDialog.querySelectorAll('.bd-setting-item').length")!="1")
            return fail("groups");
        if (!switchState(runtime,L"Panel Root Setting",false)) return fail("off pixels and state");
        dialogKey(runtime,VK_TAB);
        dialogKey(runtime,VK_RETURN);
        if (!switchState(runtime,L"Panel Root Setting",true)) return fail("on pixels and state");
        if (runtime.pluginLog().empty() || runtime.pluginLog().back().find("grandOverride")==std::string::npos ||
            runtime.pluginLog().back().find("true")==std::string::npos)
            return fail("original root switch callback");
        if (!pass && !saveDialog(runtime,r,folder/L"settings.png")) return fail("settings frame");
        dialogKey(runtime,VK_TAB);
        dialogKey(runtime,VK_SPACE);
        if (runtime.debugRun("document.bpDialog.querySelectorAll('.bd-setting-item').length")!="10")
            return fail("drawer");
        if (!pass && (!centeredDialog(runtime,client,560,r) || !saveDialog(runtime,r,folder/L"expanded.png"))) return fail("drawer frame");
        dialogKey(runtime,VK_TAB); // Color swatch
        dialogKey(runtime,VK_TAB); // Hex field
        dialogKey(runtime,VK_RETURN);
        if (!typeSetting(runtime,L"#1aB",VK_RETURN)) return fail("native editor");
        if (runtime.pluginLog().empty() || runtime.pluginLog().back().find("#11aabb")==std::string::npos)
            return fail("hex callback");
        const auto reported=[&](const char* id,const char* value) {
            if (runtime.pluginLog().empty()) return false;
            const auto& entry=runtime.pluginLog().back();
            return entry.find("basic")!=entry.npos && entry.find(id)!=entry.npos && entry.find(value)!=entry.npos;
        };
        if (!focusSetting(runtime,"Basic Dropdown")) return fail("dropdown focus");
        dialogKey(runtime,VK_RETURN);
        if (!focusSetting(runtime,"Test 1")) return fail("dropdown option");
        dialogKey(runtime,VK_RETURN);
        if (!reported("dropdown","50")) return fail("dropdown value");
        if (!pass && picker && !exerciseFilePicker(runtime,folder)) return fail("file chooser");
        if (!focusSetting(runtime,"Basic Keybind")) return fail("shortcut focus");
        dialogKey(runtime,VK_RETURN);
        const auto shortcut=testEdit(runtime,HOTKEY_CLASSW);
        if (!shortcut) return fail("shortcut control");
        SendMessageW(shortcut,HKM_SETHOTKEY,MAKEWORD('J',HOTKEYF_CONTROL|HOTKEYF_SHIFT),0);
        SendMessageW(shortcut,WM_KEYDOWN,VK_RETURN,0);
        runtime.tick();
        if (IsWindow(shortcut) || !reported("keybind","J")) return fail("shortcut callback");
        if (!focusSetting(runtime,"Basic Number")) return fail("number focus");
        dialogKey(runtime,VK_RETURN);
        if (!typeSetting(runtime,L"61.25",VK_RETURN) || !reported("number","61.25")) return fail("decimal");
        if (!focusSetting(runtime,"First")) return fail("radio focus");
        dialogKey(runtime,VK_RETURN);
        if (!reported("radio","33")) return fail("radio");
        if (!focusSetting(runtime,"Basic Slider")) return fail("slider focus");
        dialogKey(runtime,VK_RIGHT);
        if (!reported("slider","31")) return fail("slider");
        if (!focusSetting(runtime,"Basic Textbox")) return fail("textbox focus");
        const auto count=runtime.pluginLog().size();
        dialogKey(runtime,VK_RETURN);
        if (!typeSetting(runtime,L"cancel",VK_ESCAPE) || runtime.pluginLog().size()!=count) return fail("cancel");
        dialogKey(runtime,VK_RETURN);
        if (!typeSetting(runtime,L"café 東京",VK_TAB) || !reported("text","café 東京")) return fail("Unicode");
        if (!focusSetting(runtime,"Advanced Settings")) return fail("advanced group");
        dialogKey(runtime,VK_RETURN);
        if (!focusSetting(runtime,"Increase Advanced Number")) return fail("step focus");
        dialogKey(runtime,VK_SPACE);
        if (runtime.pluginLog().back().find("advanced-number 55")==std::string::npos) return fail("number step");
        if (!focusSetting(runtime,"Advanced Textbox")) return fail("text limit focus");
        dialogKey(runtime,VK_RETURN);
        if (!typeSetting(runtime,L"abcdefghi",VK_TAB) ||
            runtime.pluginLog().back().find("advanced-text abcdef")==std::string::npos ||
            runtime.pluginLog().back().find("abcdefg")!=std::string::npos) return fail("text limit");
        if (!focusSetting(runtime,"Disabled Settings")) return fail("disabled group");
        dialogKey(runtime,VK_RETURN);
        if (runtime.debugRun("document.bpDialog.querySelectorAll('.bd-setting-disabled').length")!="17")
            return fail("disabled rows");
        dialogKey(runtime,VK_TAB);
        if (runtime.debugRun("document.activeElement===document.bpDialog.querySelector('.bp-dialog-close')")!="true")
        {
            std::printf("Focus %s\n",runtime.debugRun(R"JS(JSON.stringify([document.activeElement?.tagName,
                document.activeElement?.props?.["aria-label"],document.activeElement?.className,document.bpDialog?.dialogId,
                document.activeElement?.disabled,document.activeElement?.props?.disabled]))JS").c_str());
            return fail("disabled tab order");
        }
        dialogKey(runtime,VK_ESCAPE);
        if (dialogShade(client) || !runtime.invokeLifecycle("stop")) return fail("dismiss");
        runtime.stop();
    }
    ShowWindow(client,SW_HIDE);
    std::puts("PASS original BetterDiscord changelog once, lazy settings, typed callback, drawer, restart and shutdown");
    return true;
}

// Apply already compiled styles, never evaluate community scripts. A single
// settings worker must survive every switch and return to its original pixels.
inline bool paintCommunityPanels(HWND client) {
    const auto dir=fs::canonical(fs::current_path());
    if (!dir.filename().wstring().starts_with(L"community-") || !fs::is_directory(dir/L"panels")) return false;
    const auto profile=dir/L"panel-test";
    if (!fs::create_directory(profile)) return false;
    const auto source=profile/L"Panel.plugin.js";
    std::ofstream(source)<<R"PANEL(/** @name Panel */
const { React, UI } = new BdApi("Panel");
module.exports = {
    start() { throw Error("The editor must keep this plugin off"); }, stop() {},
    getSettingsPanel() {
        const h=React.createElement;
        return h("section",null,
            h("h2",null,"Sample settings"),
            h("div",{role:"group"},h("a",{role:"link"},"About"),h("code",null,"Local")),
            UI.buildSettingsPanel({settings:[
                {type:"switch",name:"Show labels",id:"labels",value:true},
                {type:"text",name:"Label",id:"label",value:"",placeholder:"Type here"},
                {type:"dropdown",name:"Layout",id:"layout",value:2,options:[{label:"Compact",value:2}]}
            ],onChange() { throw Error("Styles may not change settings"); }}),
            h("button",{type:"button"},"Save"));
    }
};
)PANEL";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client,{},source);
    runtime.enableSettingsOnly();
    runtime.setMotionPreference([]{return true;});
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    if (!runtime.loadStorage(profile,L"theme-panel") || !runtime.start() ||
        runtime.editSettings({}).find("\"dialog\":true")==std::string::npos) return false;
    std::vector<uint8_t> base,pixels;
    const auto paint=[&](std::vector<uint8_t>& buffer) {
        runtime.tick();
        int width{},height{};
        return !runtime.timedOut() && runtime.paintCompositorSurface(buffer,width,height) &&
               width>0 && height>0 && buffer.size()==static_cast<size_t>(width)*height*4;
    };
    if (!paint(base)) return false;
    std::printf("[");
    unsigned index=0;
    for (const auto& file:fs::directory_iterator(dir/L"panels")) {
        const auto path=file.path();
        const auto key=path.stem().string();
        if (!file.is_regular_file() || file.is_symlink() || path.extension()!=L".css" ||
            key.empty() || key.size()>9 || key.find_first_not_of("0123456789")!=key.npos) return false;
        const auto css=package::readFile(path,maxPanelCssBytes);
        if (css.empty()) return false;
        runtime.setPanelCss(css);
        if (!paint(pixels)) {
            std::fprintf(stderr,"Panel %s paint failed: %ls\n",key.c_str(),runtime.lastError().c_str());
            return false;
        }
        const auto inspection=runtime.inspectStyles();
        if (inspection.state!=panel_inspection::Snapshot::ready ||
            inspection.sheet!=panel_inspection::revision(css)) {
            std::fprintf(stderr,"Panel %s inspection failed: %ls\n",key.c_str(),runtime.lastError().c_str());
            return false;
        }
        unsigned matched=0;
        for (unsigned i=0;i<inspection.size;++i) matched+=inspection.matches[i]!=0;
        std::printf("%s{\"id\":%s,\"selectors\":%u,\"matched\":%u,\"changed\":%d}",
            index++ ? "," : "",key.c_str(),inspection.size,matched,int(base!=pixels));
    }
    std::puts("]");
    runtime.setPanelCss("");
    return index && paint(pixels) && base==pixels;
}

inline bool settingsGuildChoices(HWND client,const fs::path& workspace) {
    const auto file=workspace/L"Picker.plugin.js";
    std::ofstream(file)<<R"CTRL(/** @name Picker */
const {Webpack,React,UI,Data}=new BdApi("Picker");
const guild=Webpack.getStore("GuildStore");
const sorted=Webpack.getStore("SortedGuildStore");
const emoji=Webpack.getStore("RawGuildEmojiStore");
const keys=Webpack.getByKeys("locks","toggleLayer");
globalThis.trace=[];
globalThis.keyLayers=keys;
globalThis.readFails=fn=>{try{fn();return false}catch(e){return e.message.includes("No Phoenix server list")}};
globalThis.offline=()=>!guild.isReady() && readFails(guild.getGuildCount);
globalThis.closed=()=>offline() && readFails(guild.getGuilds) && readFails(sorted.getFlattenedGuildIds) &&
    readFails(()=>emoji.getGuildEmojis("1"));
function View() {
    React.useLayoutEffect(()=>keys.add("editor",e=>trace.push("editor:"+e.keyCode)),[]);
    if (!offline() || guild.getGuild("1") || sorted.getFlattenedGuildIds().length ||
        Object.keys(emoji.getGuildEmojis("1")).length) throw Error("Unexpected server data");
    return UI.buildSettingsPanel({settings:[
        {type:"dropdown", name:"Landing", id:"landing", value:Data.load("choice") ?? "a",
            options:[{label:"First",value:"a"},{label:"Second",value:"b"}]}
    ],onChange:(_,id,v)=>Data.save("choice",v)});
}
globalThis.choice=()=>Data.load("choice");
globalThis.mode=0;
module.exports={
    start(){document.body.addEventListener("keydown",e=>trace.push("body:"+e.keyCode))},
    stop(){},
    getSettingsPanel(){
        if (mode===1) { guild.getGuildsArray(); throw Error("refused"); }
        if (mode===2) return React.createElement("div",null,"Local only");
        if (mode===3) guild.getGuilds();
        return React.createElement(View);
    }
};
)CTRL";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    for (int pass=0;pass<2;++pass) {
        compat::JsCompatRuntime runtime(client,{},file);
        if (pass) runtime.enableSettingsOnly();
        else runtime.enableNativePanel();
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        const auto fail=[&](const char* step) {
            std::printf("FAIL guild choices pass=%d %s %ls %ls\n",pass,step,
                runtime.error().c_str(),runtime.lastError().c_str());
            return false;
        };
        if (!runtime.loadStorage(workspace,L"guild-picker") || !runtime.start() ||
            (!pass && !runtime.invokeLifecycle("start"))) return fail("start");
        const auto test=[&](const char* expr){return runtime.debugRun(expr)=="true";};
        const auto open=[&] {
            const auto response=runtime.editSettings({});
            runtime.tick();
            return response.find("\"dialog\":true")!=response.npos && runtime.settingsDialogOpen();
        };
        const auto close=[&] {
            SendMessageW(runtime.keyboardPanel(),WM_CLOSE,0,0);
            runtime.tick();
            return !runtime.settingsDialogOpen() && test("closed() && !keyLayers.locks.length");
        };
        if (!test("closed() && (globalThis.mode=1)===1") || open() || !test("closed()")) return fail("failed getter leaked choices");
        if (!test("(globalThis.mode=2)===2") || !open() ||
            !test("!document.bpDialog.querySelector('.bp-dialog-notice')") || !close()) return fail("local panel");
        if (!test(pass ? "(globalThis.mode=3)===3" : "(globalThis.mode=0)===0") || !open() ||
            !test("document.bpDialog.querySelectorAll('.bp-dialog-notice').length===1 && offline()"))
            return fail("unavailable notice");
        if (pass) {
            if (!test("choice()==='b'") || !close()) return fail("reopened selection");
            continue;
        }
        if (!runtime.shortcut(VK_F8) || !test("trace.join()==='editor:119'")) return fail("layer");
        const auto press=[&](const char* name) {
            if (!focusSetting(runtime,name)) return false;
            dialogKey(runtime,VK_RETURN);
            runtime.tick();
            return true;
        };
        if (!press("Landing") || !press("Second") || !test("choice()==='b'") ||
            !runtime.flushStorage(true)) return fail("choose");
        if (!close() || !runtime.shortcut(VK_F8) || !test("trace.join()==='editor:119,body:119'"))
            return fail("restore");
        if (!runtime.invokeLifecycle("stop")) return fail("stop");
    }
    std::puts("PASS settings server choices, notice, callback failure, shortcut restoration and selection reload");
    return true;
}

inline bool sharedInputs(HWND client,const fs::path& workspace) {
    const auto file=workspace/L"TypedInput.plugin.js";
    std::ofstream(file)<<R"CTRL(/** @name TypedInput */
const {Webpack,React} = new BdApi("TypedInput");
const { Select, SearchableSelect, TextArea, TextInput } = Webpack.getByKeys("Select","SearchableSelect","TextInput","TextArea");
if (Webpack.getByStrings("data-mana-component",'"select"',{searchExports:true})!==Select)
    throw Error("The trigger must resolve to its exported component");
const h=React.createElement;
const opts=[{label:"Numeric",value:7},{label:"Textual",value:"7"},{label:"Locked",value:0,disabled:true}];
globalThis.seen=[];
globalThis.objectValue={kind:1};
globalThis.picker=React.createRef();
function View(){
    const [value,setValue]=React.useState("7");
    const [multi,setMulti]=React.useState(new Set(["7"]));
    return h("div",null,
        h(Select,{"aria-label":"Type",options:opts,value,clearable:true,ref:picker,
            onSelectionChange:v=>{seen.push(v);setValue(v);}}),
        h(Select,{"aria-label":"Types",selectionMode:"multiple",options:opts,value:multi,
            onChange:next=>{if(!(next instanceof Set))throw Error("Expected Set");setMulti(next);seen.push([...next]);}}),
        h(SearchableSelect,{"aria-label":"Search",options:[...opts,{label:"Identity",value:objectValue}],
            onChange:v=>seen.push(v)}),
        h(TextInput,{"aria-label":"Query",maxLength:4,clearable:true,onChange:v=>seen.push(v)}),
        h(TextArea,{"aria-label":"Message",defaultValue:"Before",onChange:v=>seen.push(v)}));
}
module.exports={start(){throw Error("Do not start");},stop(){},getSettingsPanel(){return h(View);}};
)CTRL";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableSettingsOnly();
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    const auto fail=[&](const char* step) {
        std::printf("FAIL shared inputs %s %ls %ls\n",step,runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    };
    if (!runtime.loadStorage(workspace,L"selects") || !runtime.start() ||
        runtime.editSettings({}).find("\"dialog\":true")==std::string::npos) return fail("open");
    runtime.tick();
    const auto press=[&](const char* label) {
        if (!focusSetting(runtime,label)) return false;
        dialogKey(runtime,VK_RETURN);
        runtime.tick();
        return true;
    };
    const auto test=[&](const char* expr) {return runtime.debugRun(expr)=="true";};
    if (!test("document.bpDialog.querySelectorAll('[data-mana-component=select]').length===3 && !!picker.current") ||
        !press("Type") || !press("Numeric") || !test("seen.length===1 && seen[0]===7"))
        return fail("numeric identity");
    if (!press("Clear Type") || !test("seen.at(-1)===null")) return fail("clear");
    if (!press("Types") || !press("Numeric") || !test("JSON.stringify(seen.at(-1))==='[\"7\",7]'") ||
        !press("Textual") || !test("seen.at(-1).length===1 && seen.at(-1)[0]===7") || !press("Types"))
        return fail("multiple with set");
    if (!press("Search") || !press("Search options") || !typeSetting(runtime,L"ident",VK_RETURN) ||
        !press("Identity") || !test("seen.at(-1)===objectValue")) return fail("filtered object");
    if (!press("Query") || !typeSetting(runtime,L"abcdef",VK_RETURN) || !test("seen.at(-1)==='abcd'") ||
        !press("Clear Query") || !test("seen.at(-1)===''")) return fail("text bounds and clear");
    if (!press("Message") || !typeSetting(runtime,L"line\rnext",VK_TAB) ||
        !test("seen.at(-1)==='line\\nnext'")) return fail("multiline");
    std::puts("PASS shared inputs select, controlled sets, filtered object identity, text clear and multiline");
    return true;
}

inline bool editableTables(HWND client,const fs::path& workspace) {
    const auto file=workspace/L"Rows.plugin.js";
    std::ofstream(file)<<R"ROW(/** @name Rows */
const {React:r,Components:c,UI,Data}=new BdApi("Rows");
const h=r.createElement;
const names="Tooltip SettingItem ColorInput DropdownInput KeybindInput NumberInput RadioInput SearchInput SliderInput SwitchInput TextInput SettingGroup Checkbox TableInput ErrorBoundary Text Flex Button KeyboardShortcut Spinner Modal".split(" ");
if(names.some(name=>!c[name]) || c!==BdApi.Components) throw Error("Missing BdApi.Components exports");
const columns={
    enabled:{type:"switch",label:"Active",default:true},
    term:{type:"string",label:"Find",enableWith:"enabled",default:"word"},
    flag:{type:"boolean",label:"Exact"},
    mode:{type:"dropdown",label:"Mode",options:[{label:"Normal",value:0},{label:"Alternate",value:2}]},
    colors:{type:"multiselect",label:"Colors",options:[{label:"Blue",value:7},{label:"Pink",value:"7"}]},
    tags:{type:"array",label:"Tags",default:["one"]}
};
globalThis.calls=0;
globalThis.rows=Data.load("data")??[];
globalThis.section=0;
function save(next){globalThis.rows=next; ++calls; Data.save("data",next);}
function View(){
    const [value,set]=r.useState(rows);
    return h(c.TableInput,{columns:Object.entries(columns).map(([id,column])=>({...column,id})),
        value,onChange:next=>{save(next);set(next);}});
}
function Details(){
    return h(c.Modal,{title:"Preferences",checkboxProps:{note:"Remember",defaultValue:true,
        onChange:next=>globalThis.remember=next},onClose:()=>globalThis.dismissals++,
        onCloseCallback:state=>globalThis.state=state.checked,actions:[
            {label:"Keep",onClick:()=>false},{label:"Save",onClick:async()=>true},
            {label:"Stay",closeOnClick:false},{label:"Reject",onClick:async()=>{throw Error("Invalid row");}}
        ]},h(c.KeyboardShortcut,{keys:["Control","P"]}));
}
globalThis.dismissals=0;
module.exports={start(){throw Error("A settings editor must leave the plugin off");},stop(){},
    getSettingsPanel(){
        if (section===2) return h(Details);
        if (rows.length) return h(View);
        return UI.buildSettingsPanel({settings:[{type:"table",id:"terms",name:"Terms",value:rows,
            columns,itemName:["entry","entries"],addLabel:"Add term"}],
            onChange(group,id,next){if(group!==null || id!=="terms")throw Error("Wrong setting");save(next);}});
    }};
)ROW";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    for (int pass=0;pass<3;++pass) {
        compat::JsCompatRuntime runtime(client,{},file);
        runtime.enableSettingsOnly();
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        const auto fail=[&](const char* step) {
            std::printf("FAIL BetterDiscord components pass %d at %s %ls %ls\n",pass,step,
                runtime.error().c_str(),runtime.lastError().c_str());
            return false;
        };
        if (!runtime.loadStorage(workspace,L"editable-table") || !runtime.start() || !runtime.hasSettings())
            return fail("load");
        if (pass==2) runtime.debugRun("globalThis.section=2");
        if (runtime.editSettings({}).find("\"dialog\":true")==std::string::npos) return fail("open");
        runtime.tick();
        const auto press=[&](const char* label) {
            if (!focusSetting(runtime,label)) return false;
            dialogKey(runtime,VK_RETURN);
            runtime.tick();
            return true;
        };
        const auto test=[&](const char* expr) { return runtime.debugRun(expr)=="true"; };
        if (!pass) {
            if (!press("Add term") || !test("calls===1 && rows.length===1 && rows[0].mode===0 && rows[0].enabled && rows[0].tags[0]==='one'"))
                return fail("add with defaults");
            if (!press("Active, row 1") ||
                !test("!rows[0].enabled && document.bpDialog.querySelector('input').disabled && document.bpDialog.querySelector('input').matches(':disabled')")) return fail("dependency");
            if (!press("Active, row 1") || !press("Find, row 1") ||
                !typeSetting(runtime,L"edited",VK_RETURN) || !test("rows[0].term==='edited'")) return fail("edit text");
            if (!press("Exact, row 1") || !test("rows[0].flag===true")) return fail("boolean");
            if (!press("Mode, row 1") || !press("Alternate") || !test("rows[0].mode===2")) return fail("dropdown");
            if (!press("Colors, row 1") || !press("Blue") || !press("Pink") ||
                !test("rows[0].colors.length===2 && rows[0].colors[0]===7 && rows[0].colors[1]==='7'"))
                return fail("multiple");
            if (!press("Colors, row 1") || !press("Tags, row 1") ||
                !typeSetting(runtime,L"two, one two",VK_RETURN) || !test("rows[0].tags.join(',')==='one,two'"))
                return fail("commit unique tags");
            if (!press("Tags, row 1") || !typeSetting(runtime,L"three",VK_ESCAPE) ||
                !test("rows[0].tags.join(',')==='one,two'") || !press("Remove two from Tags, row 1"))
                return fail("cancel and remove tag");
            if (!press("Duplicate row 1") ||
                !test("rows.length===2 && rows[0]!==rows[1] && rows[0].colors!==rows[1].colors"))
                return fail("duplicate");
            if (!press("Remove one from Tags, row 1") || !press("Move row 1 down") ||
                !test("rows[0].tags.length===1 && rows[1].tags.length===0 && rows[1].term==='edited'"))
                return fail("tags and reorder");
        } else if (pass==1) {
            if (!test("rows.length===2 && rows[1].term==='edited' && rows[1].flag && rows[0].colors[1]==='7'"))
                return fail("restart");
            if (!press("Delete row 1") || !test("rows.length===1 && rows[0].tags.length===0 && calls===1"))
                return fail("controlled array columns");
        } else {
            if (!test("rows.length===1 && state && document.bpDialog.querySelector('kbd').textContent.includes('Control')"))
                return fail("shortcut or checkbox");
            if (!press("Remember") || !test("state===false && remember===false")) return fail("checkbox");
            if (!press("Keep") || !press("Stay") || !press("Reject") ||
                !test("dismissals===0 && document.bpDialog.textContent.includes('Invalid row')"))
                return fail("declined action");
            if (!press("Save") || !test("dismissals===1")) return fail("async action");
        }
        if (!runtime.flushStorage(true)) return fail("storage");
        dialogKey(runtime,VK_ESCAPE);
        if (runtime.settingsDialogOpen() || runtime.keyboardPanel()) return fail("dismiss");
    }
    std::puts("PASS BetterDiscord table and modal controls, typed choices, row changes, restart, keyboard hints and async actions");
    return true;
}

inline bool sharedFormControls(HWND client,const fs::path& workspace) {
    const auto file=workspace/L"ControlGroups.plugin.js";
    std::ofstream(file)<<R"FORM(/** @name ControlGroups */
const {Webpack:w,React:r,Data,UI} = new BdApi("ControlGroups");
UI.showChangelogModal({title:"First run",changes:[{title:"Changes",items:["Release notes"]}]});
const h=r.createElement;
const {Forms,Fields}=w.getBulkKeyed({
    Forms:{filter:w.Filters.byKeys("FormItem","FormText","FormDivider","FormSwitch")},
    Fields:{filter:w.Filters.byKeys("FieldSet","Field","Switch","Stack","RadioGroup")}
});
const Flex=w.getByKeys("Child","Align","Justify",{searchExports:true});
const Button=w.getByKeys("Link","Colors","Sizes",{searchExports:true});
const Slider=w.getModule(w.Filters.byPrototypeKeys("renderMark"),{searchExports:true});
const group=w.getBySource("data-excessive-heading-level");
const renamed=w.Filters.byStrings("z99.value","z99.hideBorder","z99.tooltipNote");
const other=props=>[props.value,props.hideBorder,props.tooltipNote];
if (w.getModule(renamed)!==Fields.SwitchItem || renamed(other) ||
    w.Filters.byStrings("z99.value","z99.hide")(Fields.SwitchItem) ||
    w.Filters.byStrings("z99.style","other.hideBorder")(Fields.SwitchItem) ||
    w.Filters.byStrings("z99.hideBorder")(Fields.SwitchItem) ||
    w.Filters.byStrings("z99.hideBorder","z99.missing")(Fields.SwitchItem))
    throw Error("component props must refer to the same published function parameter");
if (!group || group.Heading!==Fields.Heading || !Slider || Slider!==Fields.Slider ||
    w.getBySource("bp-divider")?.FormDivider!==Forms.FormDivider)
    throw Error("missing component source or exported identity");
function Panel(){
    const [active,set]=r.useState(()=>Data.load("enabled")??false);
    const [selected,select]=r.useState(1);
    return h(Fields.FieldSet,{label:"Editor",contentGap:4},
        h(Forms.FormItem,{title:"System colors",required:true},
            h(Fields.Switch,{checked:active,onChange:value=>{
                Data.save("enabled",value);
                set(value);
            }})),
        h(Forms.FormSwitch,{label:"Inactive",disabled:true,onChange:()=>{throw Error("disabled")}}),
        h(Forms.FormDivider,{gap:6}),
        h(Fields.Heading,{level:7,variant:"heading-sm/medium"},"Controls"),
        h(Fields.SwitchItem,{disabled:true,value:true,note:"Inherited",hideBorder:true},"Pinned"),
        h(Slider,{minValue:0,maxValue:4,initialValue:2,markers:[0,2,4],stickToMarkers:true,
            "aria-label":"Spacing",onMarkerRender:n=>"Level "+n,onValueChange:n=>{globalThis.spacing=n}}),
        h(Fields.RadioGroup,{value:selected,options:[{name:"Left",value:1},{name:"Middle",value:0,disabled:true},{name:"Right",value:2}],
            onChange:option=>{select(option.value); (globalThis.changes??=[]).push(option.value);}}),
        h(Flex,{justify:Flex.Justify.END},
            h(Button.Link,{"aria-label":"Apply",onClick:()=>{globalThis.applied=true;}},"Apply")));
}
module.exports={
    start(){throw Error("This is a disabled editor");}, stop(){},
    getSettingsPanel(){return h(Panel);}
};)FORM";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    for (int pass=0;pass<2;++pass) {
        compat::JsCompatRuntime runtime(client,{},file);
        runtime.enableSettingsOnly();
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        const auto fail=[&](const char* step) {
            std::printf("FAIL shared forms pass %d at %s %ls %ls\n",pass,step,runtime.error().c_str(),runtime.lastError().c_str());
            return false;
        };
        if (!runtime.loadStorage(workspace,L"form-groups") || !runtime.start() ||
            !runtime.hasSettings()) return fail("load");
        const auto response=runtime.editSettings({});
        if (response.find("\"dialog\":true")==std::string::npos) {
            std::printf("form response %s\n",response.c_str());
            return fail("open");
        }
        runtime.tick();
        if (!switchState(runtime,L"System colors",pass!=0) ||
            runtime.debugRun("!!document.bpDialog.querySelector('fieldset')")!="true") return fail("initial controls");
        const auto press=[&](const char* label) {
            if (!focusSetting(runtime,label)) return false;
            dialogKey(runtime,VK_RETURN);
            return true;
        };
        if (!press("System colors") || !switchState(runtime,L"System colors",pass==0)) return fail("toggle");
        const auto here=[&](const char* label) {
            return runtime.debugRun("String(document.activeElement?.props?.['aria-label'])")==label;
        };
        if (!focusSetting(runtime,"Left")) return fail("selected radio tab stop");
        dialogKey(runtime,VK_RIGHT);
        SettingControl left,right;
        if (!here("Right") || !findSetting(runtime,L"Right",right) || !findSetting(runtime,L"Left",left) ||
            right.role!=ROLE_SYSTEM_RADIOBUTTON || !(right.state&STATE_SYSTEM_CHECKED) ||
            (left.state&STATE_SYSTEM_CHECKED)) return fail("radio selection or accessibility");
        dialogKey(runtime,VK_DOWN);
        if (!here("Left")) return fail("radio wrap down");
        dialogKey(runtime,VK_UP);
        if (!here("Right")) return fail("radio wrap up");
        dialogKey(runtime,VK_LEFT);
        if (!here("Left") || runtime.debugRun("changes.join(',')")!="2,1,2,1") return fail("radio callback count");
        dialogKey(runtime,VK_TAB);
        if (!here("Apply")) return fail("single radio group tab stop");
        if (!findSetting(runtime,L"Right",right,true) || runtime.debugRun("changes.join(',')")!="2,1,2,1,2")
            return fail("explicit accessible radio activation");
        if (runtime.debugRun(R"JS((()=>{
                const box=document.bpDialog;
                const heading=box.querySelector(".bp-heading");
                return heading?.tagName==="H6" && String(heading.getAttribute("aria-level"))==="7" &&
                    box.querySelectorAll(".bp-slider-mark").length===3 &&
                    box.querySelector(".bp-slider-mark").textContent==="Level 0";
            })())JS")!="true") return fail("heading or range markers");
        if (!focusSetting(runtime,"Spacing")) return fail("slider focus");
        dialogKey(runtime,VK_RIGHT);
        if (runtime.debugRun("String(globalThis.spacing)")!="4") return fail("snapped slider keyboard");
        if (!press("Apply") || runtime.debugRun("applied")!="true") return fail("button");
        if (!runtime.flushStorage(true)) return fail("save");
        dialogKey(runtime,VK_ESCAPE);
        if (runtime.settingsDialogOpen() || runtime.keyboardPanel()) return fail("dismiss");
    }
    std::puts("PASS shared React forms lookup, nested labels, keyboard switch, radio object, link action and restart");
    return true;
}

// The shared library must work in a live worker and an inactive editor.
// A working dependency prompt alone says nothing about the plugin.
inline bool librarySettings(HWND client,const fs::path& workspace) {
    {
        const auto sample=workspace/L"MenuTools.plugin.js";
        std::ofstream(sample)<<R"JS(/** @name MenuTools */
const { buildPlugin } = BDFDB_Global.PluginUtils;
const [Plugin,Library] = buildPlugin({});
const {MenuItems:M}=Library.LibraryComponents;
const {createItem,createItemId,findItem}=Library.ContextMenuUtils;
module.exports = class extends Plugin {
    onLoad() { globalThis.activeInstance=this; }
    onStart() {
        const id=createItemId(this.name,"Saved entry",3);
        const first=createItem(M.MenuItem,{id,label:"Original"});
        const group=createItem(M.MenuGroup,{children:first});
        const tree={props:{children:[null,group]}};
        const [groups,at]=findItem(tree,{id,group:true});
        const [row,i]=findItem(tree,{label:["Other","Original"]});
        if (id!=="menutools-saved-entry-3" || groups[at]!==group || row[i]!==first) throw Error("Menu lookup");
        row.splice(i,1,createItem(M.MenuItem,{id:"replacement",persisting:true}));
        if (findItem(tree,{id:"replacement"})[1]!==0 || !row[0].props.dontCloseOnAction) throw Error("Menu edit");
        const recursive=[]; recursive.push(recursive);
        if (findItem(recursive,{id})[1]!==-1) throw Error("Menu recursion");
        const {DOMUtils:D,ReactUtils:R,TimeUtils:T,SlateUtils:S}=Library;
        function Row() {}
        Row.displayName="Entry";
        const target=R.createElement(Row,{className:"row blue",checked:false,key:"marker"});
        const model={props:{children:[recursive,{props:{children:target}}]}};
        const query={props:[["className","blue"],"checked"]};
        if (R.findChild(model,query)!==target || R.findChild(model,{key:"marker"})!==target ||
            R.findChild(model,{name:["Entry","Unknown"],all:true}).length!==1 ||
            R.findChild(model,{filter:n=>n===target,depth:1})!==null ||
            R.findParent(model,{type:Row})[1]!==0) throw Error("Component lookup");
        const [parts,idx]=R.findParent(model,query);
        parts.splice(idx,1,first);
        if (R.findChild(model,query) || R.findChild(model,{filter:n=>n===first})!==first)
            throw Error("Component replacement");
        if (S.toTextValue(S.toRichValue("one\n\nthree"))!=="one\n\nthree" || S.toTextValue(recursive)!=="" ||
                    S.toTextValue(new Array(4097))!=="" || S.toTextValue([{children:new Array(4097)},{text:"after"}])!=="")
            throw Error("Rich text");
        const root=D.create('<div class="sheet"><span>content</span><em></em></div>');
        document.body.appendChild(root);
        const label=root.querySelector("span");
        D.addClass(label,"first second");
        if (!D.containsClass(label,"second") || D.getParent(".sheet",label)!==root)
            throw Error("Node lookup");
        label.style.display="flex";
        D.hide(label); D.hide(label); D.show(label);
        D.removeClassFromDOM("first");
        if (D.containsClass(label,"first") || label.style.display!=="flex") throw Error("Node restoration");
        D.remove(root.querySelectorAll("em"),label);
        if (root.querySelector("em") || label.isConnected) throw Error("Child removal");
        D.remove(".sheet");
        if (root.isConnected) throw Error("Root removal");
        D.appendLocalStyle("scope",".sheet { color: red; }");
        if (!document.getElementById("library-style-scope")) throw Error("Style insertion");
        globalThis.pulses=[];
        globalThis.stale=false;
        const delayed=T.timeout((id,token)=>pulses.push(token),2,"ok");
        delayed.pause();
        delayed.resume();
        const cancelled=T.timeout(()=>{globalThis.stale=true},1);
        cancelled.pause();
        T.clear([cancelled]);
        cancelled.resume();
        T.interval((id,n,token)=>{pulses.push(token+n); T.clear(id)},2,"tick");
        globalThis.paused=T.timeout(()=>{globalThis.stale=true},3);
        paused.pause();
        if (T.suppress(()=>{throw Error("expected")},null,{ignoreErrors:true})()!==undefined)
            throw Error("Guarded callback");
        globalThis.started=(globalThis.started||0)+1;
    }
    onTextContextMenu() {}
    onStop() { globalThis.stopped=(globalThis.stopped||0)+1; }
})JS";
        bool registered=false;
        compat::JsCompatRuntime worker(client,{},sample);
        worker.setCommandWindow([&](bool has,bool){ registered=has; });
        worker.enableNativePanel();
        if (!worker.start() || registered ||
            worker.debugRun("activeInstance.modulePatches={after:['Channel']};true")!="true" ||
            worker.invokeLifecycle("start") || registered ||
            worker.lastError().find(L"component patches")==std::wstring::npos ||
            worker.debugRun("delete activeInstance.modulePatches; !globalThis.started")!="true") return false;
        for (int i=0;i<2;++i) {
            if (!worker.invokeLifecycle("start") || !registered || !pumpPanel(worker,30)) {
                std::printf("FAIL library helpers start %.160ls\n",worker.lastError().c_str());
                return false;
            }
            worker.tick();
            // One action stays registered after its sibling field patch
            // is removed. Neither the old editor nor a queued update may
            // change the still-open draft through a retained callback.
            if (worker.debugRun(R"JS((() => {
                const fields=BdApi.Webpack.getByKeys("ChannelTextAreaContainer","ChannelTextAreaEditor");
                globalThis.dropEditor=BdApi.Patcher.before("FieldTrial",fields,"ChannelTextAreaEditor",
                    (_,args)=>{globalThis.oldOnChange=args[0].onChange});
                return typeof dropEditor==="function";
            })())JS")!="true") { std::puts("FAIL field patch registration"); return false; }
            const auto opened=worker.commandView(R"({"openDraft":true,"reviewedText":"retained"})");
            if (opened.find("\"dialog\":true")==opened.npos || !pumpPanel(worker,50) ||
                worker.debugRun(R"JS(typeof oldOnChange==="function" && !!document.bpDialog)JS")!="true") {
                std::puts("FAIL field patch rendering");
                return false;
            }
            if (worker.debugRun("dropEditor();oldOnChange(null,'immediate');BdApi.Patcher.getPatchesByCaller('FieldTrial').length===0")!="true") {
                std::puts("FAIL removing field patch");
                return false;
            }
            worker.tick();
            if (!registered || !pumpPanel(worker,50)) { std::puts("FAIL missing menu after removing patch"); return false; }
            const auto fieldState=[&] { return worker.debugRun(R"JS((() => {
                const field=document.bpDialog?.querySelector("textarea");
                return JSON.stringify([field?.value,field?.props.value,field===document.bpEditorPreview?.field]);
            })())JS"); };
            const auto before=fieldState();
            if (worker.debugRun("oldOnChange(null,'stale');true")!="true" || !pumpPanel(worker,35)) {
                std::puts("FAIL running retired edit callback");
                return false;
            }
            const auto after=fieldState();
            if (before!=R"(["retained","retained",true])" || after!=before) {
                std::printf("FAIL retired patch before %.48s after %.48s\n",before.c_str(),after.c_str());
                return false;
            }
            dialogKey(worker,VK_ESCAPE);
            if (!pumpPanel(worker,35) || worker.keyboardPanel()) return false;
            if (worker.debugRun("!stale && pulses.sort().join()==='ok,tick0'")!="true" ||
                worker.debugRun(R"JS(
                    BDFDB_Global.PluginUtils.buildPlugin({})[1].TimeUtils.interval(()=>{globalThis.stale=true},10);
                    true
                )JS")!="true" || !worker.invokeLifecycle("stop") || registered ||
                worker.debugRun("paused.resume(); !document.getElementById('library-style-scope')")!="true" ||
                !pumpPanel(worker,30)) return false;
            worker.tick();
            if (worker.debugRun("!stale")!="true") return false;
        }
        if (worker.debugRun("started===2 && stopped===2")!="true") return false;
        std::puts("PASS shared library helpers, React child lists, DOM ownership, retired field patches, timers and repeat cleanup");
        worker.stop();
    }
    const auto source=workspace/L"Sections.plugin.js";
    std::ofstream(source)<<R"JS(/** @name Sections */
if (!globalThis.BDFDB_Global?.started) {
    module.exports={start(){globalThis.ordinary=true;},stop(){}};
} else {
    const [Base,L]=BDFDB_Global.PluginUtils.buildPlugin({});
    const C=L.LibraryComponents, el=L.ReactUtils.createElement;
    module.exports=class extends Base {
        onLoad() {
            globalThis.instance=this;
            globalThis.data=L.DataUtils;
            globalThis.lang=L.LanguageUtils;
            globalThis.obj=L.ObjectUtils;
            this.defaults={display:{compact:{value:false},tools:{nested:{value:true}}},keys:{open:{value:[]}}};
        }
        onStart(){throw Error("Disabled plugins must not start");}
        getSettingsPanel() {
            return L.PluginUtils.createSettingsPanel(this,{children:()=>[
                el(C.SettingsSaveItem,{type:"Switch",plugin:this,keys:["display","compact"],
                    label:"Compact view",value:this.settings.display.compact}),
                el(C.SettingsSaveItem,{type:"Switch",plugin:this,keys:["display","tools","nested"],
                    label:"Nested",value:this.settings.display.tools.nested}),
                el(C.SettingsSaveItem,{type:"Switch",plugin:this,keys:["display","missing"],
                    label:"Invalid path",value:false}),
                el(C.KeybindRecorder,{label:"Open shortcut",value:this.settings.keys.open,reset:true,
                    onChange:keys=>data.save(keys,this,"keys","open")}),
                el(C.SettingsList,{data:[{key:"row",label:"Options",selected:false}],settings:["selected"],
                    onCheckboxChange:(value,cell)=>{globalThis.toggled=[value,cell.props.cardId,cell.props.settingId];}}),
                el(C.DateInput,{label:"Timestamp",onChange:v=>{globalThis.stamp=v;}}),
                el(C.TextElement,null,"Phrases"),
                el(C.ListInput,{items:data.load(this,"labels","words") ?? ["first"],placeholder:"Add label",
                    onChange:words=>{data.save(words,this,"labels","words");globalThis.edits=(globalThis.edits??0)+1;}}),
                el(C.TooltipContainer,{text:"Clear"},
                    el(C.Button,{"aria-label":"Reset labels",onClick:()=>{
                        data.remove(this,"labels","words");
                        L.ReactUtils.forceUpdate(this);
                    }},el(C.SvgIcon,{name:C.SvgIcon.Names.TRASH})))
            ]});
        }
    };
})JS";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    {
        compat::JsCompatRuntime ordinary(client,{},source);
        // A dependency prompt cannot count as a working plugin. An editor
        // with no live extension point remains usable while disabled.
        if (!ordinary.start() || ordinary.usesEditorLibrary() || ordinary.invokeLifecycle("start") ||
            ordinary.debugRun("!globalThis.ordinary")!="true" ||
            ordinary.lastError().find(L"No supported native connection")==std::wstring::npos) return false;
    }
    // The importer must write the same key the original library editor
    // reads. A direct BdApi record of the same name remains independent.
    addon::Store(workspace).insertMissing({{L"js:section-case",{
        {R"(D["Sections","BDFDB/display"])",R"({"compact":false,"tools":{"other":4},"future":27})"},
        {R"(D["Sections","display"])",R"({"compact":true})"}
    }}});
    for (int pass=0;pass!=3;++pass) {
        compat::JsCompatRuntime runtime(client,{},source);
        runtime.enableSettingsOnly();
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        const auto fail=[&](const char* step) {
            std::printf("FAIL library settings pass %d at %s %ls %ls\n",pass,step,runtime.error().c_str(),
                runtime.lastError().c_str());
            return false;
        };
        const auto check=[&](const char* expression){return runtime.debugRun(expression)=="true";};
        const auto activate=[&](const char* name){
            if (!focusSetting(runtime,name)) return false;
            dialogKey(runtime,VK_RETURN);
            return true;
        };
        if (!runtime.loadStorage(workspace,L"section-case") || !runtime.start() ||
            !runtime.usesEditorLibrary() || !runtime.hasSettings()) return fail("load");
        if (!pass && !check(R"JS((()=>{
            let denied=0;
            for (const key of ["__proto__", "constructor", "prototype"]) {
                try { data.save(1,instance,"display",key); } catch { ++denied; }
            }
            try { data.save(1,{},"display"); } catch { ++denied; }
            return denied===4 && data.load(instance,"display","future")===27 &&
                data.get(instance,"display","compact")===false && data.get(instance,"display").tools.nested &&
                data.get(instance).display.tools.nested && data.get(instance,"missing","name")===null &&
                BdApi.Data.load("Sections","display").compact===true;
        })())JS")) return fail("ownership");
        if (!pass && !check(R"JS((()=>{
            const input={x:{value:false},y:{value:3},z:null};
            return lang.LanguageStringsCheck.FRIENDS && !lang.LanguageStringsCheck.UNSUPPORTED &&
                !lang.LanguageStringsCheck.toString && lang.LibraryStringsCheck.ascending &&
                lang.LibraryStrings.descending==="Descending" && lang.LanguageStrings.GROUPS==="Groups" &&
                obj.is(input) && !obj.is([]) && !obj.is(new Set()) && obj.isEmpty(null) &&
                obj.get({data:[input]},"data.0.x.value")===false && obj.get(input,"a.b")===null &&
                obj.get(input,"constructor.name")===null && obj.map(input,"value").y===3 &&
                obj.filter(input,k=>k==="x",true).x===input.x && obj.filter(input,v=>v?.value===3).y===input.y &&
                Object.keys(obj.extract(input,["z","x"])).join()==="x" && obj.copy(input)!==input &&
                !obj.exclude(input,["x"]).x && input.x.value===false;
        })())JS")) return fail("language and object lookups");
        if (runtime.editSettings({}).find("\"dialog\":true")==std::string::npos) return fail("open");
        runtime.tick();
        if (!switchState(runtime,L"Compact view",pass==1)) return fail("initial state");
        if (!pass) {
            if (!activate("Invalid path") || !switchState(runtime,L"Invalid path",false) ||
                !check("!Object.hasOwn(data.load(instance,'display'),'missing')")) return fail("rollback");
            if (!activate("Compact view") || !activate("Nested") ||
                !check("instance.SettingsUpdated && instance.settings.display.compact && !instance.settings.display.tools.nested"))
                return fail("update");
            if (!activate("Open shortcut")) return fail("shortcut");
            const auto field=testEdit(runtime,HOTKEY_CLASSW);
            if (!field) return fail("recorder");
            SendMessageW(field,HKM_SETHOTKEY,MAKEWORD('J',HOTKEYF_CONTROL|HOTKEYF_SHIFT),0);
            SendMessageW(field,WM_KEYDOWN,VK_RETURN,0);
            runtime.tick();
            if (!check("data.load(instance,'keys','open').join()==='17,16,74'")) return fail("key codes");
            if (!activate("selected") || !check("toggled.join()==='true,row,selected'")) return fail("list");
            if (!activate("Date") || !typeSetting(runtime,L"$yyyy/$mm/$dd",VK_RETURN) ||
                !check("stamp.dateString==='$yyyy/$mm/$dd'")) return fail("format");
            if (!activate("Add label")) return fail("focus new label");
            if (!typeSetting(runtime,L"next value",VK_RETURN) ||
                !check("edits===1 && data.load(instance,'labels','words').join()==='first,next value'"))
                return fail("add label");
            if (!activate("Add label")) return fail("refocus");
            if (!typeSetting(runtime,L"next value",VK_TAB)) return fail("commit duplicate");
            if (!check("edits===1")) return fail("deduplicate label");
            if (!activate("Remove first") ||
                !check("edits===2 && data.load(instance,'labels','words').join()==='next value'"))
                return fail("remove label");
        } else if (pass==1) {
            if (!check("instance.settings.keys.open[2]===74 && !instance.settings.display.tools.nested && "
                       "data.load(instance,'display','future')===27 && data.load(instance,'display','tools').other===4"))
                return fail("reopen");
            if (!focusSetting(runtime,"Remove next value") || !activate("Reset labels") ||
                !focusSetting(runtime,"Remove first") || !check("data.load(instance,'labels','words')===undefined"))
                return fail("list reset and refresh");
            if (!check("data.remove(instance,'display','compact')===undefined")) return fail("reset");
        } else if (!check("!instance.settings.display.compact && !instance.settings.display.tools.nested"))
            return fail("reset persisted");
        SendMessageW(runtime.keyboardPanel(),WM_CLOSE,0,0);
        runtime.tick();
        if (runtime.keyboardPanel() || runtime.settingsDialogOpen() || !runtime.flushStorage(true))
            return fail("close");
        runtime.stop();
    }
    std::puts("PASS inactive library editor changes, reset, shortcut, date, list, rollback and storage isolation");
    return true;
}

inline bool betterDiscordSettings(HWND client,const fs::path& workspace) {
    const auto source=workspace/L"Settings.plugin.js";
    std::ofstream(source) << R"JS(
        /** @name Panel test */
        const api=new BdApi("Panel test");
        const h=api.React.createElement, C=api.Components;
        const choice=Object.freeze({nested:42});
        globalThis.events=[];
        globalThis.mode="standard";
        globalThis.count=0;
        function Controls() {
            const [active,set]=api.React.useState(false);
            return h(C.Flex,{direction:C.Flex.Direction.VERTICAL,style:{gap:"5px"}},
                h(C.Text,{strong:true,size:C.Text.Sizes.SIZE_16},"Example"),
                h(C.SettingItem,{name:"Controlled"},h(C.SwitchInput,{
                    "aria-label":"Custom switch",value:active,onChange(next){events.push(next);set(next);}
                })),
                h(C.Checkbox,{label:"Checkbox",defaultValue:false,onChange(value){events.push("box:"+value);}}),
                h(C.NumberInput,{"aria-label":"Custom number",defaultValue:50,min:10,max:90,
                    onChange(value){events.push(typeof value+":"+value);}}),
                h(C.Button,{"aria-label":"Apply",color:C.Button.Colors.GREEN,
                    onClick:()=>events.push(active?"enabled":"disabled")},"Apply"),
                api.UI.buildSettingItem({type:"text",id:"nested",name:"Local",value:"before",
                    onChange(text){events.push(text);}}));
        }
        module.exports=Object.freeze(new class {
            #opened=0;
            start() { if (C!==BdApi.Components) throw Error("Component identity"); }
            stop() { events.push("stop"); }
            getSettingsPanel() {
                count=++this.#opened;
                if (mode==="throw") throw Error("Example rejected");
                if (mode==="unsupported") return {invalid:true};
                if (mode==="form") return '<div id="form"><label><input type="checkbox" onchange="events.push(this.checked)">Allow &amp; remember</label>' +
                    '<input type="checkbox" aria-label="Cancel" onclick="event.preventDefault()" onchange="events.push(404)">' +
                    '<input name="Nick" value="initial" onchange="events.push(event.target.value)">' +
                    '<textarea aria-label="Notes" onchange="events.push(event.target.value)">First&#10;&lt;line&gt;</textarea>' +
                    '<button onclick="events.push(this.parentNode.id)">Confirm</button>' +
                    '<select name="Speed"><option value="10">Slow</option><option selected value="25">Fast</option></select></div>';
                if (mode==="radios") return '<form><fieldset><legend>Size</legend>' +
                    '<label><input type="radio" name="size" id="small" checked value="small" onchange="events.push(this.value)">Small</label>' +
                    '<label><input type="radio" name="size" checked id="large" value="large">Large</label>' +
                    '<label><input type="radio" name="size" disabled>Locked</label>' +
                    '<label><input type="radio" name="size" id="other" onclick="event.preventDefault()" onchange="events.push(404)">Other</label>' +
                    '</fieldset><fieldset disabled><input type="search" name="Unused"></fieldset></form>' +
                    '<form><label><input type="radio" name="size" id="separate" checked>Separate</label>' +
                    '<input type="search" name="Filter" onchange="events.push(this.value)">' +
                    '<input type="date" name="Day" value="2026-01-20" onchange="events.push(this.value)"></form>';
                if (mode==="dynamic") return '<button onclick="' + ['events','push(12)'].join('.') + '">Test</button>';
                if (mode==="invalid") return "<div><script>events.push(42)</script></div>";
                if (mode==="broken") return "<div><input type='checkbox'>";
                if (mode==="html") {
                    const node=globalThis.rootNode=api.DOM.createElement("div");
                    const button=api.DOM.createElement("button",{"aria-label":"Original node",textContent:"Original"});
                    button.addEventListener("click",()=>{events.push("element");button.textContent="Done";});
                    node.append(button);
                    return node;
                }
                if (mode==="choices") {
                    const template=document.createElement("template");
                    template.innerHTML='<div><select aria-label="Quality"><option value="quiet">Quiet</option>'+
                        '<option disabled>Unavailable</option><option value="bright">Bright</option></select></div>';
                    const list=globalThis.quality=template.content.querySelector("select");
                    globalThis.qualityEvents=[];
                    list.oninput=e=>qualityEvents.push("input:"+e.target.value);
                    template.content.firstElementChild.addEventListener("change",e=>qualityEvents.push("change:"+e.target.value));
                    return template.content.firstElementChild;
                }
                if (mode==="prompt") return h("div",{id:"prompt"},
                    h("input",{type:"text","aria-label":"Prompt",placeholder:"Example",
                        style:{background:"#000",color:"#00ff00",height:"36px",fontSize:"18px"}}));
                if (mode==="custom") return h(Controls);
                return BdApi.UI.buildSettingsPanel({
                    settings:[
                        Object.freeze({type:"switch",id:"same",name:"Root",value:false,
                            onChange(v){events.push("item:"+v);api.Data.save("enabled",v);}}),
                        {type:"switch",id:"same",name:"Sibling",value:true},
                        {type:"dropdown",id:"select",name:"Select",value:null,enableWith:"same",
                            options:[{label:"Exact",value:choice}]},
                        {type:"category",id:"advanced",name:"Details",shown:false,collapsible:true,settings:[
                            {type:"switch",id:"same",name:"Nested",value:false},
                            {type:"switch",id:"extra",name:"Extra",value:false,disableWith:"same"},
                            {type:"text",id:"skip",name:"Hidden",hidden:true}
                        ]}
                    ],
                    getDrawerState(id,initial){events.push("read:"+id+":"+initial);return true;},
                    onDrawerToggle(id,shown){events.push("drawer:"+id+":"+shown);},
                    onChange(group,id,next){events.push([String(group),id,next===choice?"identity":next].join("/"));}
                });
            }
        });
    )JS";
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client,{},source);
    runtime.enableNativePanel();
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    const auto fail=[&](const char* stage) {
        std::printf("FAIL BD settings %s %ls %ls %s\n",stage,runtime.error().c_str(),runtime.lastError().c_str(),
            runtime.debugRun("JSON.stringify([count,events,document.activeElement?.props?.['aria-label']])").c_str());
        return false;
    };
    const auto check=[&](const char* expression) {return runtime.debugRun(expression)=="true";};
    RECT r{};
    const auto open=[&] {
        const auto response=runtime.editSettings({});
        return response.find("\"dialog\":true")!=response.npos && centeredDialog(runtime,client,560,r);
    };
    const auto activate=[&](const char* label) {
        if (!focusSetting(runtime,label)) return false;
        dialogKey(runtime,VK_RETURN);
        return true;
    };
    if (!runtime.loadStorage(workspace,L"settings-case") || !runtime.start() ||
        !runtime.invokeLifecycle("start") || !runtime.flushStorage(true) || !runtime.hasSettings()) return false;
    runtime.setClientWindowResolver([] {return HWND{};});
    if (runtime.editSettings({}).find("Open Phoenix")==std::string::npos || !check("count===0")) return fail("offline");
    runtime.setClientWindowResolver([client] {return client;});
    if (!open() || !open() || !check("count===1 && events.join()==='read:advanced:false'")) return fail("lazy");
    SettingControl control;
    if (findSetting(runtime,L"Select",control) || findSetting(runtime,L"Extra",control) ||
        findSetting(runtime,L"Hidden",control) || !activate("Root") ||
        !check("events.slice(-2).join() === 'item:true,null/same/true' && BdApi.Data.load('Panel test','enabled') === true"))
        return fail("switch order and dependencies");
    if (!activate("Sibling") || !check("events.at(-1)==='null/same/false'") ||
        !switchState(runtime,L"Root",true) || !switchState(runtime,L"Sibling",false))
        return fail("duplicate setting identity");
    if (!activate("Select") || !activate("Exact") || !check("events.at(-1)==='null/select/identity'"))
        return fail("option object identity");
    if (!activate("Nested") || !findSetting(runtime,L"Extra",control) || !check("events.at(-1)==='advanced/same/true'"))
        return fail("group scope");
    if (!activate("Details") || findSetting(runtime,L"Extra",control) || !check("events.at(-1)==='drawer:advanced:false'"))
        return fail("drawer");
    dialogKey(runtime,VK_ESCAPE);
    if (dialogShade(client) || !check("(document.head.childNodes.length===1 && document.head.firstChild.tagName==='LINK')")) return fail("styles");
    runtime.debugRun("mode='throw'");
    if (runtime.editSettings({}).find("Example rejected")==std::string::npos ||
        !check("count===2 && !document.bpDialog")) return fail("throwing panel");
    runtime.debugRun("mode='unsupported'");
    if (runtime.editSettings({}).find("cannot display")==std::string::npos ||
        !check("count===3 && !document.bpDialog")) return fail("unsupported panel");
    runtime.debugRun("mode='html'");
    if (!open() || !check("rootNode.isConnected && document.bpDialog.contains(rootNode)") ||
        !activate("Original node") || !check("events.at(-1)==='element' && rootNode.firstChild.textContent==='Done'"))
        return fail("DOM listener");
    dialogKey(runtime,VK_ESCAPE);
    if (!check("!rootNode.isConnected && !rootNode.parentNode")) return fail("DOM detach");
    runtime.debugRun("mode='choices'");
    if (!open() || !findSetting(runtime,L"Quality",control) || !focusSetting(runtime,"Quality"))
        return fail("template dropdown");
    dialogKey(runtime,VK_DOWN);
    if (!check("quality.selectedIndex===2 && qualityEvents.slice(-2).join()==='input:bright,change:bright'"))
        return fail("skip disabled choice");
    dialogKey(runtime,VK_HOME);
    if (!check("quality.value==='quiet' && qualityEvents.slice(-2).join()==='input:quiet,change:quiet'"))
        return fail("keyboard choice");
    dialogKey(runtime,VK_RETURN);
    if (!check("document.popup?.owner===quality && document.popup.bpAnchor?.length===3"))
        return fail("anchored choice menu");
    const auto firstMenu=popupFor(runtime.keyboardPanel());
    if (!firstMenu || !check("document.popup.textContent.includes('Bright')")) return fail("visible choice list");
    SendMessageW(firstMenu,WM_KEYDOWN,VK_END,0);
    SendMessageW(firstMenu,WM_KEYDOWN,VK_RETURN,0);
    runtime.tick();
    if (!pumpPanel(runtime,32) || IsWindow(firstMenu) || !check(
        "quality.value==='bright' && qualityEvents.length===6 && qualityEvents.slice(-2).join()==='input:bright,change:bright'"))
        return fail("change from keyboard popup");
    if (!activate("Quality")) return fail("reopen choice list");
    const auto secondMenu=popupFor(runtime.keyboardPanel());
    if (!secondMenu) return fail("reopened choice list");
    chooseMenuItem(runtime,secondMenu,32,20);
    if (!pumpPanel(runtime,32) || IsWindow(secondMenu) || !check(
        "quality.value==='quiet' && qualityEvents.length===8 && qualityEvents.slice(-2).join()==='input:quiet,change:quiet'"))
        return fail("change from pointer popup");
    dialogKey(runtime,VK_ESCAPE);
    if (!check("!quality.isConnected && !document.popup")) return fail("detach template field");
    runtime.debugRun("mode='prompt'");
    if (!open()) return fail("placeholder panel");
    const auto promptInk=[&](const std::string& css) {
        runtime.setPanelCss(css);
        runtime.tick();
        std::vector<uint8_t> pixels;
        int width{},height{};
        SettingControl field;
        if (!findSetting(runtime,L"Prompt",field) || !runtime.paintCompositorSurface(pixels,width,height))
            return -1;
        const auto& box=field.box;
        if (box.left<0 || box.top<0 || box.right>width || box.bottom>height || box.right-box.left<40) return -2;
        int red{},green{},blue{};
        for (int y=box.top+2;y<box.bottom-2;++y) for (int x=box.left+1;x<box.right-1;++x) {
            const auto* c=&pixels[(static_cast<size_t>(y)*width+x)*4];
            if (c[2]>128 && c[1]<48 && c[0]<48) ++red;
            if (c[1]>128 && c[2]<48 && c[0]<48) ++green;
            if (c[0]>128 && c[1]<48 && c[2]<48) ++blue;
        }
        return (red>=8 ? 1 : 0) | (green>=8 ? 2 : 0) | (blue>=8 ? 4 : 0);
    };
    const std::string promptCss="#prompt{--hint:#ff0000}"
        "#prompt input{font-family:'Absent Font',Consolas,monospace;font-weight:bold;font-style:italic}"
        "#prompt input::placeholder{color:var(--hint);background:#0000ff;display:none;font-family:Arial;font-style:normal;font-weight:normal}"
        "button,::placeholder{color:#0000ff}";
    const int standard=promptInk(promptCss);
    if (standard!=1) {
        std::printf("FAIL placeholder ink %d\n",standard);
        return fail("placeholder color and rule isolation");
    }
    if (promptInk("input::-webkit-input-placeholder{color:#0000ff}")!=4 ||
        promptInk("input::-moz-placeholder{color:#ff0000}")!=1 ||
        promptInk("#prompt ::placeholder{color:#0000ff!important}input::placeholder{color:#ff0000}")!=4 ||
        promptInk("")!=2 || promptInk(promptCss)!=1) return fail("placeholder cascade or removal");
    if (!activate("Prompt")) return fail("focus styled field");
    const auto focusedField=testEdit(runtime);
    LOGFONTW fieldFont{};
    if (!focusedField || GetObjectW(reinterpret_cast<HFONT>(SendMessageW(focusedField,WM_GETFONT,0,0)),
                                    sizeof(fieldFont),&fieldFont)!=sizeof(fieldFont) ||
        std::wcscmp(fieldFont.lfFaceName,L"Consolas") || fieldFont.lfHeight!=-18 ||
        fieldFont.lfWeight!=FW_BOLD || !fieldFont.lfItalic) {
        std::printf("FAIL native input font %ls height=%ld weight=%ld italic=%u\n",
            fieldFont.lfFaceName,fieldFont.lfHeight,fieldFont.lfWeight,static_cast<unsigned>(fieldFont.lfItalic));
        return false;
    }
    if (!typeSetting(runtime,L"Example",VK_RETURN) || promptInk(promptCss)!=2 ||
        !check("document.bpDialog.querySelector('input').value==='Example'")) return fail("entered value style");
    runtime.setPanelCss("");
    dialogKey(runtime,VK_ESCAPE);
    if (dialogShade(client)) return fail("placeholder modal retirement");
    std::puts("PASS BetterDiscord placeholder cascade native text entry and removal with resolved font");
    FrameReceiver formFrames;
    if (!formFrames.listen(client)) return fail("form listener");
    runtime.debugRun("mode='form'");
    if (!open() || !formFrames.capture(client,dialogImage(runtime.keyboardPanel()),runtime.keyboardPanel()))
        return fail("connected form frame");
    const auto formInput=runtime.keyboardPanel();
    if (!check("document.querySelector('select').value==='25'") ||
        !activate("Allow & remember") || !check("events.at(-1)===true && events.at(-2)==='element'") ||
        !activate("Cancel") || !check("events.at(-1)===true && !document.activeElement.checked") ||
        !check("document.querySelector('textarea').value==='First\\n<line>'") ||
        !activate("Nick")) return fail("native HTML settings activation");
    const auto nickname=testEdit(runtime);
    formFrames.reader->acknowledge(GetTickCount64());
    runtime.tick();
    DWORD cloak{};
    if (!nickname || testEdit(runtime)!=nickname || runtime.keyboardPanel()!=formInput ||
        FAILED(DwmGetWindowAttribute(dialogImage(formInput),DWMWA_CLOAKED,&cloak,sizeof(cloak))) ||
        !(cloak&DWM_CLOAKED_APP)) return fail("editor changed during handoff");
    // Use real EDIT messages. A selection must not commit the draft, expose
    // another window or require rerendering from inside a window procedure.
    if (!check(R"test((() => {
        const field = document.activeElement;
        const sel = document.getSelection();
        globalThis.selectionLog = [];
        globalThis.sel = sel;
        globalThis.listener = () => selectionLog.push(document.getSelection()?.toString()?.length ?? 0);
        document.addEventListener("selectionchange", listener);
        field.addEventListener("select", () => selectionLog.push("select"), {once:true});
        return sel === window.getSelection() && sel === getSelection() && sel.type === "Range" &&
            sel.rangeCount === 1 && !sel.isCollapsed && sel.anchorNode === field && sel.focusNode === field &&
            String(sel) === "initial" && field.selectionStart === 0 && field.selectionEnd === 7;
    })())test")) return fail("field selection on activation");
    SendMessageW(nickname,EM_SETSEL,1,3);
    SendMessageW(nickname,EM_SETSEL,1,5);
    if (!check("selectionLog.length===0")) return fail("selection reentrancy");
    runtime.tick();
    if (!check("String(sel)==='niti' && sel.anchorOffset===1 && sel.focusOffset===5 && "
               "selectionLog.join(',')==='4,select' && document.activeElement.value==='initial'"))
        return fail("coalesced field selection");
    SendMessageW(nickname,EM_SETSEL,1,5);
    runtime.tick();
    if (!check("selectionLog.length===2")) return fail("duplicate selection");
    SendMessageW(nickname,EM_SETSEL,4,4);
    runtime.tick();
    if (!check("sel.type==='Caret' && sel.isCollapsed && sel.rangeCount===1 && String(sel)==='' && "
               "selectionLog.join(',')==='4,select,0'")) return fail("collapsed field selection");
    const auto matchesRange=[](HWND field,DWORD first,DWORD last) {
        DWORD a{},b{};
        SendMessageW(field,EM_GETSEL,reinterpret_cast<WPARAM>(&a),reinterpret_cast<LPARAM>(&b));
        return a==first && b==last;
    };
    if (!check(R"test((() => {
        const field = document.activeElement;
        globalThis.earlierField=field;
        field.setSelectionRange(3,5);
        field.setSelectionRange(1,4,"backward");
        return document.bpSetFieldRange===undefined && !document.body.setSelectionRange &&
            field.selectionStart===1 && field.selectionEnd===4 && field.selectionDirection==="backward" &&
            sel.anchorOffset===4 && sel.focusOffset===1 && String(sel)==="nit" && selectionLog.length===3;
    })())test") || !matchesRange(nickname,1,4)) return fail("programmatic native range");
    runtime.tick();
    if (!check("selectionLog.join(',')==='4,select,0,3' && sel.anchorOffset===4 && sel.focusOffset===1"))
        return fail("programmatic range dispatch");
    if (!check(R"test((() => {
        const field=document.activeElement;
        field.selectionStart=6;
        if (!sel.isCollapsed || field.selectionEnd!==6) return false;
        field.selectionEnd=1;
        if (field.selectionStart!==1 || field.selectionEnd!==1) return false;
        field.setSelectionRange(9,2);
        if (sel.focusOffset!==2 || !sel.isCollapsed) return false;
        field.select();
        field.selectionDirection="forward";
        return String(sel)==="initial" && sel.focusOffset===7 && field.selectionStart===0 &&
            field.selectionEnd===7 && field.selectionDirection==="forward";
    })())test") || !matchesRange(nickname,0,7)) return fail("programmatic field endpoints");
    runtime.tick();
    if (!check("selectionLog.join(',')==='4,select,0,3,7'")) return fail("coalesced script edits");
    // Dragging moves the input window before the next JS turn. The EDIT
    // must keep its exact offset without running a single plugin callback.
    RECT formBox{},fieldBox{};
    if (!GetWindowRect(formInput,&formBox) || !GetWindowRect(nickname,&fieldBox)) return fail("field bounds");
    const auto ticks=runtime.tickCount();
    for (int delta:{25,-12,37,0}) {
        RECT shifted=fieldBox,now{};
        OffsetRect(&shifted,delta,-delta);
        if (!SetWindowPos(formInput,nullptr,formBox.left+delta,formBox.top-delta,0,0,
                SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOZORDER) ||
            !GetWindowRect(nickname,&now) || !EqualRect(&now,&shifted) || runtime.tickCount()!=ticks)
            return fail("field position without tick");
    }
    formFrames.reader->acknowledge(0);
    runtime.tick();
    if (testEdit(runtime)!=nickname || runtime.keyboardPanel()!=formInput || !formFrames.reader->closed() ||
        !typeSetting(runtime,L"Ada",VK_RETURN) || !check("events.at(-1)==='Ada'") ||
        !check("sel.type==='None' && sel.rangeCount===0 && !sel.anchorNode && String(sel)===''") ||
        !activate("Notes")) return fail("native HTML settings");
    const auto notes=testEdit(runtime);
    if (!notes) return fail("textarea field");
    // Win32 counts CRLF, plugins count LF, and both count UTF-16 code units.
    if (!SetWindowTextW(notes,L"a\r\n\U0001F44Bbc")) return fail("textarea draft");
    SendMessageW(notes,EM_SETSEL,3,6);
    runtime.tick();
    if (!check("String(sel)==='\\uD83D\\uDC4Bb' && sel.anchorOffset===2 && sel.focusOffset===5 && "
               "document.activeElement.selectionStart===2 && document.activeElement.selectionEnd===5 && "
               "document.activeElement.value==='First\\n<line>' && events.at(-1)==='Ada'"))
        return fail("textarea selection units");
    if (!check(R"test((() => {
        earlierField.select();
        if (earlierField.selectionStart!==null || sel.anchorOffset!==2 || sel.focusOffset!==5) return false;
        const field=document.activeElement;
        field.setSelectionRange(2,4,"forward");
        return String(sel)==="\uD83D\uDC4B" && sel.focusOffset===4 && field.selectionStart===2 &&
            field.value==="First\n<line>" && events.at(-1)==="Ada";
    })())test") || !matchesRange(notes,3,5)) return fail("active multiline rollover and astral selection");
    runtime.tick();
    if (!check("document.activeElement.setSelectionRange(1,99999); String(sel)==='\\n\\uD83D\\uDC4Bbc'") ||
        !matchesRange(notes,1,7)) return fail("range clamp to in-progress text");
    runtime.tick();
    SendMessageW(notes,EM_SETSEL,0,3);
    runtime.tick();
    if (!check("String(sel)==='a\\n' && sel.focusOffset===2")) return fail("textarea selection newlines");
    SendMessageW(notes,WM_KEYDOWN,VK_ESCAPE,0);
    runtime.tick();
    if (!check("!sel.rangeCount && sel.isCollapsed && !sel.focusNode && events.at(-1)==='Ada' && "
               "document.querySelector('textarea').value==='First\\n<line>'")) return fail("cancel selection");
    runtime.debugRun("document.removeEventListener('selectionchange',listener);globalThis.savedSize=selectionLog.length");
    if (!activate("Notes") || !typeSetting(runtime,L"one\rtwo",VK_TAB) || !check("events.at(-1)==='one\\ntwo'") ||
        !check("!sel.rangeCount && selectionLog.length===savedSize") ||
        !activate("Confirm") || !check("events.at(-1)==='form'")) return fail("native HTML settings");
    dialogKey(runtime,VK_ESCAPE);
    if (IsWindow(nickname) || dialogShade(client)) return fail("editor retirement");
    std::puts("PASS native field selection coalesces events, maps UTF-16 newlines and clears on cancel");
    std::puts("PASS programmatic text ranges, direction, endpoint updates, stale fields and uncommitted text");
    std::puts("PASS connected settings preserve the same native text editor through handoff and fallback");
    for (const auto* mode:{"mode='dynamic'","mode='invalid'","mode='broken'"}) {
        runtime.debugRun(mode);
        if (runtime.editSettings({}).find("\"dialog\":true")!=std::string::npos ||
            !check("!document.bpDialog && (document.head.childNodes.length===1 && document.head.firstChild.tagName==='LINK') && events.at(-1)==='form'"))
            return fail("unsupported HTML setting");
    }
    runtime.debugRun("mode='radios'");
    if (!open() || !check("!document.querySelector('#small').checked && document.querySelector('#large').checked") ||
        findSetting(runtime,L"Locked",control) || findSetting(runtime,L"Unused",control) ||
        !focusSetting(runtime,"Large")) return fail("HTML form radio defaults");
    dialogKey(runtime,VK_RIGHT);
    if (!check("document.activeElement.id==='other' && !document.activeElement.checked && "
        "document.querySelector('#large').checked && events.at(-1)==='form'")) return fail("cancel radio input");
    dialogKey(runtime,VK_DOWN);
    if (!check("document.activeElement.id==='small' && document.activeElement.checked && "
        "!document.querySelector('#large').checked && document.querySelector('#separate').checked && "
        "events.at(-1)==='small'")) return fail("radio forms and change event");
    dialogKey(runtime,VK_SPACE);
    if (!check("events.at(-2)==='form' && document.activeElement.checked")) return fail("repeated radio activation");
    dialogKey(runtime,VK_TAB);
    if (!check("document.activeElement.id==='separate'") ||
        !activate("Filter") || !typeSetting(runtime,L"query",VK_RETURN) || !check("events.at(-1)==='query'") ||
        !findSetting(runtime,L"Day",control) || control.role!=ROLE_SYSTEM_TEXT) return fail("other HTML form controls");
    dialogKey(runtime,VK_ESCAPE);
    std::puts("PASS HTML radio scope, defaults, disabled fields, canceled choice, single change, search and date fields");
    runtime.debugRun("mode='custom'");
    if (!open() || !check("count===12") || !switchState(runtime,L"Custom switch",false) ||
        !activate("Custom switch") || !switchState(runtime,L"Custom switch",true) ||
        !activate("Checkbox") || !check("events.at(-1)==='box:true'")) return fail("components");
    if (!activate("Custom number") || !typeSetting(runtime,L"99",VK_RETURN) ||
        !check("events.at(-1)==='box:true'") || !activate("Custom number") || !typeSetting(runtime,L"32",VK_TAB) ||
        !check("events.at(-1)==='number:32'") || !activate("Apply") || !check("events.at(-1)==='enabled'"))
        return fail("numeric bounds and typed value");
    if (!activate("Local") || !typeSetting(runtime,L"finished",VK_RETURN) || !check("events.at(-1)==='finished'"))
        return fail("single setting");
    if (!activate("Local")) return fail("shutdown focus");
    HWND editor=testEdit(runtime);
    if (!editor || !runtime.invokeLifecycle("stop")) return fail("stop");
    runtime.stop();
    if (IsWindow(editor) || dialogShade(client) || panelFor(client)) return false;
    ShowWindow(client,SW_HIDE);
    std::puts("PASS BetterDiscord native settings private receiver lazy drawer dependency scope object identity text and component cleanup");
    return true;
}

} // namespace bp::test
