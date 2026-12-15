// SPDX-License-Identifier: Apache-2.0
#pragma once

namespace bp::test {
// The manager installs the original repository entry. Only this disposable
// test worker supplies a composer. No Discord messages are read or sent.
inline bool originalChatButton(HWND client) {
    const auto root = fs::current_path();
    const auto plugin = root/L"data/plugins/vc-SilentMessageToggle.vencord.js";
    if (!root.filename().wstring().starts_with(L"portable-") ||
        !fs::is_regular_file(root/L"portable.flag") || !fs::is_regular_file(plugin)) return false;
    {
        compat::JsCompatRuntime inactive(client,{},plugin);
        if (!inactive.start() || inactive.invokeLifecycle("start") ||
            inactive.lastError().find(L"composer")==std::wstring::npos) {
            std::printf("FAIL disconnected composer %ls %ls\n",inactive.error().c_str(),inactive.lastError().c_str());
            return false;
        }
    }
    ShowWindow(client,SW_SHOWNOACTIVATE);
    for (int cycle=0;cycle<2;++cycle) {
        compat::JsCompatRuntime runtime(client,{},plugin);
        runtime.enableNativePanel();
        if (!runtime.start()) { std::printf("FAIL button load %ls\n",runtime.error().c_str()); return false; }
        if (runtime.debugRun(R"JS(
            globalThis.testChat = { channel: {id:"local"}, type: {analyticsName:"normal"}, isEmpty:false, disabled:false };
            globalThis.BetterPhoenixComposer = {
                settings: {uiElements:{chatBarButtons:{}}},
                bindMessageEvents(events) {
                    this.events = events;
                    return () => delete this.events;
                },
                bindChatBar(render) {
                    this.render = render;
                    render(testChat, ["native"]);
                    return () => delete this.render;
                }
            };
            globalThis.localSubmit = text => {
                const message = {content:text};
                globalThis.result = "pending";
                BetterPhoenixComposer.events.beforeSend(testChat.channel.id,message,{},{}).then(cancelled => {
                    globalThis.result = cancelled ? "cancelled" : message.content;
                });
            };
            true
        )JS")!="true" || !runtime.invokeLifecycle("start")) {
            std::printf("FAIL chat bar start %ls\n",runtime.lastError().c_str()); return false;
        }
        runtime.tick();
        const auto label=[&]{return runtime.debugRun("document.querySelector('.bp-input-button')?.props['aria-label']");};
        const auto submit=[&](const char* source){
            runtime.debugRun(source);
            runtime.tick();
            return runtime.debugRun("result");
        };
        const auto panel=runtime.keyboardPanel();
        std::vector<uint8_t> pixels;
        int w{},h{};
        if (!panel || label()!="Enable Silent Message" || !runtime.paintCompositorSurface(pixels,w,h) ||
            w!=320 || h!=32 || std::none_of(pixels.begin(),pixels.end(),[](uint8_t b){return b!=0;})) {
            std::printf("FAIL original chat bar panel=%d label=%s size=%dx%d %ls\n",
                        !!panel,label().c_str(),w,h,runtime.lastError().c_str()); return false;
        }
        const auto redPixels=[](const std::vector<uint8_t>& bytes) {
            int count=0;
            for (size_t i=0;i+3<bytes.size();i+=4)
                if (bytes[i+2]>170 && bytes[i+1]<95 && bytes[i]<95) ++count;
            return count;
        };
        std::vector<uint8_t> on;
        if (redPixels(pixels)<8) { std::printf("FAIL colored SVG pixels %d\n",redPixels(pixels)); return false; }
        if (submit("localSubmit('plain')")!="plain" || !clickPanel(runtime,client,16,16) ||
            label()!="Disable Silent Message" || !runtime.paintCompositorSurface(on,w,h) || on==pixels ||
            redPixels(on)!=0 || submit("localSubmit('one\\ntwo')")!="@silent one\ntwo" ||
            label()!="Enable Silent Message" || submit("localSubmit('next')")!="next") {
            std::printf("FAIL chat click/submit label=%s result=%s\n",label().c_str(),runtime.debugRun("result").c_str());
            return false;
        }
        SendMessageW(panel,WM_SETFOCUS,0,0);
        SendMessageW(panel,WM_KEYDOWN,VK_TAB,0);
        SendMessageW(panel,WM_KEYDOWN,VK_RETURN,0);
        runtime.tick();
        if (label()!="Disable Silent Message" || submit("localSubmit('@silent once')")!="@silent once") {
            std::printf("FAIL chat keyboard label=%s\n",label().c_str()); return false;
        }
        runtime.debugRun("BetterPhoenixComposer.render({...testChat,disabled:true},['native'])");
        runtime.tick();
        if (runtime.debugRun("!!document.querySelector('.bp-input-button')")!="false") return false;
        runtime.debugRun("BetterPhoenixComposer.render(testChat,['native'])");
        runtime.tick();
        if (label()!="Enable Silent Message" || !runtime.invokeLifecycle("stop") ||
            runtime.debugRun("!BetterPhoenixComposer.render && !BetterPhoenixComposer.events && !document.body.firstChild && document.head.childNodes.length===0 && VencordHost.chatButtons.ChatBarButtonMap.size===0")!="true") {
            std::puts("FAIL chat teardown"); return false;
        }
        runtime.stop();
    }
    std::puts("PASS original chat button native input keyboard multiline submit disabled cleanup reload");
    return true;
}

inline bool originalEditor(HWND client) {
    const auto root=fs::current_path();
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root/L"portable.flag"))
        return false;
    const auto file=root/L"editor.vencord.js";
    if (fs::exists(file)) return false;
    try {
        PluginArchive archive(root/L"Vencord.zip");
        for (const auto& entry:archive.entries()) {
            if (entry.label!="characterCounter") continue;
            const auto source=vencord::compile(archive,entry);
            std::ofstream(file,std::ios::binary)<<source.script;
        }
    } catch (const std::exception& e) {
        std::printf("FAIL original editor archive %s\n",e.what()); return false;
    }
    {
        compat::JsCompatRuntime inactive(client,{},file);
        if (!inactive.start() || inactive.invokeLifecycle("start") ||
            inactive.lastError().find(L"composer")==std::wstring::npos) {
            std::printf("FAIL disconnected editor %ls %ls\n",inactive.error().c_str(),inactive.lastError().c_str());
            return false;
        }
    }
    ShowWindow(client,SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableNativePanel();
    if (!runtime.start()) { std::printf("FAIL editor load %ls\n",runtime.error().c_str()); return false; }
    // Only this disposable document provides the field and its real limit.
    // The original component owns counting, colors and selection listeners.
    const auto fail=[&](const char* step) {
        std::printf("FAIL editor %s %ls %s\n",step,runtime.lastError().c_str(),
            runtime.debugRun("JSON.stringify([slot.textContent,document.getSelection().toString(),document.activeElement.tagName])").c_str());
        return false;
    };
    if (runtime.debugRun(R"JS(
        globalThis.surface=document.createElement("div");
        surface.dialogId=12;
        surface.dialogWidth=420;
        surface.dismiss=()=>{};
        surface.style={height:"144px",padding:"12px",backgroundColor:"#242429"};
        document.body.appendChild(surface);
        document.bpDialog=surface;
        globalThis.field=document.createElement("textarea");
        field["aria-label"]="Local draft";
        field.style={height:"72px",width:"100%",padding:"6px",backgroundColor:"#121217"};
        field.maxLength=137;
        field.value="one\ntwo";
        globalThis.slot=document.createElement("div");
        slot.style={width:"100%",height:"30px",position:"relative"};
        surface.append(field,slot);
        globalThis.editorState={channel:{id:"fixture"},field,container:slot,textValue:field.value,
            editorRef:{current:{props:{maxCharacterCount:field.maxLength},state:{focused:false}}}};
        globalThis.updateEditor=()=>{
            editorState.textValue=field.value;
            editorState.editorRef.current.state.focused=document.activeElement===field;
            BetterPhoenixComposer.render(editorState);
        };
        field.onfocus=field.onblur=field.onchange=updateEditor;
        globalThis.BetterPhoenixComposer={
            bindEditor(render) {
                this.render=render;
                render(editorState);
                return ()=>{delete this.render;};
            }
        };
        true
    )JS")!="true" || !runtime.invokeLifecycle("start")) return fail("start");
    runtime.tick();
    const auto text=[&] { return runtime.debugRun("slot.textContent.replace(/\\s/g,'')"); };
    if (text()!="7/137" || !runtime.keyboardPanel() || !focusSetting(runtime,"Local draft"))
        return fail("initial limit or focus");
    dialogKey(runtime,VK_RETURN);
    const auto input=testEdit(runtime);
    if (!input) return fail("native field");
    SendMessageW(input,EM_SETSEL,0,3);
    runtime.tick();
    std::vector<uint8_t> selected,collapsed;
    int width{},height{},w{},h{};
    const auto aligned=[&] { return runtime.debugRun(R"JS((() => {
        const box=slot.getBoundingClientRect(), label=slot.firstChild.getBoundingClientRect();
        return label.width>16 && label.width<box.width/2 && Math.abs(box.right-label.right-11)<1 &&
            Math.abs(box.bottom-label.bottom-4)<1;
    })())JS")=="true"; };
    if (text()!="3/7/137" || !runtime.paintCompositorSurface(selected,width,height) || !aligned())
        return fail("selection or inset");
    if (!saveDialog(runtime,RECT{0,0,width,height},root/L"editor-selection.png")) return fail("capture selection");
    SendMessageW(input,EM_SETSEL,2,2);
    runtime.tick();
    if (text()!="7/137" || !runtime.paintCompositorSurface(collapsed,w,h) ||
        width!=w || height!=h || selected==collapsed || !aligned()) return fail("visible selection");
    if (!saveDialog(runtime,RECT{0,0,w,h},root/L"editor-caret.png")) return fail("capture caret");
    // Windows updates remain drafts until a commit. Escape restores the
    // original counter and clears selection without changing field.value.
    if (!SetWindowTextW(input,L"draft\r\nexample")) return fail("set draft");
    SendMessageW(input,EM_SETSEL,0,5);
    runtime.tick();
    if (text()!="5/13/137" || !aligned() || runtime.debugRun("field.value==='one\\ntwo'")!="true")
        return fail("draft selection before commit");
    SendMessageW(input,WM_KEYDOWN,VK_ESCAPE,0);
    runtime.tick();
    if (text()!="7/137" || IsWindow(input) || runtime.debugRun("field.value==='one\\ntwo'")!="true" ||
        !focusSetting(runtime,"Local draft")) return fail("cancel draft");
    dialogKey(runtime,VK_RETURN);
    if (!typeSetting(runtime,L"eight888",VK_TAB) || text()!="8/137") return fail("committed text");
    runtime.debugRun("editorState.editorRef.current.props.maxCharacterCount=undefined;updateEditor()");
    if (!text().empty()) return fail("missing limit");
    runtime.debugRun("editorState.editorRef.current.props.maxCharacterCount=53;updateEditor();globalThis.late=BetterPhoenixComposer.render");
    if (text()!="8/53" || !runtime.invokeLifecycle("stop") ||
        runtime.debugRun("late(editorState); !slot.firstChild && !BetterPhoenixComposer.render && !document.listeners.selectionchange.length")!="true")
        return fail("teardown");
    runtime.stop();
    std::puts("PASS original CharacterCounter native draft UTF-16 selection pixels supplied limit disconnect and cleanup");
    return true;
}
} // namespace bp::test
