// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "bd_settings_tests.hpp"
#include "panel_access_lifetime.hpp"
#include "date_input_tests.hpp"
#include "player_frame_test.hpp"
#include "source_import.hpp"
#include "../../desktop/command_view.hpp"
#include <chrono>
#include <psapi.h>
#include <charconv>
#include <cstring>
#include <cwchar>
#include <oleacc.h>
#include <uiautomation.h>
#include <wrl/client.h>
#pragma comment(lib,"uiautomationcore.lib")
#pragma comment(lib,"oleacc.lib")

namespace bp::test {

// Exercise the nested modal and dynamic slash commands of the complete
// plugin through the same local command window used by the desktop.
inline bool originalCommandViews(HWND client,const fs::path& root,const fs::path& path) {
    for (int cycle=0;cycle<2;++cycle) {
        bool available=false;
        compat::JsCompatRuntime runtime(client,{},path);
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        runtime.enableNativePanel();
        const auto fail=[&](const char* label) {
            std::printf("FAIL original command editor %s %ls %ls %.300s\n",label,runtime.error().c_str(),
                runtime.lastError().c_str(),runtime.debugRun(R"JS(JSON.stringify([
                    !!document.bpDialog,document.activeElement?.props?.['aria-label'],
                    Array.from(document.querySelectorAll("button"),b=>b.textContent || b.props["aria-label"]).slice(0,12)
                ]))JS").c_str());
            return false;
        };
        runtime.setCommandWindow([&](bool on,bool) {available=on;});
        if (!runtime.loadStorage(root,L"command-editor") || !runtime.start()) return fail("load");
        if (!runtime.invokeLifecycle("start") || !available) return fail("start");
        RECT r{};
        if (runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
            !centeredDialog(runtime,client,560,r)) return fail("settings");
        const auto click=[&](const wchar_t* label) {
            SettingControl field;
            if (!findSetting(runtime,label,field)) return false;
            const auto box=field.box;
            return clickPanel(runtime,client,(box.left+box.right)/2,(box.top+box.bottom)/2) &&
                pumpPanel(runtime,50);
        };
        const auto type=[&](const char* label,const wchar_t* text) {
            if (!focusSetting(runtime,label)) return false;
            dialogKey(runtime,VK_RETURN);
            return typeSetting(runtime,text,VK_TAB) && pumpPanel(runtime,50);
        };
        if (!cycle) {
            const auto startup=runtime.commandView({});
            if (startup.find("/tags list")==std::string::npos || startup.find("/tags create")==std::string::npos ||
                startup.find("/tags delete")==std::string::npos ||
                !click(L"Create Tag") || !centeredDialog(runtime,client,560,r) ||
                !saveDialog(runtime,r,root/L"tag-create.png")) return fail("create");
            constexpr auto response="Hello {{user}}! I am feeling {{mood = great}}.";
            if (!type("greet",L"localtest") || !type(response,L"Hello {{ephemeral}}")) return fail("arguments");
            if (!centeredDialog(runtime,client,560,r) || !saveDialog(runtime,r,root/L"tag-invalid.png") ||
                runtime.debugRun("document.bpDialog.querySelector('.bp-dialog-notice')?.textContent?.includes('reserved')")!="true" ||
                runtime.commandView({}).find("/localtest")!=std::string::npos)
                return fail("validation");
            if (!type(response,L"Hello {{person}}\r{{mood = great}}") ||
                !centeredDialog(runtime,client,560,r) || !saveDialog(runtime,r,root/L"tag-filled.png") || !click(L"Create") ||
                !centeredDialog(runtime,client,560,r) || !saveDialog(runtime,r,root/L"tag-list.png") ||
                !runtime.flushStorage(true)) return fail("submit");
        }
        commands::Screen picker;
        const auto entries=[&] {
            picker.pending=commands::Request::list;
            return picker.receive(runtime.commandView({})).empty();
        };
        const auto run=[&](const std::string& request) {
            return picker.receive(runtime.commandView(request)).empty();
        };
        if (!entries() || picker.commands.size()!=4) return fail("registered command list");
        const auto chosen=std::find_if(picker.commands.begin(),picker.commands.end(),
            [](const auto& row){return row.name==L"/localtest";});
        if (chosen==picker.commands.end() || !run(picker.choose(static_cast<size_t>(chosen-picker.commands.begin()))) ||
            picker.fields.size()!=3 || picker.fields[0].name!=L"person" || !picker.fields[0].required ||
            picker.fields[1].required || picker.fields[2].choices.size()!=2) return fail("dynamic arguments");
        picker.fields[0].input=L"world";
        if (!run(picker.run()) || picker.text!=L"Hello world\ngreat" || !picker.draft)
            return fail("draft and default argument");
        picker.fields[2].input=L"0";
        if (!run(picker.run()) || picker.text!=L"Hello world\ngreat" || picker.draft)
            return fail("private response");
        if (cycle && (!click(L"Delete Tag") || !entries() || picker.commands.size()!=3 ||
            runtime.debugRun("Object.keys(Vencord.Plugins.plugins.CustomCommands.settings.store.tagsList).length")!="0" ||
            !runtime.flushStorage(true))) return fail("remove");
        dialogKey(runtime,VK_ESCAPE);
        if (!runtime.invokeLifecycle("stop") || available || runtime.debugRun("!document.bpDialog")!="true")
            return fail("cleanup");
        runtime.stop();
    }
    std::puts("PASS original CustomCommands nested form validation local registration arguments multiline reload removal cleanup");
    return true;
}

