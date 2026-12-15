// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "bd_settings_tests.hpp"
#include "panel_date.hpp"
#include "player_frame_test.hpp"
#include <commctrl.h>

namespace bp::test {
inline bool calendarFields(HWND client) {
    using Field=compat::panel::DateField;
    INITCOMMONCONTROLSEX init{sizeof(INITCOMMONCONTROLSEX),ICC_DATE_CLASSES};
    if (!InitCommonControlsEx(&init)) return false;
    HWND picker=CreateWindowExW(0,DATETIMEPICK_CLASSW,L"",WS_CHILD|DTS_SHOWNONE,
        0,0,300,32,client,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!picker) return false;
    const Field date{Field::date}, time{Field::time,true}, local{Field::local,true}, required{Field::date,false,true};
    const auto roundTrip=[&](Field field,std::wstring_view value) {
        if (!field.configure(picker,value)) return false;
        const auto actual=field.read(picker);
        return actual && *actual==value;
    };
    const bool valid=roundTrip(date,L"2024-02-29") && roundTrip(date,L"") &&
        roundTrip(time,L"23:59:58") && roundTrip(time,L"00:00") &&
        roundTrip(local,L"2028-02-29T17:36:03") && roundTrip(local,L"") &&
        required.configure(picker,L"") && !required.read(picker).value_or(L"").empty() &&
        !date.configure(picker,L"2023-02-29") && !date.configure(picker,L"2028-04-31") &&
        !time.configure(picker,L"24:00") && !time.configure(picker,L"09:45:60") &&
        !local.configure(picker,L"2028-02-29T17:36Z") && !local.configure(picker,L"1600-01-01T00:00");
    DestroyWindow(picker);
    if (!valid || IsWindow(picker)) { std::puts("FAIL native date and time controls"); return false; }
    std::puts("PASS native date and time controls local leap day seconds invalid values clearing and retirement");
    return true;
}

// Run the unchanged repository entry in a disposable composer. It accepts
// draft text only. The test never reads or sends a Discord message.
inline bool originalDatePicker(HWND client,const fs::path& root,const fs::path& script,const fs::path& clockPlugin) {
    compat::JsCompatRuntime runtime(client,{},script);
    runtime.setPanelDpiResolver([](HWND){return 96u;});
    runtime.enableNativePanel();
    const auto fail=[&](const char* stage) {
        std::printf("FAIL original date input %s %ls %ls %.480s\n",stage,runtime.error().c_str(),
            runtime.lastError().c_str(),runtime.debugRun(R"JS(JSON.stringify([
                !!document.bpDialog,document.bpDialog?.querySelector("input")?.value,
                document.querySelector(".bp-input-button")?.props["aria-label"],document.body.childNodes.length,
                document.bpDialog?.textContent.slice(0,330),globalThis.draft
            ]))JS").c_str());
        return false;
    };
    if (!runtime.start()) return fail("load");
    if (runtime.debugRun(R"JS(
        globalThis.draft="Test: ";
        globalThis.BetterPhoenixComposer={
            settings:{uiElements:{chatBarButtons:{}}},
            bindMessageEvents(events) { this.events=events; return ()=>delete this.events; },
            bindChatBar(render) {
                this.render=render;
                render({channel:{id:"local"}, type:{analyticsName:"normal"}, isEmpty:false, disabled:false},["native"]);
                return ()=>delete this.render;
            },
            insertText(text) { draft+=text; }
        };
        true
    )JS")!="true" || !runtime.invokeLifecycle("start")) return fail("start");
    runtime.tick();
    if (runtime.debugRun("document.querySelector('.bp-input-button')?.props['aria-label']")!="Insert Timestamp")
        return fail("toolbar label");
    if (!clickPanel(runtime,client,16,16)) return fail("toolbar click");
    if (!pumpPanel(runtime,60)) return fail("modal wait");
    RECT r{};
    if (!centeredDialog(runtime,client,560,r) || runtime.debugRun(R"JS(
        document.bpDialog.querySelectorAll("time").length===9 &&
        document.bpDialog.querySelector("input")?.props.type==="datetime-local"
    )JS")!="true" || !saveDialog(runtime,r,root/L"timestamp-open.png")) return fail("open");
    const auto click=[&](const wchar_t* name) {
        SettingControl c;
        if (!findSetting(runtime,name,c)) return false;
        const auto b=c.box;
        return clickPanel(runtime,client,(b.left+b.right)/2,(b.top+b.bottom)/2) && pumpPanel(runtime,30);
    };
    if (!click(L"Date and time")) return fail("date input");
    auto field=testEdit(runtime,DATETIMEPICK_CLASSW);
    SYSTEMTIME local{2028,2,0,29,17,36,0,0};
    if (!field || !SendMessageW(field,DTM_SETSYSTEMTIME,GDT_VALID,reinterpret_cast<LPARAM>(&local)))
        return fail("native date");
    SendMessageW(field,WM_KEYDOWN,VK_ESCAPE,0);
    runtime.tick();
    if (IsWindow(field) || runtime.debugRun("!document.bpDialog.querySelector('input').value && draft==='Test: '")!="true")
        return fail("cancel");
    // Only freeze the isolated test clock. The original picker creates
    // every label and handles all edits through its own React callbacks.
    if (runtime.debugRun(R"JS(
        globalThis.readClock = Date.now;
        const selectedTime = new Date(2028,1,29,17,36).getTime();
        Date.now = () => selectedTime - 456 * 60000;
        true
    )JS")!="true") return fail("sample clock");
    if (!click(L"Date and time")) return fail("reopen");
    field=testEdit(runtime,DATETIMEPICK_CLASSW);
    if (!field || !SendMessageW(field,DTM_SETSYSTEMTIME,GDT_VALID,reinterpret_cast<LPARAM>(&local)))
        return fail("set local");
    SendMessageW(field,WM_KEYDOWN,VK_RETURN,0);
    runtime.tick();
    if (IsWindow(field) || !pumpPanel(runtime,30) || !centeredDialog(runtime,client,560,r) ||
        runtime.debugRun(R"JS(
            globalThis.expected="<t:"+Math.round(new Date(2028,1,29,17,36).getTime()/1000)+":f>";
            document.bpDialog.querySelector("input").value==="2028-02-29T17:36" &&
            document.bpDialog.textContent.includes(expected) && draft==="Test: "
        )JS")!="true" || !saveDialog(runtime,r,root/L"timestamp-selected.png")) return fail("date callback");
    if (runtime.debugRun(R"JS((()=>{
        const boxes=Array.from(document.bpDialog.querySelectorAll("time"),n=>n.getBoundingClientRect());
        if (boxes.length!==9 || boxes.some(r=>r.width<=0 || r.height<=0)) return false;
        const centers=boxes.slice(6).map(r=>r.y+r.height/2);
        return Math.max(...centers)-Math.min(...centers)<=1;
    })())JS")!="true") return fail("format row alignment");
    // A separate instance owns the formatting preference. Updating it
    // must refresh an already mounted label without reopening the dialog.
    const auto matches=[&](int hours) {
        const auto check="(()=>{const a=document.bpDialog.querySelectorAll('time');"
            "return a.length===9 && a[0].textContent===new Intl.RelativeTimeFormat().format("+
            std::to_string(hours)+",'hour') && a[1].textContent===globalThis.fixedLabel && draft==='Test: ';})()";
        return runtime.debugRun(check.c_str())=="true";
    };
    if (runtime.debugRun("globalThis.fixedLabel=document.bpDialog.querySelectorAll('time')[1].textContent; !!fixedLabel")!="true" ||
        !matches(8) || !saveDialog(runtime,r,root/L"relative-default.png")) return fail("default relative time");
    {
        compat::JsCompatRuntime owner(client,{},clockPlugin);
        owner.enableNativePanel();
        owner.setClientWindowResolver([client]{return client;});
        std::string styles;
        PanelAppearance view;
        if (!owner.start() || !owner.invokeLifecycle("start") || !pumpPanel(owner,40) ||
            !owner.takeStyleSource(styles,&view.rounding) || view.rounding!=RelativeRounding::down ||
            owner.takeStyleSource(styles)) return fail("original rounding preference");
        runtime.setPanelAppearance(view);
        if (!pumpPanel(runtime,70) || !matches(7) || !saveDialog(runtime,r,root/L"relative-floor.png"))
            return fail("shared relative time");
        if (!owner.invokeLifecycle("stop") || !owner.takeStyleSource(styles,&view.rounding) ||
            view.rounding!=RelativeRounding::nearest) return fail("reset relative time");
        owner.stop();
        runtime.setPanelAppearance({});
        if (!pumpPanel(runtime,70) || !matches(8) || !saveDialog(runtime,r,root/L"relative-restored.png"))
            return fail("relative time after owner exit");
    }
    std::puts("PASS original timestamp rounding changes mounted picker 8 to 7 to 8, fixed label and draft intact");
    if (runtime.debugRun("Date.now=readClock; true")!="true") return fail("restore clock");
    const auto point=runtime.debugRun(R"JS((()=>{
        const r=document.bpDialog.querySelectorAll("time")[8].getBoundingClientRect();
        return [Math.floor(r.x+r.width/2),Math.floor(r.y+r.height/2)].join(",");
    })())JS");
    int x{},y{};
    if (sscanf_s(point.c_str(),"%d,%d",&x,&y)!=2 || !clickPanel(runtime,client,x,y) ||
        !pumpPanel(runtime,40) || runtime.debugRun(R"JS(
            expected=expected.replace(":f>",":F>");
            document.bpDialog.textContent.includes(expected) && draft==="Test: "
        )JS")!="true") return fail("long format selection");
    if (!click(L"Insert") || runtime.debugRun("draft==='Test: '+expected+' ' && !document.bpDialog")!="true")
        return fail("draft insertion");
    if (!runtime.invokeLifecycle("stop") ||
        runtime.debugRun("!BetterPhoenixComposer.render && !BetterPhoenixComposer.events && !document.body.firstChild")!="true")
        return fail("retirement");
    runtime.stop();
    std::puts("PASS original SendTimestamps native date input cancel leap day previews draft insertion and cleanup");
    return true;
}
} // namespace bp::test