// A folder without Vencord's shared UI exercises the verified fallback. Its
// own header must coexist with the framework's standard fields.
inline bool cachedSettingViews(HWND client,const fs::path& root,const std::string& bytes) {
    const auto dir=root/L"standalone", cache=dir/L".local"/repository::cacheFile;
    if (!fs::create_directory(dir) || !fs::create_directory(cache.parent_path())) return false;
    const auto fail=[](const char* label) {
        std::printf("FAIL cached setting views %s\n",label);
        return false;
    };
    const auto rejected=[&] {
        try { (void)vencord::SettingViews::fromCache(dir); }
        catch (const std::exception&) { return true; }
        return false;
    };
    if (!rejected()) return fail("missing");
    auto damaged=bytes;
    damaged[damaged.size()/2]^=1;
    std::ofstream(cache,std::ios::binary)<<damaged;
    if (!rejected()) return fail("changed bytes");
    std::ofstream(cache,std::ios::binary)<<bytes;
    const auto views=vencord::SettingViews::fromCache(dir);
    std::ofstream(dir/L"index.tsx",std::ios::binary)<<R"JS(
        import definePlugin, {OptionType as T} from "@utils/types";
        import {definePluginSettings,migratePluginSettings,migratePluginSetting,PlainSettings,SettingsStore,Settings} from "@api/Settings";
        import {SearchableSelect,useState} from "@webpack/common";
        migratePluginSettings("LocalFields","PreviousName");
        migratePluginSetting("PreviousName","oldField","notes");
        const settings=definePluginSettings({
            notes:{type:T.STRING,multiline:true,description:"Notes",placeholder:"Notes",default:"first",
                isValid(v) { globalThis.validations++; return v.length>2 || "Use at least three letters"; },
                onChange() { globalThis.edits++; }},
            count:{type:T.NUMBER,description:"Count",placeholder:"Count",min:0,max:10,default:5},
            large:{type:T.BIGINT,description:"Big number",placeholder:"Big number",default:1n},
            hiddenText:{type:T.STRING,description:"Hidden",placeholder:"Hidden",hidden() { return true; }},
            locked:{type:T.STRING,description:"Locked",placeholder:"Locked",default:"locked",
                disabled() { return this.store.count<9; }},
            speed:{type:T.SLIDER,description:"Speed",markers:[0,2,10,11],default:2,componentProps:{"aria-label":"Speed"}}
        });
        if (PlainSettings.plugins.LocalFields!==settings.plain || Settings.plugins.LocalFields!==settings.store ||
            Object.keys(SettingsStore.plain.plugins).length!==1) throw Error("Expected import-local settings before startup");
        globalThis.rekey=()=>{
            const saved=PlainSettings.plugins.LocalFields;
            saved.oldField=saved.notes;
            delete saved.notes;
            SettingsStore.markAsChanged();
        };
        export default definePlugin({
            name:"LocalFields",description:"Typed control test",settings,
            settingsAboutComponent:()=>{
                const [choice,update]=useState(0);
                return <div>Local editor<SearchableSelect placeholder="Pick a number" maxVisibleItems={3}
                    options={Array.from({length:180},(_,value)=>({value,label:"Number "+value}))}
                    value={choice} onChange={value=>{globalThis.picked=value; update(value);}} /></div>;
            },
            start(){ globalThis.edits=globalThis.validations=0; globalThis.values=settings.store; }
        });
    )JS";
    const auto script=dir/L"fields.vencord.js";
    const auto compiled=vencord::compile(dir);
    if (compiled.script.find("globalThis.__bpSettingViews = ")!=std::string::npos) return fail("unexpected graph");
    std::ofstream(script,std::ios::binary)<<compiled.script;
    for (int cycle=0;cycle<2;++cycle) {
        compat::JsCompatRuntime runtime(client,{},script);
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        runtime.enableNativePanel();
        if (!runtime.loadStorage(root,L"typed-fields") || !runtime.start() || !runtime.invokeLifecycle("start")) {
            std::printf("FAIL cached settings worker %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
            return false;
        }
        const auto saved=[&] {return runtime.debugRun(R"JS(
            values.notes==="first\nsecond" && values.count===9 && values.large===9007199254740993n &&
            values.locked==="unlocked" && values.speed===10
        )JS")=="true";};
        if (cycle && (!saved() || runtime.debugRun("!(\"oldField\" in values)")!="true")) return fail("reload");
        if (runtime.editSettings({}).find("\"needsSource\":true")==std::string::npos ||
            runtime.editSettings("dialog",&views).find("\"dialog\":true")==std::string::npos ||
            runtime.editSettings({}).find("\"needsSource\":false")==std::string::npos) return fail("lazy install");
        RECT r{};
        if (!centeredDialog(runtime,client,560,r)) return fail("dialog");
        if (!cycle) {
            const auto type=[&](const char* label,const wchar_t* text) {
                if (!focusSetting(runtime,label)) return false;
                dialogKey(runtime,VK_RETURN);
                return typeSetting(runtime,text,VK_TAB) && pumpPanel(runtime,50);
            };
            if (runtime.debugRun(R"JS(
                !document.querySelector("input[placeholder=Hidden]") &&
                !!document.querySelector("input[placeholder=Locked]")?.props.disabled
            )JS")!="true") return fail("visibility");
            if (!type("Notes",L"first") ||
                runtime.debugRun("document.activeElement?.props?.placeholder==='Count' && !validations && !edits")!="true")
                return fail("unchanged tab");
            if (!type("Notes",L"x") || runtime.debugRun("validations===1 && !edits && values.notes==='first'")!="true" ||
                !type("Notes",L"first\rsecond") || runtime.debugRun("validations===2 && edits===1")!="true")
                return fail("validation callback");
            if (!type("Count",L"55") || runtime.debugRun("values.count")!="5" ||
                !type("Count",L"9") || !type("Big number",L"9007199254740993") ||
                !type("Locked",L"unlocked") || !focusSetting(runtime,"Speed")) return fail("typed edits");
            dialogKey(runtime,VK_RIGHT);
            if (!saved()) return fail("typed values");
            const auto activate=[&](const char* name) {
                if (!focusSetting(runtime,name)) return false;
                dialogKey(runtime,VK_RETURN);
                return pumpPanel(runtime,30);
            };
            if (!activate("Pick a number")) return fail("search trigger");
            if (runtime.debugRun("document.bpDialog.querySelectorAll('[role=option]').length")!="3")
                return fail("visible search page size");
            if (!activate("Next page") || runtime.debugRun("document.bpDialog.textContent.includes('Number 4')")!="true")
                return fail("search next page");
            if (!type("Search options",L"number 173")) return fail("search editor");
            if (!activate("Number 173")) return fail("filtered choice");
            if (runtime.debugRun("picked===173 && !document.bpDialog.querySelector('[role=option]')")!="true")
                return fail("typed option callback");
            std::puts("PASS shared search filters pages and delivers original typed option values");
            if (runtime.debugRun("rekey(); values.oldField===\"first\\nsecond\"")!="true" ||
                !runtime.flushStorage(true)) return fail("migration setup");
        }
        dialogKey(runtime,VK_ESCAPE);
        if (!runtime.invokeLifecycle("stop")) return fail("cleanup");
        runtime.stop();
    }
    std::puts("PASS verified controls cache missing changed mixed fields validation newline unchanged tab ranges bigint slider reload");
    return true;
}

// Read an offscreen dialog from a separate probe so the observer's COM
// apartment, windows and thread pool are never included in worker samples.
inline bool inspectTestDialog(const char* ownerText,const char* windowText) {
    const auto number=[](const char* text,auto& value) {
        const auto end=text+std::strlen(text);
        const auto parsed=std::from_chars(text,end,value);
        return parsed.ec==std::errc{} && parsed.ptr==end && value!=0;
    };
    DWORD pid{}, actual{}, clientPid{};
    uintptr_t value{};
    if (!number(ownerText,pid) || !number(windowText,value)) return false;
    const auto panel=reinterpret_cast<HWND>(value);
    const auto client=static_cast<HWND>(GetPropW(panel,L"BetterPhoenix.LayerClient"));
    wchar_t type[64]{};
    RECT bounds{};
    if (!client || !GetWindowThreadProcessId(panel,&actual) || actual!=pid ||
        !GetWindowThreadProcessId(client,&clientPid) || clientPid!=pid ||
        !GetClassNameW(client,type,64) || std::wcscmp(type,L"BdPackageClient")!=0 ||
        !GetWindowRect(panel,&bounds) || bounds.right>=0 || bounds.bottom>=0) return false;
    const auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return false;
    wchar_t self[4096]{}, owner[4096]{};
    DWORD size=4096;
    const auto n=GetModuleFileNameW(nullptr,self,4096);
    const bool own=n && n<4096 && QueryFullProcessImageNameW(process,0,owner,&size) && !_wcsicmp(self,owner);
    CloseHandle(process);
    if (!own || FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return false;
    bool ok=false;
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<IUIAutomation> api;
        ComPtr<IUIAutomationElement> item;
        ComPtr<IAccessible> target;
        CONTROLTYPEID role{};
        int id{};
        ok=SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))) &&
            SUCCEEDED(api->ElementFromHandle(panel,&item)) && item &&
            SUCCEEDED(item->get_CurrentProcessId(&id)) && static_cast<DWORD>(id)==pid &&
            SUCCEEDED(item->get_CurrentControlType(&role)) && role!=0 &&
            SUCCEEDED(AccessibleObjectFromWindow(panel,static_cast<DWORD>(OBJID_CLIENT),IID_PPV_ARGS(&target))) &&
            target;
    }
    CoUninitialize();
    return ok;
}

inline bool readOwnedSettings(HWND panel) {
    DWORD pid{};
    if (!panel || GetWindowThreadProcessId(panel,&pid)!=GetCurrentThreadId() || pid!=GetCurrentProcessId()) return false;
    wchar_t exe[4096]{};
    const auto n=GetModuleFileNameW(nullptr,exe,4096);
    if (!n || n>=4096) return false;
    auto args=L"\""+std::wstring(exe)+L"\" --inspect-test-dialog "+std::to_wstring(pid)+
        L" "+std::to_wstring(reinterpret_cast<uintptr_t>(panel));
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(exe,args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&child))
        return false;
    CloseHandle(child.hThread);
    DWORD index{}, code{};
    const auto wait=CoWaitForMultipleHandles(0,10000,1,&child.hProcess,&index);
    const bool exited=SUCCEEDED(wait) && index==0 && GetExitCodeProcess(child.hProcess,&code) && code!=STILL_ACTIVE;
    if (!exited) {
        TerminateProcess(child.hProcess,1);
        WaitForSingleObject(child.hProcess,2000);
    }
    CloseHandle(child.hProcess);
    return exited && code==0;
}

// Measure fresh JS contexts and dialog preparation separately from compilation.
// Sample Windows resources after each destroyed realm, including warmup.
inline bool stressSettingViews(HWND client,const fs::path& player,unsigned seconds) {
    using Clock=std::chrono::steady_clock;
    struct Sample { DWORD handles, user, gdi; SIZE_T bytes; };
    const auto resources=[]() {
        HANDLE process=GetCurrentProcess();
        PROCESS_MEMORY_COUNTERS_EX m{};
        DWORD handles{};
        if (!GetProcessHandleCount(process,&handles) ||
            !GetProcessMemoryInfo(process,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof(m)))
            throw std::runtime_error("Cannot read worker resource counts.");
        return Sample{handles,GetGuiResources(process,GR_USEROBJECTS),GetGuiResources(process,GR_GDIOBJECTS),m.PrivateUsage};
    };
    const auto elapsed=[](auto from) {
        return std::chrono::duration<double,std::milli>(Clock::now()-from).count();
    };
    const auto dispatchUntil=[](Clock::time_point until) {
        for (;;) {
            MSG msg{};
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                if (msg.message==WM_QUIT) return false;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            const auto left=until-Clock::now();
            if (left<=Clock::duration::zero()) return true;
            const auto ms=std::chrono::ceil<std::chrono::milliseconds>(left);
            if (MsgWaitForMultipleObjectsEx(0,nullptr,static_cast<DWORD>(ms.count()),
                QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_FAILED) return false;
        }
    };
    std::vector<double> load, panel;
    Sample base{}, peak{}, last{};
    Clock::time_point began{};
    Sample beforeAccess{};
    using Access=compat::panel::AccessLifetime;
    const auto initialAccess=Access::counts();
    for (int cycle=-5;cycle<100;++cycle) {
        if (cycle==0) { base=peak=resources(); began=Clock::now(); }
        {
            const auto start=Clock::now();
            compat::JsCompatRuntime runtime(client,{},player);
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            runtime.enableNativePanel();
            if (!runtime.start() || !runtime.invokeLifecycle("start")) return false;
            if (cycle>=0) load.push_back(elapsed(start));
            const auto opening=Clock::now();
            RECT r{};
            if (runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                !centeredDialog(runtime,client,560,r) || !runtime.keyboardPanel()) return false;
            if (cycle>=0) panel.push_back(elapsed(opening));
            if (cycle==-5) beforeAccess=resources();
            Microsoft::WRL::ComPtr<IAccessible> retained;
            if (cycle==-5 || cycle==-4 || cycle==49 || cycle==99) {
                if (!readOwnedSettings(runtime.keyboardPanel())) {
                    std::puts("FAIL test dialog inaccessible to the external UIA and MSAA reader");
                    return false;
                }
                const auto read=[&](IAccessible** out) {
                    return AccessibleObjectFromWindow(runtime.keyboardPanel(),static_cast<DWORD>(OBJID_CLIENT),
                        IID_IAccessible,reinterpret_cast<void**>(out));
                };
                // AccessibleObjectFromWindow can return a fresh client
                // wrapper. Check the actual server objects after the
                // external reader has already requested this window.
                const auto before=Access::counts();
                Microsoft::WRL::ComPtr<IAccessible> again;
                long first{},second{};
                if (FAILED(read(&retained)) || !retained || FAILED(read(&again)) || !again ||
                    FAILED(retained->get_accChildCount(&first)) || first<=0 ||
                    FAILED(again->get_accChildCount(&second)) || second!=first ||
                    Access::counts().created!=before.created) {
                    std::puts("FAIL repeated reads changed the accessibility provider");
                    return false;
                }
            }
            if (cycle==-4) {
                const auto after=resources();
                std::printf("accessibility_initialization open_before/open_after handles=%lu/%lu user=%lu/%lu gdi=%lu/%lu private=%zu/%zu\n",
                    beforeAccess.handles,after.handles,beforeAccess.user,after.user,beforeAccess.gdi,after.gdi,beforeAccess.bytes,after.bytes);
            }
            if (seconds && cycle>=0) {
                // Keep the real message queue active. Never focus a live client.
                // One half of each period is visible on the offscreen fixture,
                // the other half must retire both surfaces and stop presenting.
                const auto phase=[&](int part) {
                    return dispatchUntil(began+std::chrono::milliseconds((2*cycle+part)*seconds*5));
                };
                if (!phase(1) || !centeredDialog(runtime,client,560,r)) return false;
                ShowWindow(client,SW_HIDE);
                runtime.tick();
                const auto frames=runtime.framesRendered();
                if (runtime.overlayVisible() || dialogShade(client) || !phase(2) ||
                    runtime.framesRendered()!=frames || runtime.overlayVisible() || dialogShade(client)) {
                    std::puts("FAIL hidden settings panel kept presenting");
                    return false;
                }
                ShowWindow(client,SW_SHOWNOACTIVATE);
                runtime.tick();
                if (!centeredDialog(runtime,client,560,r)) {
                    std::puts("FAIL visible settings panel did not resume");
                    return false;
                }
                if (retained) {
                    long live=-1;
                    if (retained->get_accChildCount(&live)!=S_OK || live!=0) {
                        std::printf("FAIL old reader can see %ld controls after panel restore\n",live);
                        return false;
                    }
                }
            }
            const auto foreground=runtime.keyboardPanel(), shade=dialogShade(client), timer=messageWindowFor(runtime);
            if (!foreground || !shade || !timer) return false;
            dialogKey(runtime,VK_ESCAPE);
            if (dialogShade(client) || runtime.debugRun("!!document.bpDialog")!="false" ||
                !runtime.invokeLifecycle("stop")) return false;
            runtime.stop();
            if (retained) {
                long remaining=-1;
                VARIANT child{};
                child.vt=VT_I4;
                child.lVal=1;
                if (retained->get_accChildCount(&remaining)!=S_OK || remaining!=0 ||
                    retained->accDoDefaultAction(child)!=E_INVALIDARG) {
                    std::puts("FAIL retired provider still exposed controls");
                    return false;
                }
            }
            if (IsWindow(foreground) || IsWindow(shade) || IsWindow(timer)) {
                std::puts("FAIL settings dialog, backdrop or timer window survived shutdown");
                return false;
            }
        }
        if (cycle<0) continue;
        last=resources();
        peak.handles=std::max(peak.handles,last.handles);
        peak.user=std::max(peak.user,last.user);
        peak.gdi=std::max(peak.gdi,last.gdi);
        peak.bytes=std::max(peak.bytes,last.bytes);
        if (cycle==0 || (cycle+1)%10==0)
            std::printf("sample %d handles=%lu user=%lu gdi=%lu private=%zu\n",
                cycle+1,last.handles,last.user,last.gdi,last.bytes);
    }
    const auto measuredMs=elapsed(began);
    std::sort(load.begin(),load.end());
    std::sort(panel.begin(),panel.end());
    std::printf("runtime_ms median=%.3f p95=%.3f panel_ms median=%.3f p95=%.3f\n",
        (load[49]+load[50])/2,load[94],(panel[49]+panel[50])/2,panel[94]);
    std::printf("after_cleanup initial/peak/end handles=%lu/%lu/%lu user=%lu/%lu/%lu gdi=%lu/%lu/%lu private=%zu/%zu/%zu\n",
        base.handles,peak.handles,last.handles,base.user,peak.user,last.user,base.gdi,peak.gdi,last.gdi,
        base.bytes,peak.bytes,last.bytes);
    // All runtimes and their windows must already be gone. Include the
    // worker's real provider shutdown in the original retirement budget.
    // Keep the raw peak and pre-shutdown readings separate.
    const auto withinLimits=[&] {
        const auto current=Access::counts();
        return current.created-initialAccess.created==current.released-initialAccess.released &&
            last.handles<=base.handles+3 && last.user<=base.user && last.gdi<=base.gdi &&
            last.bytes<=base.bytes+8*1024*1024;
    };
    if (peak.gdi>base.gdi || peak.bytes>base.bytes+8*1024*1024) return false;
    const auto stopped=Clock::now();
    const auto deadline=stopped+std::chrono::seconds(150);
    if (Access::finishWorker()!=S_OK) {
        std::puts("FAIL final worker accessibility disconnect");
        return false;
    }
    last=resources();
    while (!withinLimits() && Clock::now()<deadline) {
        if (!dispatchUntil(std::min(deadline,Clock::now()+std::chrono::seconds(1)))) return false;
        last=resources();
    }
    std::printf("windows_idle ms=%.0f handles=%lu user=%lu gdi=%lu private=%zu\n",
        elapsed(stopped),last.handles,last.user,last.gdi,last.bytes);
    const auto finalAccess=Access::counts();
    const auto opened=finalAccess.created-initialAccess.created, released=finalAccess.released-initialAccess.released;
    std::printf("accessibility_cleanup created=%llu released=%llu\n",
        static_cast<unsigned long long>(opened),static_cast<unsigned long long>(released));
    if (opened<4 || opened!=released || !withinLimits()) return false;
    std::puts("accessibility_shutdown stable identity, retired references and worker disconnect");
    std::puts("PASS 100 immediate dialog backdrop and timer window retirements");
    if (seconds) std::printf("PASS paced %u seconds, 100 hidden and restored settings sessions, no hidden frames, elapsed_ms=%.0f\n",
        seconds,measuredMs);
    std::puts("PASS original player 100 fresh JS runtimes settings open dismiss resource bounds");
    return true;
}

// Probe the original settings action only. No account or live user menu.
// Exercise the plugin's own offline preview. Saving a mostly empty settings
// dialog is not sufficient. Confirm both the text and two kinds of painted ink.
inline bool originalCodePreview(HWND client,const fs::path& root,const fs::path& source) {
    compat::JsCompatRuntime runtime(client,{},source);
    const auto fail=[&](const char* step) {
        std::printf("FAIL original code preview %s %ls %ls\n",step,runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    };
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    runtime.enableSettingsOnly();
    RECT r{};
    if (!runtime.loadStorage(root,L"code-preview") || !runtime.start() ||
        runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
        !pumpPanel(runtime,120) || !centeredDialog(runtime,client,560,r)) return fail("open");
    if (runtime.debugRun(R"JS((() => {
        const form=document.bpDialog;
        const lines=Array.from(form.querySelectorAll("tr"),row=>row.querySelectorAll("td"));
        return lines.length===13 && lines.every((row,i)=>row.length===2 && row[0].textContent===String(i+1)) &&
            lines[0][1].textContent==='import React from "react";' &&
            lines[2][1].textContent.endsWith("async () =>") &&
            lines[10][1].textContent.includes("<button onClick={handleClick}>Click Me</button>") &&
            !Array.from(form.querySelectorAll("button")).some(b=>b.textContent==="Click Me") &&
            form.querySelectorAll(".hljs-keyword").length>2;
    })())JS")!="true") return fail("content");
    std::vector<uint8_t> pixels;
    int w{},h{};
    if (!saveDialog(runtime,r,root/L"code-preview.png") ||
        !runtime.paintCompositorSurface(pixels,w,h) || w!=560 || h<260) return fail("frame");
    int keywords{},names{};
    for (int y=90;y<260;y++) for (int x=56;x<w-24;x++) {
        const auto i=static_cast<size_t>(y*w+x)*4;
        const int b=pixels.at(i),g=pixels.at(i+1),red=pixels.at(i+2);
        if (red>g+24 && b>g+24 && g>60) ++keywords;
        if (g>red+48 && b>red+36 && g>120) ++names;
    }
    if (keywords<24 || names<12) return fail("token colors");
    // At the fixed 560 px, 96 DPI fixture a clipped "import" has only the
    // dots of an ellipsis here. Count vertical coverage, not a bitmap hash.
    int trailingInk{},secondDigits{};
    for (int y=108;y<std::min(h,445);y++) {
        bool mark=false;
        if (y<129) for (int x=100;x<115;x++) {
            const auto i=static_cast<size_t>(y*w+x)*4;
            const int b=pixels.at(i),g=pixels.at(i+1),red=pixels.at(i+2);
            if (red>g+24 && b>g+24 && g>60) mark=true;
        }
        trailingInk+=mark;
        if (y>=290) for (int x=43;x<53;x++) {
            const auto i=static_cast<size_t>(y*w+x)*4;
            if (pixels.at(i)>95 && pixels.at(i+1)>95 && pixels.at(i+2)>95) { ++secondDigits; break; }
        }
    }
    if (trailingInk<5 || secondDigits<12) return fail("clipped inline text");
    dialogKey(runtime,VK_ESCAPE);
    if (runtime.overlayVisible() || dialogShade(client)) return fail("cleanup");
    std::puts("PASS original code preview escaped text numbered rows native syntax colors and dismissal");
    return true;
}

// The original entry owns the menu action, dialog, tab state and image view.
// Only the event data comes from this test. No user or network access is needed.
inline bool originalPartialSettings(HWND client,const fs::path& root,const fs::path& source,bool colors) {
    compat::JsCompatRuntime runtime(client,{},source);
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    runtime.enableSettingsOnly();
    const auto fail=[&](const char* step) {
        std::printf("FAIL partial settings %s %ls %ls\n",step,runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    };
    if (!runtime.loadStorage(root,colors?L"profile-colors":L"local-rpc") || !runtime.start())
        return fail("worker");
    // Do not access the desktop clipboard. Observe the unchanged plugin's
    // output and its callbacks inside this single settings-only worker.
    if (runtime.debugRun(R"JS((()=>{
        globalThis.copies=[];
        const capture=text=>{ copies.push(text); return true; };
        BetterPhoenixUI.copy=capture;
        return BetterPhoenixUI.copy===capture;
    })())JS")!="true") return fail("local copy sink");
    RECT bounds{};
    const auto visible=[&] {
        return pumpPanel(runtime,50) && centeredDialog(runtime,client,560,bounds);
    };
    if (runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos || !visible() ||
        runtime.debugRun("document.querySelectorAll('.vc-plugins-setting-error').length")!="1" ||
        !saveDialog(runtime,bounds,root/(colors?L"theme-profile.png":L"rpc-account.png")))
        return fail("optional section");
    const auto press=[&](const wchar_t* name) {
        SettingControl item;
        if (!findSetting(runtime,name,item)) return false;
        const auto b=item.box;
        return clickPanel(runtime,client,(b.left+b.right)/2,(b.top+b.bottom)/2) && pumpPanel(runtime,40);
    };
    if (colors) {
        if (!press(L"Copy 3y3") || !press(L"Primary") || !visible() ||
            !saveDialog(runtime,bounds,root/L"theme-colors.png")) return fail("primary");
        // Sample above the 3 px track so a filled track cannot stand in
        // for the thumb. Check that both ends remain inside the hit area.
        const auto thumb=[&](bool end) {
            SettingControl red;
            std::vector<uint8_t> pixels;
            int w{},h{};
            if (!findSetting(runtime,L"Red",red) || red.role!=ROLE_SYSTEM_SLIDER ||
                !runtime.paintCompositorSurface(pixels,w,h)) return false;
            const auto b=red.box;
            if (b.left<0 || b.right>w || b.top<0 || b.bottom>h ||
                b.right-b.left<30 || b.bottom-b.top<12) return false;
            const auto bright=[&](long x) {
                const auto i=static_cast<size_t>(((b.top+b.bottom)/2-4)*w+x)*4;
                return pixels.at(i)>220 && pixels.at(i+1)>220 && pixels.at(i+2)>220 && pixels.at(i+3)>245;
            };
            return bright(b.left+6)!=end && bright(b.right-7)==end;
        };
        if (!thumb(false) || !focusSetting(runtime,"Red")) return fail("minimum thumb");
        dialogKey(runtime,VK_END);
        if (!pumpPanel(runtime,45) || !thumb(true)) return fail("maximum thumb");
        dialogKey(runtime,VK_HOME);
        if (!pumpPanel(runtime,45) || !thumb(false)) return fail("restored thumb");
        const auto change=[&](const wchar_t* text,const wchar_t* action) {
            if (!focusSetting(runtime,"Hex color")) return false;
            dialogKey(runtime,VK_RETURN);
            return typeSetting(runtime,text,VK_TAB) && press(action) && visible() && press(L"Copy 3y3");
        };
        if (!change(L"#225588",L"Cancel") || !press(L"Primary") || !change(L"#225588",L"Save color") ||
            !press(L"Accent") || !change(L"#468123",L"Save color")) return fail("color input");
        if (runtime.debugRun(R"JS(copies.length===4 && copies.every(text=>typeof text==="string" && text.length>0)
            && copies[0]===copies[1] && copies[1]!==copies[2] && copies[2]!==copies[3])JS")!="true")
            return fail("original encoder");
    } else {
        SettingControl option;
        if (!findSetting(runtime,L"Enable Presence",option) || option.role!=ROLE_SYSTEM_CHECKBUTTON)
            return fail("presence control");
        if (!findSetting(runtime,L"Select a profile",option)) return fail("profile selector");
    }
    dialogKey(runtime,VK_ESCAPE);
    if (runtime.overlayVisible() || dialogShade(client) || runtime.settingsDialogOpen()) return fail("dismiss");
    runtime.stop();
    std::puts(colors?"PASS original FakeProfileThemes labeled color inputs cancel save and local copy beside missing preview":
                     "PASS original CustomRPC local settings remain visible without a Discord account connection");
    return true;
}

inline bool originalProfileDialog(HWND client,const fs::path& root,const fs::path& source,bool picker) {
    compat::JsCompatRuntime runtime(client,{},source);
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    runtime.enableNativePanel();
    const auto fail=[&](const char* step) {
        std::printf("FAIL profile dialog %s %ls %ls %.260s\n",step,runtime.error().c_str(),
            runtime.lastError().c_str(),runtime.debugRun(R"JS(JSON.stringify([
                document.activeElement?.textContent?.slice(0,25),
                document.bpDialog?.textContent?.slice(0,160),
                Array.from(document.bpDialog?.querySelectorAll('[role="tab"]')??[],t=>t.props?.["aria-selected"])
            ]))JS").c_str());
        return false;
    };
    if (!runtime.loadStorage(root,L"profile-dialog") || !runtime.start()) return fail("load");
    const auto result=runtime.debugRun(R"JS((()=>{
        const items=[];
        Vencord.Plugins.plugins.EditUsers.contextMenus["user-context"](items, {
            user:{id:"10000000000000000", username:"Example", getAvatarURL:()=>undefined}
        });
        if (items.length!==1 || items[0].props.label!=="Edit User") return false;
        items[0].props.action();
        return true;
    })())JS");
    if (result!="true" || !pumpPanel(runtime,60)) return fail("menu");
    RECT r{};
    if (!centeredDialog(runtime,client,720,r) || runtime.debugRun(R"JS((()=>{
        const form=document.bpDialog;
        const tabs=form.querySelectorAll('[role="tab"]');
        return form.querySelector(".bp-dialog-title")?.textContent==="Edit User Example" &&
            Array.from(tabs,t=>t.textContent).join(",")==="Display Name,Avatar,Banner,Profile" &&
            tabs[0].props["aria-selected"] && !!form.querySelector("input");
    })())JS")!="true") return fail("initial");
    const auto tabsSelected=[&](int selected) {
        constexpr const wchar_t* names[]={L"Display Name",L"Avatar",L"Banner",L"Profile"};
        for (int i=0;i<4;++i) {
            SettingControl tab;
            if (!findSetting(runtime,names[i],tab) || tab.role!=ROLE_SYSTEM_PAGETAB ||
                !(tab.state&STATE_SYSTEM_SELECTABLE) || !!(tab.state&STATE_SYSTEM_SELECTED)!=(selected==i) ||
                (tab.state&STATE_SYSTEM_OFFSCREEN) || IsRectEmpty(&tab.box)) return false;
        }
        return true;
    };
    if (!tabsSelected(0)) return fail("accessible name tab");
    if (!saveDialog(runtime,r,root/L"profile-name.png")) return fail("name capture");
    for (int n=0;n<8 && runtime.debugRun("document.activeElement?.props?.role")!="tab";++n)
        dialogKey(runtime,VK_TAB);
    if (runtime.debugRun("document.activeElement?.textContent")!="Display Name") return fail("tab stop");
    dialogKey(runtime,VK_RIGHT);
    if (!pumpPanel(runtime,45) || runtime.debugRun(R"JS(document.activeElement?.textContent==="Avatar" &&
        document.activeElement.props["aria-selected"] && document.bpDialog.textContent.includes("Choose Image"))JS")!="true")
        return fail("avatar tab");
    if (!tabsSelected(1)) return fail("accessible avatar tab");
    const auto panel=runtime.keyboardPanel();
    if (!panel) return fail("active dialog");
    SendMessageW(panel,WM_KILLFOCUS,0,0);
    runtime.tick();
    if (runtime.debugRun("document.activeElement===document.body")!="true" || !tabsSelected(1))
        return fail("tab deactivation");
    SendMessageW(panel,WM_SETFOCUS,0,0);
    runtime.tick();
    if (runtime.debugRun("document.activeElement?.textContent")!="Avatar" || !tabsSelected(1))
        return fail("tab reactivation");
    if (!centeredDialog(runtime,client,720,r) || !saveDialog(runtime,r,root/L"profile-avatar.png"))
        return fail("avatar capture");
    if (picker) {
        // Use the standard consent dialog with a uniquely colored test PNG.
        const auto sample=root/L"profile preview.png";
        CLSID encoder{};
        constexpr uint32_t accent=0xff12835b;
        uint32_t pattern[32*16];
        std::fill_n(pattern,32*16,accent);
        Gdiplus::Bitmap image(32,16,32*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pattern));
        if (FAILED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&encoder)) ||
            image.Save(sample.c_str(),&encoder,nullptr)!=Gdiplus::Ok) return fail("write sample");
        for (int n=0;n<12 && runtime.debugRun("document.activeElement?.textContent")!="Choose Image";++n)
            dialogKey(runtime,VK_TAB);
        if (runtime.debugRun("document.activeElement?.textContent")!="Choose Image" ||
            !chooseTestFile(runtime,L"BetterPhoenix — Share file contents with profile-dialog",sample) ||
            !pumpPanel(runtime,50) ||
            runtime.debugRun("document.bpDialog.querySelector('img')?.props?.src?.startsWith('blob:null/')")!="true")
            return fail("choose preview");
        if (!centeredDialog(runtime,client,720,r) || !saveDialog(runtime,r,root/L"profile-preview.png"))
            return fail("preview capture");
        std::vector<uint8_t> pixels;
        int width{},height{},colored{};
        if (!runtime.paintCompositorSurface(pixels,width,height)) return fail("paint");
        for (size_t i=0;i+4<=pixels.size();i+=4) {
            uint32_t color{};
            std::memcpy(&color,pixels.data()+i,4);
            if (color==accent) ++colored;
        }
        if (colored<300) return fail("preview pixels");
        std::puts("PASS original profile file picker painted selected local image in native dialog");
        for (int n=0;n<16 && runtime.debugRun("document.activeElement?.props?.role")!="tab";++n)
            dialogKey(runtime,VK_TAB);
    }
    dialogKey(runtime,VK_RIGHT);
    if (!pumpPanel(runtime,30) || runtime.debugRun(R"JS(document.activeElement?.textContent==="Banner" &&
        document.bpDialog.textContent.includes("Banner Image"))JS")!="true") return fail("banner tab");
    if (!tabsSelected(2)) return fail("accessible banner tab");
    dialogKey(runtime,VK_END);
    if (!pumpPanel(runtime,35) || runtime.debugRun(R"JS(document.activeElement?.textContent==="Profile" &&
        document.bpDialog.textContent.includes("Pronouns") && document.bpDialog.textContent.includes("Message Tag"))JS")!="true")
        return fail("profile tab");
    if (!tabsSelected(3)) return fail("accessible profile tab");
    if (!centeredDialog(runtime,client,720,r) || !saveDialog(runtime,r,root/L"profile-details.png"))
        return fail("profile capture");
    dialogKey(runtime,VK_HOME);
    if (!pumpPanel(runtime,35) || runtime.debugRun("document.activeElement?.textContent")!="Display Name" ||
        !tabsSelected(0)) return fail("home");
    dialogKey(runtime,VK_ESCAPE);
    if (runtime.overlayVisible() || dialogShade(client)) return fail("dismiss");
    std::puts("PASS original EditUsers user menu action, native tab focus and avatar pane");
    return true;
}

inline bool originalBackup(HWND client,const fs::path& root,const fs::path& source,bool picker) {
    const auto fail=[](const char* step) {
        std::printf("FAIL original file input %s\n",step);
        return false;
    };
    const auto input=root/L"example backup.json";
    const auto sample=R"JSON({"10000000000000000":{"avatar":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=","banner":"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII="}})JSON";
    for (int pass=0;pass<(picker ? 2 : 1);++pass) {
        compat::JsCompatRuntime runtime(client,{},source);
        runtime.setPanelDpiResolver([](HWND){return 96u;});
        runtime.enableSettingsOnly();
        RECT r{};
        if (!runtime.loadStorage(root,L"image-controls") || !runtime.start() ||
            runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
            !centeredDialog(runtime,client,560,r) ||
            runtime.debugRun(R"JS((() => {
                const form=document.bpDialog;
                const labels=Array.from(form.querySelectorAll("button"),node=>node.textContent.trim());
                const field=form.querySelector("input");
                return !form.querySelector(".vc-plugins-setting-error") && field?.props?.hidden &&
                    labels.includes("Import Images") && labels.includes("Export Images");
            })())JS")!="true" || (!pass && !saveDialog(runtime,r,root/L"image-controls.png")))
            return fail("render");
        if (picker) {
            const auto choose=[&](bool saving,const fs::path& path) {
                const auto label=saving ? "Export Images" : "Import Images";
                for (int n=0;n<16;++n) {
                    if (runtime.debugRun("String(document.activeElement?.textContent).trim()")==label)
                        return chooseTestFile(runtime,saving ? L"BetterPhoenix — Save JSON from image-controls" :
                            L"BetterPhoenix — Share file contents with image-controls",path);
                    dialogKey(runtime,VK_TAB);
                }
                return false;
            };
            if (!pass) {
                if (runtime.debugRun(R"JS((() => {
                    const field=document.bpDialog.querySelector("input");
                    field.click();
                    const a=document.createElement("a");
                    a.download="unsolicited.json";
                    a.href=URL.createObjectURL(new Blob(["{}"],{type:"application/json"}));
                    document.body.appendChild(a);
                    a.click();
                    URL.revokeObjectURL(a.href);
                    a.remove();
                    globalThis.bpPickerCounts=[0,0];
                    field.addEventListener("cancel",()=>bpPickerCounts[0]++);
                    field.addEventListener("change",event=>{
                        const list=event.currentTarget.files;
                        if (list instanceof FileList && list.length===1 && list.item(0)===list[0] &&
                            list[0] instanceof File && list[0].name==="example backup.json" &&
                            list[0].type==="application/json" && !("path" in list[0])) bpPickerCounts[1]++;
                    });
                    return true;
                })())JS")!="true" || runtime.fileDialogOpen()) return fail("unexpected prompt");
                std::ofstream(input,std::ios::binary)<<sample;
                if (!choose(false,{}) || !choose(false,input) ||
                    runtime.debugRun("bpPickerCounts.join(',')==='1,1' && !document.bpDialog.querySelector('input').files.length")!="true" ||
                    runtime.takeNotice().find(L"Imported images for 1 user")==std::wstring::npos ||
                    !runtime.flushStorage(true) || !choose(true,{})) return fail("import and cancellation");
            } else {
                const auto broken=root/L"invalid.json";
                std::ofstream(broken)<<R"JSON({"10000000000000000":{"avatar":"data:image/png;base64,SGVsbG8="}})JSON";
                if (!choose(false,broken) || runtime.takeNotice().find(L"could not be decoded")==std::wstring::npos)
                    return fail("invalid image");
                const auto oversized=root/L"oversized.json";
                std::ofstream(oversized,std::ios::binary).seekp(4*1024*1024).put(' ');
                if (!choose(false,oversized) || runtime.takeNotice().find(L"4 MiB")==std::wstring::npos)
                    return fail("input size");
            }
            const auto saved=root/(pass ? L"reloaded.json" : L"saved.json");
            if (fs::exists(saved) || !choose(true,saved) || package::readFile(saved,4096)!=sample)
                return fail("backup bytes");
        }
        dialogKey(runtime,VK_ESCAPE);
        if (runtime.overlayVisible() || runtime.fileDialogOpen() || dialogShade(client)) return fail("cleanup");
    }
    if (picker) std::puts("PASS original file buttons consent cancel image validation size rollback save and reload");
    std::puts("PASS original EditUsers settings render and dismissal without an active user menu");
    return true;
}

// The caller verifies the original repository digest before launching this
// probe. Keep storage and screenshots in a fresh test-owned directory.
// Exercise the repository's original settings component with a compiled
// sheet. All file I/O, pixels and pointer targets belong to this fixture.
inline bool themedSettings(HWND client,const fs::path& root,const fs::path& player) {
    const auto sheet=bp::package::readFile(fs::current_path()/L"panel.css",256*1024);
    if (sheet.empty()) return false;
    double now=1000.;
    bool reduced=false;
    compat::JsCompatRuntime runtime(client,{},player);
    const auto fail=[&](const char* phase) {
        std::printf("FAIL original switch %s ms=%.0f reduced=%d pending=%d visible=%d uploads=%llu timeout=%d error=%ls\n",
                    phase,now-1000.,int(reduced),int(runtime.animationPending()),int(runtime.overlayVisible()),
                    runtime.framesRendered(),int(runtime.timedOut()),runtime.lastError().c_str());
        return false;
    };
    runtime.setAnimationClock([&]{return now;});
    runtime.setMotionPreference([&]{return reduced;});
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    runtime.enableNativePanel();
    runtime.setClientWindowResolver([client] {return client;});
    if (!runtime.loadStorage(root,L"theme-settings") || !runtime.start() ||
        !runtime.invokeLifecycle("start") || runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos)
        return fail("open");
    for (int round=0;round<2;++round) {
        const bool checked=round!=0;
        const auto name=checked ? "checked" : "unchecked";
        std::vector<uint8_t> baseline;
        for (int pass=0;pass<3;++pass) {
            if (pass) runtime.setPanelCss(pass==1 ? sheet : "");
            RECT size{};
            SettingControl item;
            if (!centeredDialog(runtime,client,560,size) || !findSetting(runtime,L"Hover Controls",item) ||
                item.role!=ROLE_SYSTEM_CHECKBUTTON || ((item.state&STATE_SYSTEM_CHECKED)!=0)!=checked ||
                runtime.debugRun("document.querySelectorAll('.vc-switch-input').length===3 && "
                    "document.querySelector('.vc-switch-input').checked")!=(checked?"true":"false")) return fail("accessible state");
            const auto& box=item.box;
            if (box.left<0 || box.top<0 || box.right>size.right || box.bottom>size.bottom ||
                box.right-box.left<20 || box.bottom-box.top<10) return fail("native switch bounds");
            int w{},h{};
            std::vector<uint8_t> pixels;
            const auto stage=pass==0 ? "plain" : pass==1 ? "theme" : "reset";
            if (!runtime.copySubmittedLayer(pixels,w,h) || w!=size.right || h!=size.bottom ||
                !saveFramePng(pixels,w,h,root/(std::string(name)+"-"+stage+".png"))) return fail(stage);
            if (!pass) baseline=pixels;
            if (pass==2 && baseline!=pixels) {
                std::printf("FAIL settings %s pixels after removing theme\n",name);
                return false;
            }
            const int y=(box.top+box.bottom)/2;
            if (pass==1) {
                // Hit testing gives us the original component's bounds.
                // Sample the track, disc and glyph away from antialiasing.
                if (box.right-box.left<38) return fail("theme bounds");
                const auto rgb=[&](int x,int row) {
                    const auto* p=pixels.data()+4*(w*row+box.left+x);
                    return static_cast<unsigned>((p[2]<<16)|(p[1]<<8)|p[0]);
                };
                std::printf("switch %s track=%06x thumb=%06x mark=%06x corner=%06x\n",name,
                    rgb(checked?8:32,y),rgb(checked?23:8,y),rgb(checked?31:13,y),rgb(0,box.top));
            }
        }
        if (!checked) {
            // Use the mounted, themed control. Require fresh geometry after
            // both changes before examining the next state's plain image.
            runtime.setPanelCss(sheet);
            RECT size{};
            SettingControl item;
            if (!centeredDialog(runtime,client,560,size) || !findSetting(runtime,L"Hover Controls",item)) return fail("mount");
            const auto box=item.box;
            const auto x=(box.left+box.right)/2, y=(box.top+box.bottom)/2;
            if (box.left<0 || box.top<0 || box.right>size.right || box.bottom>size.bottom ||
                box.right-box.left<38 || box.bottom-box.top<16 ||
                !clickPanel(runtime,client,x,y) || !centeredDialog(runtime,client,560,size) ||
                !findSetting(runtime,L"Hover Controls",item) || !(item.state&STATE_SYSTEM_CHECKED) ||
                !EqualRect(&box,&item.box)) return fail("toggle");
            // Read the worker's submitted DIB once per sample. A diagnostic
            // repaint could change the transition state or hide a missed upload.
            if (!runtime.animationPending()) return fail("animation never started");
            std::vector<uint8_t> previous;
            for (int ms : {0,50,100,200}) {
                const auto uploaded=runtime.framesRendered();
                now=1000.+ms;
                if (ms && (!pumpPanel(runtime,80) ||
                    (ms<=100 && runtime.framesRendered()<=uploaded))) return fail("missing upload");
                std::vector<uint8_t> frame;
                int width{},height{};
                if (!runtime.copySubmittedLayer(frame,width,height) ||
                    width!=size.right || height!=size.bottom ||
                    !saveFramePng(frame,width,height,root/("slide-"+std::to_string(ms)+".png"))) return fail("capture slide");
                std::printf("slide %d",ms);
                for (int offset : {4,8,17,27,32}) {
                    const auto* p=frame.data()+4*(width*(y-6)+box.left+offset);
                    std::printf(" %02x%02x%02x",p[2],p[1],p[0]);
                }
                // Sample the center of the moving checkmark.
                const int mark=ms==0 ? 16 : ms==50 ? 23 : 31;
                const auto* glyph=frame.data()+4*(width*y+box.left+mark);
                std::printf(" mark %02x%02x%02x\n",glyph[2],glyph[1],glyph[0]);
                if (ms>0 && ms<=100 && frame==previous) {
                    std::printf("FAIL original switch missing intermediate frame at %d ms\n",ms);
                    return false;
                }
                previous=std::move(frame);
            }
            if (runtime.animationPending()) return fail("timer still active");
            const auto settled=runtime.framesRendered();
            if (!pumpPanel(runtime,120) || runtime.framesRendered()!=settled) return fail("unexpected idle upload");
            // Turn motion off and test both directions without advancing
            // the clock. All colors and geometry must settle immediately.
            reduced=true;
            for (bool on : {false,true}) {
                if (!clickPanel(runtime,client,x,y) || runtime.animationPending() ||
                    !findSetting(runtime,L"Hover Controls",item) ||
                    ((item.state&STATE_SYSTEM_CHECKED)!=0)!=on || !EqualRect(&box,&item.box)) return fail(on ? "reduced on" : "reduced off");
                int width{},height{};
                std::vector<uint8_t> current;
                if (!runtime.copySubmittedLayer(current,width,height) ||
                    width!=size.right || height!=size.bottom) return fail("reduced capture");
                if ((current==previous)!=on) {
                    const auto difference=std::mismatch(current.begin(),current.end(),previous.begin());
                    std::printf("first differing byte=%zu of %zu\n",static_cast<size_t>(difference.first-current.begin()),current.size());
                    return fail(on ? "reduced on pixels" : "reduced off pixels");
                }
            }
            std::puts("PASS original switch intermediate uploads, idle retirement and reduced motion");
            runtime.setPanelCss("");
            runtime.tick();
            if (runtime.animationPending()) return fail("reset timer");
        }
    }
    dialogKey(runtime,VK_ESCAPE);
    if (dialogShade(client) || runtime.debugRun("!!document.bpDialog")!="false" ||
        !runtime.invokeLifecycle("stop")) return fail("cleanup");
    std::puts("PASS original repository settings switch toggled with both theme resets");
    return true;
}

inline bool originalSettingViews(HWND client,bool stress=false,unsigned seconds=0,bool picker=false,bool themed=false) {
    const auto root=fs::current_path()/(stress ? L"settings-stress" : L"vencord-views");
    if (!fs::create_directory(root)) return false;
    const auto fail=[](const char* label) {
        std::printf("FAIL Vencord setting views %s\n",label);
        return false;
    };
    const auto launch=[](compat::JsCompatRuntime& runtime) {
        if (runtime.start() && runtime.invokeLifecycle("start")) return true;
        std::printf("FAIL settings launch %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    };
    try {
        PluginArchive archive(fs::current_path()/L"Vencord.zip");
        if (!repository::verified(archive.bytes())) return fail("source digest");
        enum class Entry { settings, behavior };
        const auto compile=[&](const char* id,Entry type=Entry::settings) {
            for (const auto& entry:archive.entries()) {
                if (entry.label!=id) continue;
                const auto source=vencord::compile(archive,entry);
                if (type==Entry::settings && (source.script.find("globalThis.__bpSettingViews = ")==std::string::npos ||
                    source.script.find("@components/settings/tabs/plugins/components/index.ts")==std::string::npos ||
                    source.script.find("@components/Switch.tsx")==std::string::npos))
                    throw std::runtime_error("Missing original setting components");
                const auto path=root/(source.name+".vencord.js");
                std::ofstream out(path,std::ios::binary);
                out<<source.script;
                out.close();
                if (!out) throw std::runtime_error("Could not stage setting worker");
                return path;
            }
            throw std::runtime_error("Expected an original repository entry");
        };
        const auto player=compile("spotifyControls");
        ShowWindow(client,SW_SHOWNOACTIVATE);
        if (stress) return stressSettingViews(client,player,seconds);
        if (themed) return themedSettings(client,root,player);
        if (!originalPartialSettings(client,root,compile("fakeProfileThemes"),true) ||
            !originalPartialSettings(client,root,compile("customRPC"),false)) return false;
        const auto profiles=compile("editUsers");
        if (!originalProfileDialog(client,root,profiles,picker) || !originalBackup(client,root,profiles,picker) ||
            !originalCodePreview(client,root,compile("shikiCodeblocks.desktop"))) return false;
        for (int cycle=0; cycle<2; ++cycle) {
            compat::JsCompatRuntime runtime(client,{},player);
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            runtime.enableNativePanel();
            const auto error=[&](const char* label) {
                std::printf("FAIL player settings %s %ls %ls %.350s\n",label,runtime.error().c_str(),
                    runtime.lastError().c_str(),runtime.debugRun(R"JS(JSON.stringify([
                        !!document.bpDialog,document.querySelectorAll('input').length,
                        Array.from(document.querySelectorAll('p'),p=>p.textContent).slice(0,8)
                    ]))JS").c_str());
                return false;
            };
            if (!runtime.loadStorage(root,L"original-settings") || !runtime.start() ||
                !runtime.invokeLifecycle("start") || !runtime.hasSettings()) return error("start");
            const auto options=runtime.editSettings({});
            if (options.find("\"canOpen\":true")==options.npos ||
                runtime.debugRun("document.head.childNodes.some(n=>n.textContent?.includes('.vc-switch-container'))")!="false")
                return error("deferred views");
            runtime.setClientWindowResolver([] {return HWND{};});
            if (runtime.editSettings("dialog").find("Open Phoenix")==std::string::npos ||
                runtime.debugRun("!!document.bpDialog")!="false") return error("no client");
            runtime.setClientWindowResolver([client] {return client;});
            const auto show=runtime.editSettings("dialog");
            RECT r{};
            if (show.find("\"dialog\":true")==show.npos || !centeredDialog(runtime,client,560,r)) {
                std::printf("Dialog reply %.250s\n",show.c_str());
                return error("open");
            }
            if (!cycle && !saveDialog(runtime,r,root/L"player-settings.png")) return error("image");
            const auto toggled=[&](bool checked) {
                SettingControl item;
                return findSetting(runtime,L"Hover Controls",item) && item.role==ROLE_SYSTEM_CHECKBUTTON &&
                    ((item.state&STATE_SYSTEM_CHECKED)!=0)==checked &&
                    runtime.debugRun("document.querySelectorAll('.vc-switch-input').length===3 && "
                        "document.querySelector('.vc-switch-input').checked")==(checked?"true":"false");
            };
            if (!toggled(cycle!=0)) return error("initial switches");
            if (!cycle) {
                SettingControl toggle;
                if (!findSetting(runtime,L"Hover Controls",toggle) ||
                    !clickPanel(runtime,client,(toggle.box.left+toggle.box.right)/2,(toggle.box.top+toggle.box.bottom)/2) ||
                    !toggled(true) || !saveDialog(runtime,r,root/L"player-settings-enabled.png")) return error("pointer");
                if (!clickPanel(runtime,client,41,(toggle.box.top+toggle.box.bottom)/2) || !toggled(false))
                    return error("label");
                for (int i=0;i<5 && runtime.debugRun("document.activeElement===document.querySelector('.vc-switch-input')")!="true";i++)
                    dialogKey(runtime,VK_TAB);
                dialogKey(runtime,VK_SPACE);
                if (!toggled(true) || !runtime.flushStorage(true)) return error("keyboard");
            }
            dialogKey(runtime,VK_ESCAPE);
            if (dialogShade(client) || runtime.debugRun("!!document.bpDialog")!="false" ||
                !runtime.invokeLifecycle("stop")) return error("dismiss");
            runtime.stop();
        }
        std::puts("PASS original Vencord setting components lazy UI checkbox label keyboard persistent reload cleanup");
        {
            const auto source=compile("replaceGoogleSearch");
            compat::JsCompatRuntime runtime(client,{},source);
            runtime.enableNativePanel();
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            if (!runtime.loadStorage(root,L"select-settings") || !runtime.start() ||
                runtime.debugRun(R"JS(
                    globalThis.BetterPhoenixMenus={
                        register(id,show) {
                            if (id!=="message" || this.show) throw Error("Unexpected menu subscription");
                            this.show=show;
                            return ()=>delete this.show;
                        }
                    };
                    true
                )JS")!="true" || !runtime.invokeLifecycle("start")) return fail("search settings start");
            RECT r{};
            if (runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                !centeredDialog(runtime,client,560,r) || !focusSetting(runtime,"Google")) return fail("edit name");
            dialogKey(runtime,VK_RETURN);
            if (!typeSetting(runtime,L"Local",VK_TAB) || !focusSetting(runtime,"Select an option")) return fail("select");
            dialogKey(runtime,VK_RETURN);
            if (!centeredDialog(runtime,client,560,r) || !saveDialog(runtime,r,root/L"search-settings.png") ||
                !focusSetting(runtime,"Custom Engine")) return fail("select options");
            dialogKey(runtime,VK_RETURN);
            const auto state=runtime.editSettings({});
            if (state.find("\"value\":\"Local\"")==state.npos || state.find("\"value\":\"1\"")==state.npos ||
                !runtime.invokeLifecycle("stop") || runtime.debugRun("!BetterPhoenixMenus.show")!="true")
                return fail("select original values");
            runtime.stop();
        }
        {
            const auto source=compile("fixSpotifyEmbeds.desktop");
            compat::JsCompatRuntime runtime(client,{},source);
            runtime.enableNativePanel();
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            if (!runtime.loadStorage(root,L"slider-settings") || !launch(runtime)) return fail("volume settings start");
            RECT r{};
            if (runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                !centeredDialog(runtime,client,560,r)) return fail("slider open");
            for (int i=0;i<4 && runtime.debugRun("document.activeElement?.props?.type")!="range";++i)
                dialogKey(runtime,VK_TAB);
            dialogKey(runtime,VK_RIGHT);
            if (runtime.editSettings({}).find("\"value\":\"11\"")==std::string::npos ||
                !saveDialog(runtime,r,root/L"volume-settings.png")) return fail("slider step");
            dialogKey(runtime,VK_END);
            if (runtime.editSettings({}).find("\"value\":\"100\"")==std::string::npos ||
                !runtime.invokeLifecycle("stop")) return fail("slider end");
            runtime.stop();
        }
        std::puts("PASS original Vencord text selection and slider editors native keyboard live values cleanup");
        {
            const auto narrator=compile("vcNarrator");
            compat::JsCompatRuntime runtime(client,{},narrator);
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            runtime.enableSettingsOnly();
            RECT r{};
            if (!runtime.loadStorage(root,L"voice-checks") || !runtime.start() ||
                runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                !centeredDialog(runtime,client,560,r) ||
                runtime.debugRun("document.querySelectorAll('.vc-plugins-setting-error').length")!="0")
                return fail("voice form");
            if (runtime.debugRun("speechSynthesis.getVoices().length>0")=="true") {
                if (!focusSetting(runtime,"Select a voice")) return fail("voice selector");
                dialogKey(runtime,VK_RETURN);
                if (!focusSetting(runtime,"Search options") || !centeredDialog(runtime,client,560,r) ||
                    runtime.debugRun("document.bpDialog.querySelectorAll('[role=option]').length>0")!="true")
                    return fail("installed voice choices");
                dialogKey(runtime,VK_TAB);
                dialogKey(runtime,VK_RETURN);
                if (runtime.debugRun("speechSynthesis.getVoices().some(v=>v.voiceURI===Vencord.Plugins.plugins.VcNarrator.settings.store.voice)")!="true" ||
                    !runtime.flushStorage(true)) return fail("voice setting callback");
                std::puts("PASS original VcNarrator native voice selection");
            } else if (runtime.debugRun("document.bpDialog.textContent.includes('No voices found.')")!="true")
                return fail("empty voice list");
            if (!centeredDialog(runtime,client,560,r) || !saveDialog(runtime,r,root/L"voice-settings.png") ||
                runtime.speechBytesProduced()!=0) return fail("silent voice form");
            dialogKey(runtime,VK_ESCAPE);
            if (runtime.overlayVisible() || dialogShade(client)) return fail("voice cleanup");
            runtime.stop();
            std::puts("PASS original VcNarrator voice section uses the local list without speaking");
        }
        const auto colors=compile("clientTheme");
        for (int pass=0;pass<2;++pass) {
            compat::JsCompatRuntime runtime(client,{},colors);
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            runtime.enableSettingsOnly();
            RECT r{};
            const auto press=[&](const wchar_t* name) {
                SettingControl item;
                if (!findSetting(runtime,name,item)) return false;
                return clickPanel(runtime,client,(item.box.left+item.box.right)/2,(item.box.top+item.box.bottom)/2);
            };
            const auto color=[&] {return runtime.debugRun("Vencord.Plugins.plugins.ClientTheme.settings.store.color");};
            if (!runtime.loadStorage(root,L"color-checks") || !runtime.start() ||
                !runtime.flushStorage(true) || runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                !centeredDialog(runtime,client,560,r) || color()!=(pass?"172019":"313338") ||
                runtime.debugRun("document.querySelectorAll('.vc-plugins-setting-error').length")!="0" ||
                !saveDialog(runtime,r,root/(pass?L"color-restored.png":L"color-settings.png"))) return fail("open colors");
            if (!press(L"Choose color") || !centeredDialog(runtime,client,560,r) ||
                !press(L"#1e1514") || !press(L"Cancel") || color()!=(pass?"172019":"313338"))
                return fail("discard color");
            if (!pass) {
                if (!press(L"Choose color") || !press(L"#172019") || !centeredDialog(runtime,client,560,r) ||
                    !saveDialog(runtime,r,root/L"color-picker.png") || !press(L"Save color") ||
                    color()!="172019" || !runtime.flushStorage(true) ||
                    runtime.debugRun("document.head.textContent.includes('--theme-h:')")!="true")
                    return fail("original color handler");
            }
            std::string inactiveStyles;
            if (runtime.takeStyleSource(inactiveStyles)) return fail("settings changed the active client");
            dialogKey(runtime,VK_ESCAPE);
            if (runtime.overlayVisible() || dialogShade(client)) return fail("color cleanup");
            runtime.stop();
        }
        std::puts("PASS original ClientTheme palette native picker cancel save callback CSS variables and restart");
        {
            compat::JsCompatRuntime active(client,{},colors);
            active.setPanelDpiResolver([](HWND){return 96u;});
            active.enableNativePanel();
            active.setClientWindowResolver([client] {return client;});
            std::string styles;
            if (!active.loadStorage(root,L"color-checks") || !active.start() ||
                !active.invokeLifecycle("start") || !pumpPanel(active,40)) {
                std::printf("FAIL original theme worker %ls %ls\n",active.error().c_str(),active.lastError().c_str());
                return fail("original theme start");
            }
            if (!active.takeStyleSource(styles)) return fail("missing theme source");
            if (active.takeStyleSource(styles)) return fail("duplicate theme source");
            if (styles.find("--neutral-69-hsl:")==styles.npos ||
                styles.find("--neutral-2-hsl:")==styles.npos || styles.find("--theme-l:")==styles.npos)
            {
                std::printf("FAIL original stylesheet length=%zu root=%d dark=%d light=%d, nodes %.210s\n",
                    styles.size(),styles.find("--theme-l:")!=styles.npos,
                    styles.find("--neutral-69-hsl:")!=styles.npos,styles.find("--neutral-2-hsl:")!=styles.npos,
                    active.debugRun("JSON.stringify(document.head.childNodes.map(n=>[n.tagName,n.textContent.length]))").c_str());
                return fail("original global theme source");
            }
            std::ofstream out(root/L"original-theme.css",std::ios::binary);
            out<<styles;
            out.close();
            if (!out) return fail("global theme proof");
            // Exercise the enabled instance as well. A saved setting must
            // publish a new sheet without closing or restarting its worker.
            const auto original=styles;
            RECT dialog{};
            const auto press=[&](const wchar_t* label) {
                SettingControl item;
                return findSetting(active,label,item) &&
                    clickPanel(active,client,(item.box.left+item.box.right)/2,(item.box.top+item.box.bottom)/2);
            };
            if (active.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                !centeredDialog(active,client,560,dialog) ||
                !press(L"Choose color") || !press(L"#1e1514") || !press(L"Save color") ||
                !pumpPanel(active,60) || !active.flushStorage(true) ||
                active.debugRun("Vencord.Plugins.plugins.ClientTheme.settings.store.color")!="1e1514")
                return fail("live plugin color edit");
            dialogKey(active,VK_ESCAPE);
            if (active.overlayVisible() || dialogShade(client) || !active.takeStyleSource(styles) ||
                styles==original || styles.find("--neutral-69-hsl:")==styles.npos)
                return fail("live plugin color was not published");
            std::ofstream changed(root/L"updated-theme.css",std::ios::binary);
            changed<<styles;
            changed.close();
            if (!changed) return fail("updated theme proof");
            std::puts("PASS active ClientTheme edit publishes a new original stylesheet without restarting");
            if (!active.invokeLifecycle("stop") || !active.takeStyleSource(styles) || !styles.empty())
                return fail("global theme cleanup");
            active.stop();
            std::puts("PASS original ClientTheme generates dark and light overrides from the local host stylesheet");
        }
        const auto filters=compile("consoleJanitor");
        for (int pass=0;pass<2;++pass) {
            compat::JsCompatRuntime runtime(client,{},filters);
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            runtime.enableSettingsOnly();
            RECT r{};
            if (!runtime.loadStorage(root,L"filter-checks") || !runtime.start() || !runtime.flushStorage(true) ||
                runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                !centeredDialog(runtime,client,560,r)) return fail("open checks");
            dialogKey(runtime,VK_NEXT);
            SettingControl warn;
            const auto checked=[&](bool state) {
                return findSetting(runtime,L"Warn",warn) && warn.role==ROLE_SYSTEM_CHECKBUTTON &&
                    !!(warn.state&STATE_SYSTEM_CHECKED)==state;
            };
            if (!saveDialog(runtime,r,root/(pass?L"filter-restored.png":L"filter-settings.png")) || !checked(pass!=0))
                return fail("checkbox accessible state");
            if (!pass) {
                // Activate the label text, not just the square.
                if (!clickPanel(runtime,client,warn.box.right+12,(warn.box.top+warn.box.bottom)/2) ||
                    !checked(true) || !runtime.flushStorage(true)) return fail("label toggle");
            }
            if (runtime.debugRun("Vencord.Plugins.plugins.ConsoleJanitor.settings.store.allowLevel.warn")!="true" ||
                runtime.debugRun("document.querySelectorAll('.vc-plugins-setting-error').length")!="0")
                return fail("unmodified checkbox listener");
            dialogKey(runtime,VK_ESCAPE);
            if (runtime.overlayVisible() || dialogShade(client)) return fail("checkbox cleanup");
            runtime.stop();
        }
        std::puts("PASS original ConsoleJanitor nested checkbox labels, native state and restart");
        {
            const auto script=compile("sendTimestamps");
            if (!originalDatePicker(client,root,script,compile("dontRoundMyTimestamps",Entry::behavior))) return false;
            compat::JsCompatRuntime runtime(client,{},script);
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            runtime.enableSettingsOnly();
            RECT r{};
            if (!runtime.start() || runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                !centeredDialog(runtime,client,560,r) || !saveDialog(runtime,r,root/L"time-examples.png"))
                return fail("open timestamps");
            const auto result=runtime.debugRun(R"JS(JSON.stringify([
                document.bpDialog.querySelectorAll("time").length,
                document.bpDialog.querySelectorAll(".vc-plugins-setting-error").length,
                document.bpDialog.textContent.slice(-440)
            ]))JS");
            if (runtime.debugRun("document.bpDialog.querySelectorAll('time').length===6 && !document.bpDialog.querySelector('.vc-plugins-setting-error')")!="true") {
                std::printf("FAIL original timestamp samples %.560s\n",result.c_str()); return false;
            }
            dialogKey(runtime,VK_ESCAPE);
            if (runtime.overlayVisible() || dialogShade(client)) return fail("timestamp cleanup");
            std::puts("PASS original SendTimestamps time examples rendered without a chat connection");
        }
        const auto rules=compile("textReplace");
        {
            compat::JsCompatRuntime runtime(client,{},rules);
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            runtime.enableSettingsOnly();
            RECT r{};
            SettingControl item;
            if (!runtime.loadStorage(root,L"unstarted-editor") || !runtime.start() || !runtime.hasSettings() ||
                runtime.invokeLifecycle("start") || runtime.editSettings("").find("component")==std::string::npos ||
                runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                !centeredDialog(runtime,client,560,r) || !saveDialog(runtime,r,root/L"rule-inactive.png") ||
                !findSetting(runtime,L"Empty Rule 1",item) || !runtime.settingsDialogOpen() ||
                runtime.invokeLifecycle("stop")) {
                std::printf("FAIL settings-only editor %ls %ls %.360s\n",runtime.error().c_str(),
                    runtime.lastError().c_str(),runtime.debugRun("document.bpDialog?.textContent").c_str());
                return false;
            }
            dialogKey(runtime,VK_ESCAPE);
            if (runtime.settingsDialogOpen() || runtime.overlayVisible() || dialogShade(client)) return fail("inactive close");
            runtime.stop();
            std::puts("PASS original rule editor without activating plugin or providing a composer");
        }
        for (int cycle=0;cycle<2;++cycle) {
            compat::JsCompatRuntime runtime(client,{},rules);
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            runtime.enableNativePanel();
            const auto error=[&](const char* label) {
                std::printf("FAIL original custom editor %s %ls %ls %.350s\n",label,runtime.error().c_str(),
                    runtime.lastError().c_str(),runtime.debugRun(R"JS(JSON.stringify([
                        !!document.bpDialog,document.querySelectorAll('input').length,
                        document.activeElement?.props?.['aria-label'],
                        Array.from(document.querySelectorAll('input'),p=>p.props.placeholder).slice(0,8)
                    ]))JS").c_str());
                return false;
            };
            if (!runtime.loadStorage(root,L"custom-editor") || !runtime.start()) return error("load");
            // Local test-only sink. The original API dispatches to the
            // original plugin. No channel or network operation is involved.
            if (runtime.debugRun(R"JS(
                globalThis.BetterPhoenixComposer = {
                    bindMessageEvents(api) { this.api=api; return ()=>delete this.api; }
                };
                true
            )JS")!="true" || !runtime.invokeLifecycle("start")) return error("start");
            RECT r{};
            if (!cycle) {
                const auto show=runtime.editSettings("dialog");
                if (show.find("\"dialog\":true")==show.npos || !centeredDialog(runtime,client,560,r) ||
                    !saveDialog(runtime,r,root/L"rule-settings.png")) return error("open");
                SettingControl expand;
                if (!findSetting(runtime,L"Empty Rule 1",expand) ||
                    !clickPanel(runtime,client,expand.box.left+16,(expand.box.top+expand.box.bottom)/2) ||
                    !centeredDialog(runtime,client,560,r) ||
                    !saveDialog(runtime,r,root/L"rule-expanded.png")) return error("expand");
                const auto type=[&](const char* label,const wchar_t* text) {
                    if (!focusSetting(runtime,label)) return false;
                    dialogKey(runtime,VK_RETURN);
                    if (!typeSetting(runtime,text,VK_TAB)) return false;
                    return pumpPanel(runtime,50);
                };
                if (!type("The text to replace",L"brb") ||
                    !type("The text to replace the found text with",L"be right back")) return error("rule inputs");
                if (!type("Type a message to test rules on",L"brb soon") ||
                    runtime.debugRun("document.querySelectorAll('input')[1].props.value")!="be right back soon" ||
                    !runtime.flushStorage(true)) return error("rule tester");
                dialogKey(runtime,VK_PRIOR);
                if (!saveDialog(runtime,r,root/L"rule-preview.png")) return error("preview");
                dialogKey(runtime,VK_ESCAPE);
                // Give the unmodified editor two order-dependent rules.
                // Measure its actual drag source and target in CSS pixels.
                if (runtime.debugRun(R"JS((()=>{
                    const rules=Vencord.Plugins.plugins.TextReplace.settings.store.stringRules;
                    rules.push({name:"Short form",find:"later",replace:"brb",onlyIfIncludes:"",id:"second"});
                    return rules.length===2 && rules[0].find==="brb";
                })())JS")!="true") return error("prepare second rule");
                if (runtime.editSettings("dialog").find("\"dialog\":true")==std::string::npos ||
                    !centeredDialog(runtime,client,560,r)) return error("reopen rules");
                const auto bounds=runtime.debugRun(R"JS((()=>{
                    const handles=Array.from(document.bpDialog.querySelectorAll("div")).filter(n=>n.props?.draggable);
                    const src=handles[1].getBoundingClientRect();
                    let target=handles[0];
                    while (target && !target.props?.onDragOver) target=target.parentNode;
                    const dest=target.getBoundingClientRect();
                    return [src.left+src.width/2,src.top+src.height/2,
                            dest.left+dest.width/2,dest.top,dest.bottom].map(Math.round).join(",");
                })())JS");
                int startX{},startY{},endX{},firstTop{},firstBottom{};
                if (sscanf_s(bounds.c_str(),"%d,%d,%d,%d,%d",&startX,&startY,&endX,&firstTop,&firstBottom)!=5 ||
                    startX<=0 || endX<=0 || startY<=firstBottom || firstTop<=0 || firstBottom-firstTop<12 || startY>=r.bottom || endX>=r.right) {
                    std::printf("Unexpected rule boxes %.128s\n",bounds.c_str());
                    return error("rule bounds");
                }
                const auto panel=runtime.keyboardPanel();
                // Compare pixels in the middle of both edges. Merely observing
                // a new DOM node misses markers painted behind the row.
                const auto edges=[&] {
                    int width{},height{};
                    std::vector<uint8_t> pixels;
                    std::pair<int,int> sample{-1,-1};
                    if (!runtime.paintCompositorSurface(pixels,width,height) ||
                        width<=endX || height<=firstBottom) return sample;
                    for (int offset=0;offset<2;++offset) {
                        sample.first=std::max(sample.first,int(pixels[4*((firstTop+offset)*width+endX)]));
                        sample.second=std::max(sample.second,int(pixels[4*((firstBottom-1-offset)*width+endX)]));
                    }
                    return sample;
                };
                const auto baseline=edges();
                const auto drag=[&](int endY) {
                    SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(startX,startY));
                    SendMessageW(panel,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(endX,endY));
                    runtime.tick();
                };
                drag(firstBottom-8);
                auto marker=edges();
                if (baseline.first<0 || marker.second<=baseline.second+60 || marker.first!=baseline.first)
                    return error("lower marker");
                SendMessageW(panel,WM_KEYDOWN,VK_ESCAPE,0);
                runtime.tick();
                if (GetCapture()==panel || !centeredDialog(runtime,client,560,r) ||
                    runtime.debugRun("Vencord.Plugins.plugins.TextReplace.settings.store.stringRules[0].find")!="brb")
                    return error("cancel original drag");
                if (edges()!=baseline) return error("cancel marker");
                const auto endY=firstTop+8;
                drag(endY);
                marker=edges();
                if (marker.first<=baseline.first+60 || marker.second!=baseline.second)
                    return error("upper marker");
                if (!saveDialog(runtime,r,root/L"rule-dragging.png")) return error("drag frame");
                SendMessageW(panel,WM_LBUTTONUP,0,MAKELPARAM(endX,endY));
                runtime.tick();
                if (GetCapture()==panel || !centeredDialog(runtime,client,560,r) ||
                    runtime.debugRun("Vencord.Plugins.plugins.TextReplace.settings.store.stringRules.map(r=>r.find).join(',')")!="later,brb" ||
                    !saveDialog(runtime,r,root/L"rule-reordered.png") || !runtime.flushStorage(true))
                    return error("drop original rule");
                dialogKey(runtime,VK_ESCAPE);
            }
            runtime.debugRun(R"JS(
                globalThis.localResult="pending";
                const draft={content:"later soon"};
                BetterPhoenixComposer.api.beforeSend("offline",draft,{},{}).then(cancelled=>{
                    globalThis.localResult=cancelled?"cancelled":draft.content;
                });
            )JS");
            runtime.tick();
            if (runtime.debugRun("localResult")!="be right back soon") return error("local dispatch");
            if (cycle) {
                std::puts("PASS original TextReplace rule drag cancel, reorder, persistence and dispatch");
                // Exercise the original plugin through the registered event bus.
                // These edits are ordinary settings values in our test profile.
                const auto firstLog=runtime.pluginLog().size();
                runtime.debugRun(R"JS(
                    globalThis.ruleResults="pending";
                    (async () => {
                        const s=Vencord.Plugins.plugins.TextReplace.settings.store;
                        s.stringRules=[{find:"hello",replace:"good morning",onlyIfIncludes:"friend"}];
                        s.regexRules=[{find:"/friend/gi",replace:"world"},{find:"[",replace:""}];
                        const check=async (channel,content)=>{
                            const draft={content};
                            const cancelled=await BetterPhoenixComposer.api.beforeSend(channel,draft,{},{});
                            if (cancelled) throw Error("cancelled");
                            return draft.content;
                        };
                        const sample="hello friend\nFRIEND";
                        const exempt=await check("1102784112584040479",sample);
                        const changed=await check("offline",sample);
                        const kept=await check("offline","hello");
                        ruleResults=exempt===sample && changed==="good morning world\nworld" && kept==="hello"
                            ? "ok" : JSON.stringify([exempt,changed,kept]);
                    })().catch(e=>{ruleResults=String(e);});
                )JS");
                runtime.tick();
                const auto result=runtime.debugRun("ruleResults");
                if (result!="ok") {
                    std::printf("Unexpected rule result %s\n",result.c_str());
                    return error("rule behavior");
                }
                const auto& log=runtime.pluginLog();
                if (log.size()!=firstLog+2 || log[firstLog].find("TextReplace: Invalid regex: [")==std::string::npos ||
                    log[firstLog+1]!=log[firstLog]) return error("invalid regex log");
                std::puts("PASS original TextReplace multiline conditional exempt channel and invalid regex log");
            }
            if (!runtime.invokeLifecycle("stop") ||
                runtime.debugRun("!BetterPhoenixComposer.api && !document.bpDialog")!="true") return error("cleanup");
            runtime.stop();
        }
        std::puts("PASS original Vencord custom component native rule edit preview local dispatch restart cleanup");
        return originalCommandViews(client,root,compile("customCommands")) &&
            cachedSettingViews(client,root,archive.bytes());
    } catch (const std::exception& e) { return fail(e.what()); }
}

} // namespace bp::test
