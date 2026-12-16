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

// Count the actual glyph rows in the reply, separately from DOM text.
// A one-line clip used to report both lines to the accessibility tree.
inline bool replyLinesVisible(compat::JsCompatRuntime& runtime) {
    const auto raw=runtime.debugRun(R"JS(
        (() => {
            const rect=document.bpDialog.querySelector('[role="article"]').getBoundingClientRect();
            return [rect.x,rect.y,rect.width,rect.height].map(Math.round).join(" ");
        })()
    )JS");
    int x{},y{},width{},height{},w{},h{};
    std::vector<uint8_t> bytes;
    if (sscanf_s(raw.c_str(),"%d %d %d %d",&x,&y,&width,&height)!=4 ||
        !runtime.paintCompositorSurface(bytes,w,h) || x<0 || y<0 || width<20 || height<10 ||
        width>w-x || height>h-y || bytes.size()!=size_t(w)*h*4) return false;
    int lines=0,last=-4;
    for (int row=y;row<y+height;++row) {
        unsigned ink=0;
        for (int col=x+4;col<x+width-4;++col) {
            const auto* b=bytes.data()+4*(size_t(row)*w+col);
            if (b[0]>110 && b[1]>110 && b[2]>110 && b[3]>=192) ++ink;
        }
        if (ink<3) continue;
        if (row-last>=4) ++lines;
        last=row;
    }
    if (lines!=2) std::printf("Expected two rendered lines, found %d in %s\n",lines,raw.c_str());
    return lines==2;
}

// Read the same source archive as the desktop importer. The worker gets
// the command window, with no composer fixture and no connected account.
inline bool originalLocalDrafts(HWND client) {
    const auto root=fs::current_path();
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root/L"portable.flag"))
        return false;
    ShowWindow(client,SW_SHOWNOACTIVATE);
    try {
        PluginArchive archive(root/L"Vencord.zip");
        const bool dataReady=fs::is_regular_file(root/L"approved.json");
        unsigned covered=0;
        for (const auto& entry:archive.entries()) {
            const auto& name=entry.label;
            const bool silent=name=="silentMessageToggle", rules=name=="textReplace",
                       count=name=="characterCounter", picker=name=="sendTimestamps";
            const bool clean=dataReady && name=="clearURLs";
            const bool preview=name=="previewMessage", indent=name=="unindent";
            const bool search=name=="replaceGoogleSearch";
            const bool imageSearch=name=="reverseImageSearch", imageZoom=name=="imageZoom";
            const bool userMenu=name=="copyUserURLs", emojiMenu=name=="copyEmojiMarkdown";
            const bool rawData=name=="viewRaw",localName=name=="editUsers",review=name=="reviewDB";
            if (!rawData && !localName && !review && !silent && !rules && !count && !picker &&
                !clean && !preview && !indent && !search && !userMenu && !emojiMenu &&
                !imageSearch && !imageZoom) continue;
            const auto path=root/("local-"+name+".vencord.js");
            if (fs::exists(path)) return false;
            {
                const auto source=vencord::compile(archive,entry);
                std::ofstream stream(path,std::ios::binary);
                stream<<source.script;
                stream.close();
                if (!stream) return false;
            }
            bool registered=false,direct=false;
            compat::JsCompatRuntime runtime(client,{},path);
            runtime.setPanelDpiResolver([](HWND){return 96u;});
            runtime.setCommandWindow([&](bool has,bool draftOnly){registered=has;direct=draftOnly;});
            runtime.enableNativePanel();
            commands::Screen commands;
            const auto fail=[&](const char* part) {
                RECT mark{};
                if (centeredDialog(runtime,client,560,mark))
                    saveDialog(runtime,mark,root/("issue-"+name+".png"));
                std::printf("Controls %.1100s\n",runtime.debugRun(R"JS(
                    JSON.stringify([document.activeElement?.tagName,document.bpDialog?.querySelector("textarea")?.value,
                        ...[...document.bpDialog?.querySelectorAll("*")||[]].filter(node=>node.props?.onClick || node.props?.["aria-label"]).map(node=>{
                            const {x,y,width,height}=node.getBoundingClientRect();
                            return [node.tagName,node.props["aria-label"],node.className,x,y,width,height];
                        })])
                )JS").c_str());
                std::printf("FAIL local draft %s %s %ls %ls %.230s\n",name.c_str(),part,
                    runtime.error().c_str(),runtime.lastError().c_str(),
                    runtime.debugRun("String(document.bpDialog?.textContent)").c_str());
                return false;
            };
            const auto call=[&](const std::string& request) {
                const auto message=commands.receive(runtime.commandView(request));
                if (!message.empty()) std::printf("FAIL local action %ls\n",message.c_str());
                return message.empty();
            };
            if (imageZoom && !runtime.loadStorage(root/L"data",L"zoom-options")) return fail("image option storage");
            if (clean && !runtime.loadStorage(root/L"data",L"approved-data-draft")) return fail("offline data");
            if (!runtime.start() || !runtime.invokeLifecycle("start") || !registered ||
                !direct || !call({}) || commands.commands.size()!=1 || !commands.commands.front().localDraft ||
                !call(commands.choose(0)) || !commands.fields.empty() ||
                runtime.debugRun("!document.bpDialog && !globalThis.BetterPhoenixComposer")!="true")
                return fail("registration");
            // A one-shot reviewed excerpt is independent of command selection.
            for (const auto& invalid:std::array<std::string,4>{
                    R"({"openDraft":true,"reviewedText":null})",
                    R"({"openDraft":true,"reviewedText":"\t "})",
                    R"({"openDraft":true,"reviewedText":"ab\u0000cd"})",
                    std::string(R"({"openDraft":true,"reviewedText":")")+std::string(2001,'x')+"\"}"}) {
                const auto reply=runtime.commandView(invalid);
                if (reply.find("\"error\"")==reply.npos || runtime.debugRun("!document.bpDialog")!="true")
                    return fail("unreviewable selection");
            }
            const auto initial=runtime.commandView(R"({"openDraft":true,"reviewedText":"sample\n雪 📬"})");
            if (initial.find("\"dialog\":true")==initial.npos || !pumpPanel(runtime,50) ||
                runtime.debugRun("document.bpDialog.querySelector('textarea').value")!="sample\n雪 📬")
                return fail("reviewed draft");
            if (search) {
                SettingControl trigger;
                if (!findSetting(runtime,L"Text actions",trigger)) return fail("missing draft text actions");
                const auto& box=trigger.box;
                if (!clickPanel(runtime,client,(box.left+box.right)/2,(box.top+box.bottom)/2) ||
                    !pumpPanel(runtime,75)) return fail("draft text action");
                const auto editorWindow=testEdit(runtime);
                const auto popup=popupFor(runtime.keyboardPanel());
                if (!editorWindow || !popup || popup==editorWindow ||
                    runtime.debugRun("String(document.getSelection())")!="sample\n雪 📬" ||
                    runtime.debugRun("!!document.popup")!="true") return fail("full native selection popup");
                SendMessageW(popup,WM_KEYDOWN,VK_ESCAPE,0);
                if (!pumpPanel(runtime,50) || IsWindow(popup) || !IsWindow(editorWindow) ||
                    runtime.debugRun("!!document.popup")!="false") return fail("cancel text actions");
                SendMessageW(editorWindow,WM_KEYDOWN,VK_ESCAPE,0);
                if (!pumpPanel(runtime,40) || IsWindow(editorWindow)) return fail("close native selection");
                std::puts("PASS original Vencord text actions on the reviewed multiline selection and dismissal");
            }
            if (preview) {
                SettingControl eye;
                const auto deadline=GetTickCount64()+1500;
                while (!findSetting(runtime,L"Preview Message",eye)) {
                    if (GetTickCount64()>=deadline || !pumpPanel(runtime,20)) return fail("preview shared text");
                }
                const auto& box=eye.box;
                if (!clickPanel(runtime,client,(box.left+box.right)/2,(box.top+box.bottom)/2) ||
                    !pumpPanel(runtime,50) ||
                    runtime.debugRun(R"JS(document.bpDialog.querySelector('[role="article"]')?.textContent)JS")!="sample\n雪 📬")
                    return fail("original preview of reviewed text");
            }
            if (runtime.commandView(R"({"openDraft":true,"reviewedText":"unexpected"})").find("\"error\"")==std::string::npos ||
                runtime.debugRun("document.bpDialog.querySelector('textarea').value")!="sample\n雪 📬")
                return fail("existing draft overwritten");
            if (!pumpPanel(runtime,50) || !runtime.keyboardPanel() || !focusSetting(runtime,"Local draft"))
                return fail("selection focus");
            dialogKey(runtime,VK_ESCAPE);
            if (!pumpPanel(runtime,50) || runtime.debugRun("!document.bpDialog && !document.bpEditorPreview")!="true")
                return fail("selection disposal");
            commands.pending=bp::commands::Request::list;
            if (!call({}) || commands.commands.size()!=1 || !commands.commands.front().localDraft ||
                !call(commands.choose(0))) return fail("registration after selection");
            const auto open=[&] {
                if (!call(commands.run()) || !commands.dialog || !commands.text.empty()) return false;
                RECT rect{};
                return pumpPanel(runtime,50) && centeredDialog(runtime,client,560,rect) &&
                    runtime.debugRun("document.bpDialog.querySelector('textarea')?.value===''")=="true";
            };
            if (!open()) return fail("open");
            const auto click=[&](const wchar_t* text) {
                SettingControl item;
                if (!findSetting(runtime,text,item)) return false;
                const auto& box=item.box;
                return clickPanel(runtime,client,(box.left+box.right)/2,(box.top+box.bottom)/2) && pumpPanel(runtime,40);
            };
            if (preview) {
                SettingControl hidden;
                if (findSetting(runtime,L"Preview Message",hidden)) return fail("visible on empty draft");
                if (runtime.debugRun(R"JS(
                    globalThis.seenDraft=[];
                    BdApi.Webpack.getByKeys("dispatch","subscribe").subscribe("DRAFT_CHANGE", e => {
                        const store=BdApi.Webpack.getStore("DraftStore");
                        seenDraft.push([e.channelId,store.getDraft(e.channelId,e.draftType)]);
                    });
                    true
                )JS")!="true") return fail("draft listener");
            }
            if (!focusSetting(runtime,"Local draft")) return fail("focus");
            dialogKey(runtime,VK_RETURN);
            auto input=testEdit(runtime);
            if (!input || !SetWindowTextW(input,L"hello\r\nworld")) return fail("input");
            SendMessageW(input,EM_SETSEL,0,5);
            runtime.tick();
            if (rawData || localName || review) {
                // All data is supplied by the test. No Discord records, real
                // clipboard, link navigation or review service are accessed.
                if (runtime.debugRun(R"JS(
                    globalThis.copied=[];
                    BetterPhoenixUI.copy=text=>{copied.push(text);return true;};
                    !globalThis.BetterPhoenixMenus && document.bpDialog.textContent.includes("Local actions only")
                )JS")!="true") return fail("partial menu notice");
                struct Selection { const wchar_t* text; const char* type; const wchar_t* copy; };
                constexpr Selection inputs[]={
                    {L"[@sample](https://discord.com/users/123456789012345678)","User",L"Copy User Data"},
                    {L"https://discord.com/channels/123456789012345678","Guild",L"Copy Guild Data"},
                    {L"<#123456789012345678>","Channel",L"Copy Channel Data"},
                    {L"<@&123456789012345678>","Role",L"Copy Role Data"}
                };
                for (int index=0;index<(rawData?4:review?2:1);++index) {
                    const auto& test=inputs[index];
                    if (!SetWindowTextW(input,test.text)) return fail("reference field");
                    SendMessageW(input,EM_SETSEL,0,-1);
                    const auto timer=SetTimer(nullptr,0,800,[](HWND,UINT,UINT_PTR id,DWORD) {
                        KillTimer(nullptr,id);
                        EndMenu();
                    });
                    SendMessageW(input,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(input),-1);
                    if (timer) KillTimer(nullptr,timer);
                    if (!pumpPanel(runtime,50)) return fail("reference popup");
                    runtime.tick();
                    auto menu=popupFor(runtime.keyboardPanel());
                    const auto title=rawData ? "View Raw" : review ? "View Reviews" : "Edit User";
                    const auto content=runtime.debugRun("String(document.popup?.textContent)");
                    if (!menu || menu==input || content.find(title)==content.npos ||
                        content.find("Google")!=content.npos) return fail("typed reference callback");
                    if (review) {
                        SendMessageW(menu,WM_KEYDOWN,VK_ESCAPE,0);
                        runtime.tick();
                        if (!pumpPanel(runtime,45) || IsWindow(menu) || !IsWindow(input))
                            return fail("dismiss without a request");
                        continue;
                    }
                    SendMessageW(menu,WM_KEYDOWN,rawData?VK_HOME:VK_END,0);
                    runtime.tick();
                    SendMessageW(menu,WM_KEYDOWN,VK_RETURN,0);
                    runtime.tick();
                    if (!pumpPanel(runtime,100) || IsWindow(menu)) return fail("open nested action");
                    const auto dialog=runtime.debugRun("document.bpDialog?.textContent");
                    if (rawData) {
                        if (dialog.find(std::string("Raw ")+test.type+" Data")==dialog.npos ||
                            dialog.find("123456789012345678")==dialog.npos ||
                            (index==0 && dialog.find("sample")==dialog.npos) ||
                            !click(test.copy) || runtime.debugRun(R"JS(
                                JSON.parse(copied.at(-1)).id==="123456789012345678" &&
                                Object.keys(JSON.parse(copied.at(-1))).every(key=>["id","username"].includes(key))
                            )JS")!="true") return fail("raw reference data");
                        dialogKey(runtime,VK_ESCAPE);
                    } else {
                        if (dialog.find("Edit User sample")==dialog.npos || !focusSetting(runtime,"Display name"))
                            return fail("named profile");
                        dialogKey(runtime,VK_RETURN);
                        if (!typeSetting(runtime,L"Local display",VK_TAB) || !pumpPanel(runtime,50) ||
                            !click(L"Save") || !pumpPanel(runtime,80) ||
                            runtime.debugRun(R"JS(
                                Vencord.Plugins.plugins.EditUsers.settings.store.users?.["123456789012345678"]?.username
                            )JS")!="Local display") return fail("save local override");
                    }
                    if (!pumpPanel(runtime,50) || !focusSetting(runtime,"Local draft"))
                        return fail("return to local reference");
                    dialogKey(runtime,VK_RETURN);
                    input=testEdit(runtime);
                    if (!input) return fail("restore editor");
                }
                if (!SetWindowTextW(input,L"hello\r\nworld")) return fail("restore selection");
                SendMessageW(input,EM_SETSEL,0,5);
                std::printf("PASS original typed menus %s, %s\n",name.c_str(),
                    rawData ? "four raw dialogs and captured copies" :
                    review ? "two items and dismissal without a request" : "named profile and local override");
            }
            if (imageSearch || imageZoom) {
                if (runtime.debugRun(R"JS(
                    globalThis.links=[];
                    BetterPhoenixUI.open=address=>{ links.push(address); return true; };
                    !globalThis.BetterPhoenixMenus && document.bpDialog.textContent.includes("Local actions only")
                )JS")!="true") return fail("local menu scope");
                const std::wstring url=L"https://images.example.org/a%20b.png?w=360&h=200";
                if (!SetWindowTextW(input,(L"left "+url+L" right").c_str())) return fail("image URL");
                SendMessageW(input,EM_SETSEL,5,5+url.size());
                const auto timer=SetTimer(nullptr,0,800,[](HWND,UINT,UINT_PTR id,DWORD){KillTimer(nullptr,id); EndMenu();});
                SendMessageW(input,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(input),-1);
                if (timer) KillTimer(nullptr,timer);
                if (!pumpPanel(runtime,65)) return fail("image context");
                const auto popup=popupFor(runtime.keyboardPanel());
                if (!popup || popup==input || runtime.debugRun(R"JS(
                    links.length===0 && document.popup?.textContent.includes("Copy image link") &&
                    !document.popup.textContent.includes("Search with Google")
                )JS")!="true") return fail("image provider");
                auto press=[&](WPARAM action) {
                    SendMessageW(popup,WM_KEYDOWN,action,0);
                    runtime.tick();
                };
                if (imageSearch) {
                    if (runtime.debugRun("document.popup.textContent.includes('Search Image')")!="true")
                        return fail("original image menu");
                    press(VK_DOWN);
                    press(VK_DOWN);
                    press(VK_RIGHT);
                    press(VK_RETURN);
                    if (runtime.debugRun(R"JS(links.length===1 && links[0]==="https://lens.google.com/uploadbyurl?url=" +
                        encodeURIComponent("https://images.example.org/a%20b.png?w=360&h=200"))JS")!="true")
                        return fail("image search command");
                } else {
                    if (runtime.debugRun(R"JS(
                        document.popup.textContent.includes("Square Lens") &&
                        document.popup.textContent.includes("Nearest Neighbour") &&
                        document.popup.textContent.includes("Zoom")
                    )JS")!="true") return fail("image options");
                    press(VK_DOWN);
                    press(VK_DOWN);
                    press(VK_RETURN);
                    if (runtime.debugRun("Vencord.Plugins.plugins.ImageZoom.settings.store.square")!="true")
                        return fail("change original image option");
                }
                if (!pumpPanel(runtime,55) || IsWindow(popup) || !IsWindow(input) ||
                    !SetWindowTextW(input,L"hello\r\nworld")) return fail("image menu dismissal");
            }
            if (userMenu || emojiMenu) {
                // The original plugin creates and handles the item. Capture
                // only its request to write text. Never touch the clipboard.
                if (runtime.debugRun(R"JS(
                    globalThis.copied=[];
                    const capture=text=>{copied.push(text);return true;};
                    BetterPhoenixUI.copy=capture;
                    BetterPhoenixUI.copy===capture && !globalThis.BetterPhoenixMenus
                )JS")!="true") return fail("capture clipboard output");
                for (int turn=0;turn<2;++turn) {
                    const wchar_t* token=userMenu ?
                        (turn ? L"<@!123456789012345678>" : L"<@123456789012345678>") :
                        (turn ? L"<a:wave:123456789012345678>" : L"<:wave:123456789012345678>");
                    const std::wstring line=std::wstring(L"skip ")+token+L" more";
                    if (!SetWindowTextW(input,line.c_str())) return fail("reference input");
                    SendMessageW(input,EM_SETSEL,5,line.size()-5);
                    const auto cancel=SetTimer(nullptr,0,800,[](HWND,UINT,UINT_PTR id,DWORD) {
                        KillTimer(nullptr,id);
                        EndMenu();
                    });
                    SendMessageW(input,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(input),-1);
                    if (cancel) KillTimer(nullptr,cancel);
                    if (!pumpPanel(runtime,60)) return fail("reference menu frame");
                    const auto menu=popupFor(runtime.keyboardPanel());
                    const auto text=runtime.debugRun("String(document.popup?.textContent)");
                    if (!menu || menu==input || text.find(userMenu ? "Copy User URL" : "Copy Emoji Markdown")==text.npos ||
                        text.find("Google")!=text.npos || runtime.debugRun("String(copied.length)")!=std::to_string(turn)) {
                        std::printf("Reference menu %.160s\n",text.c_str());
                        return fail("original reference action");
                    }
                    SendMessageW(menu,WM_KEYDOWN,VK_DOWN,0);
                    SendMessageW(menu,WM_KEYDOWN,VK_DOWN,0);
                    SendMessageW(menu,WM_KEYDOWN,VK_RETURN,0);
                    if (!pumpPanel(runtime,45) || IsWindow(menu) || !IsWindow(input)) return fail("return from reference");
                    const auto expected=userMenu ? "<https://discord.com/users/123456789012345678>" :
                        (turn ? "<a:wave:123456789012345678>" : "<:wave:123456789012345678>");
                    const auto actual=runtime.debugRun("String(copied.at(-1))");
                    if (actual!=expected || runtime.debugRun("String(copied.length)")!=std::to_string(turn+1)) {
                        std::printf("Reference output %.160s\n",actual.c_str());
                        return fail("original copy action");
                    }
                }
                if (!SetWindowTextW(input,L"hello\r\nworld")) return fail("restore draft after reference");
                std::printf("PASS original reference actions %s, native selection, keyboard, captured copy and return\n",name.c_str());
            }
            if (search) {
                // Only the external endpoint is captured. The menu, selection,
                // command and search actions all come from the installed code.
                if (runtime.debugRun(R"JS(
                    globalThis.requested=[];
                    BetterPhoenixUI.open=address=>{requested.push(address); return true;};
                    typeof open==="function" && !globalThis.BetterPhoenixMenus
                )JS")!="true") return fail("selection hooks");
                for (int pointer=0;pointer<2;++pointer) {
                    if (!SetWindowTextW(input,L"skip\r\nA & B ✨ more")) return fail("selection text");
                    SendMessageW(input,EM_SETSEL,6,13);
                    POINT where{20,26};
                    if (!ClientToScreen(input,&where)) return fail("selection anchor");
                    const auto cancel=SetTimer(nullptr,0,800,[](HWND,UINT,UINT_PTR id,DWORD) {
                        KillTimer(nullptr,id);
                        EndMenu();
                    });
                    SendMessageW(input,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(input),
                        pointer ? MAKELPARAM(where.x,where.y) : -1);
                    if (cancel) KillTimer(nullptr,cancel);
                    if (!pumpPanel(runtime,60)) return fail("selection frame");
                    const auto menu=popupFor(runtime.keyboardPanel());
                    if (!menu || menu==input || runtime.debugRun("String(document.getSelection())")!="A & B ✨")
                        return fail("native selection menu");
                    if (pointer) SendMessageW(menu,WM_MOUSEMOVE,0,MAKELPARAM(30,20));
                    else {
                        SendMessageW(menu,WM_KEYDOWN,VK_DOWN,0);
                        SendMessageW(menu,WM_KEYDOWN,VK_RIGHT,0);
                    }
                    runtime.tick();
                    RECT area{};
                    if (!GetClientRect(menu,&area) || area.right!=480 || area.bottom<200) return fail("selection flyout");
                    if (pointer) chooseMenuItem(runtime,menu,274,30);
                    else {
                        SendMessageW(menu,WM_KEYDOWN,VK_DOWN,0);
                        SendMessageW(menu,WM_KEYDOWN,VK_RETURN,0);
                    }
                    if (!pumpPanel(runtime,45) || IsWindow(menu) || !IsWindow(input))
                        return fail("return from selection");
                }
                if (runtime.debugRun(R"JS(requested.length===2 &&
                    requested[0]==="https://duckduckgo.com/?q=A%20%26%20B%20%E2%9C%A8" &&
                    requested[1]==="https://www.google.com/search?q=A%20%26%20B%20%E2%9C%A8")JS")!="true")
                    return fail("original selection commands");
                if (!SetWindowTextW(input,L"hello\r\nworld")) return fail("restore draft");
                std::puts("PASS original selection menu native Unicode keyboard pointer and two captured links");
            }
            if (count && runtime.debugRun("document.bpDialog.textContent.replace(/\\s/g,'').includes('5/11/2000')")!="true")
                return fail("live selection");
            SendMessageW(input,WM_KEYDOWN,VK_TAB,0);
            if (!pumpPanel(runtime,45) || IsWindow(input) ||
                runtime.debugRun("document.bpDialog.querySelector('textarea').value==='hello\\nworld'")!="true")
                return fail("commit");
            if (imageSearch || imageZoom) {
                if (!focusSetting(runtime,"Local draft")) return fail("image focus");
                dialogKey(runtime,VK_RETURN);
                if (!typeSetting(runtime,L"https://cdn.example.org/right.jpg",VK_TAB) ||
                    !pumpPanel(runtime,45) || !click(L"Image actions")) return fail("whole image action");
                const auto popup=popupFor(runtime.keyboardPanel());
                if (!popup || runtime.debugRun("document.popup?.textContent").find(
                    imageSearch ? "Search Image" : "Square Lens")==std::string::npos)
                    return fail("whole image menu");
                SendMessageW(popup,WM_KEYDOWN,VK_ESCAPE,0);
                if (!pumpPanel(runtime,40) || IsWindow(popup) || runtime.debugRun("links.length")!=(imageSearch?"1":"0"))
                    return fail("image action closed");
                std::printf("PASS original image actions %s, selection, link and dismissal\n",name.c_str());
            }
            if (userMenu || emojiMenu) {
                const auto plain=runtime.debugRun("document.bpDialog.textContent");
                if (plain.find(userMenu ? "user mention or profile link" : "custom emoji code")==std::string::npos ||
                    plain.find(userMenu ? "custom emoji code" : "user mention")!=std::string::npos ||
                    plain.find("User actions")!=std::string::npos || plain.find("Emoji actions")!=std::string::npos)
                    return fail("reference actions in plain text");
                const std::string token=userMenu ? "https://discord.com/users/123456789012345678" :
                    "<:hello:123456789012345678>";
                if (!focusSetting(runtime,"Local draft")) return fail("whole reference focus");
                dialogKey(runtime,VK_RETURN);
                if (!typeSetting(runtime,std::wstring(token.begin(),token.end()).c_str(),VK_TAB) || !pumpPanel(runtime,45) ||
                    !click(userMenu ? L"User actions" : L"Emoji actions")) return fail("whole reference button");
                const auto popup=popupFor(runtime.keyboardPanel());
                if (!popup || runtime.debugRun("document.popup?.textContent").find(
                    userMenu ? "Copy User URL" : "Copy Emoji Markdown")==std::string::npos)
                    return fail("whole reference menu");
                SendMessageW(popup,WM_KEYDOWN,VK_ESCAPE,0);
                if (!pumpPanel(runtime,35) || IsWindow(popup) || runtime.debugRun("copied.length")!="2")
                    return fail("whole reference cancellation");
            }
            if (rules) {
                if (runtime.debugRun(R"JS(
                    Vencord.Plugins.plugins.TextReplace.settings.store.stringRules=[{find:"hello",replace:"hi"}];
                    true
                )JS")!="true") return fail("set rule");
            }
            if (silent && !click(L"Enable Silent Message")) return fail("button");
            if (picker) {
                if (!click(L"Insert Timestamp")) return fail("timestamp button");
                if (!click(L"Date and time")) return fail("nested date field");
                auto field=testEdit(runtime,DATETIMEPICK_CLASSW);
                SYSTEMTIME local{2028,2,0,29,17,36,0,0};
                if (!field || !SendMessageW(field,DTM_SETSYSTEMTIME,GDT_VALID,reinterpret_cast<LPARAM>(&local)))
                    return fail("native date");
                SendMessageW(field,WM_KEYDOWN,VK_RETURN,0);
                if (!pumpPanel(runtime,40) || !click(L"Insert") ||
                    runtime.debugRun(R"JS(/^<t:\d+(?::\w)?> \nworld$/.test(document.bpDialog.querySelector('textarea')?.value))JS")!="true")
                    return fail("replace selected text");
            }
            if (clean) {
                if (!focusSetting(runtime,"Local draft")) return fail("URL focus");
                dialogKey(runtime,VK_RETURN);
                if (!typeSetting(runtime,L"https://example.org/page?keep=ok&utm_source=sample",VK_TAB) ||
                    !pumpPanel(runtime,35) || !click(L"Preview changes")) return fail("URL preview");
                if (runtime.debugRun("document.bpDialog.querySelectorAll('textarea')[1]?.props.value")!=
                        "https://example.org/page?keep=ok" ||
                    runtime.debugRun("document.bpDialog.querySelector('textarea').value.endsWith('utm_source=sample')")!="true")
                    return fail("original URL rule or unchanged source field");
            }
            if (preview) {
                if (!click(L"Preview Message") || runtime.debugRun(R"JS(
                    document.bpDialog.querySelector('[role="article"]')?.textContent
                )JS")!="hello\nworld") return fail("message preview");
                if (!replyLinesVisible(runtime)) return fail("two rendered preview lines");
                if (runtime.debugRun(R"JS(
                    (() => {
                        const store=BdApi.Webpack.getStore("DraftStore");
                        const [id, text]=seenDraft.at(-1);
                        return !!id && text==="hello\nworld" && store.getDraft(id,0)===text &&
                            !store.getDraft("unrelated",0) && !store.getDraft(id,1);
                    })()
                )JS")!="true") return fail("draft scope");
            }
            if (indent) {
                if (!focusSetting(runtime,"Local draft")) return fail("code focus");
                dialogKey(runtime,VK_RETURN);
                if (!typeSetting(runtime,L"```cpp\n    int x = 3;\n      return x;\n```",VK_TAB) || !pumpPanel(runtime,40))
                    return fail("code input");
                for (const auto* action : { L"Preview changes", L"Preview edit" }) {
                    if (!click(action) || runtime.debugRun("document.bpDialog.querySelectorAll('textarea')[1]?.props.value")!=
                        "```cpp\nint x = 3;\n  return x;\n```" ||
                        runtime.debugRun("document.bpDialog.querySelector('textarea').value")!=
                        "```cpp\n    int x = 3;\n      return x;\n```") return fail("before send/edit");
                }
            }
            if (silent || rules) {
                if (!click(L"Preview changes")) return fail("preview");
                const auto result=runtime.debugRun("document.bpDialog.querySelectorAll('textarea')[1]?.props.value");
                if (result!=(silent?"@silent hello\nworld":"hi\nworld") ||
                    runtime.debugRun("document.bpDialog.querySelector('textarea').value==='hello\\nworld'")!="true")
                    return fail("original transformation");
                if (silent && (!click(L"Preview changes") ||
                    runtime.debugRun("document.bpDialog.querySelectorAll('textarea')[1]?.props.value")!="hello\nworld"))
                    return fail("one-shot reset");
            }
            RECT rect{};
            if (!centeredDialog(runtime,client,560,rect) ||
                !saveDialog(runtime,rect,root/("draft-"+name+".png"))) return fail("capture");
            dialogKey(runtime,VK_ESCAPE);
            if (runtime.debugRun("!document.bpDialog && !document.bpEditorPreview")!="true" || !open())
                return fail("discard or reopen");
            if (preview && runtime.debugRun(R"JS(
                (() => {
                    const [id, text]=seenDraft.at(-1);
                    const next=VencordHost.localDraft;
                    if (text || next.owns(id) || BdApi.Webpack.getStore("DraftStore").getDraft(id,0)) return false;
                    try { next.sendBotMessage(id,{content:"late"}); return false; }
                    catch { return !document.bpDialog.querySelector('[role="article"]'); }
                })()
            )JS")!="true") return fail("stale local reply");
            if (!runtime.invokeLifecycle("stop") || registered || direct ||
                runtime.debugRun("!VencordHost.localDraft && !document.bpDialog && !document.bpEditorPreview && !document.body.firstChild")!="true")
                return fail("disable with dialog open");
            if (imageZoom && !runtime.flushStorage(true)) return fail("image preferences");
            runtime.stop();
            if (imageZoom) {
                compat::JsCompatRuntime fresh(client,{},path);
                fresh.setCommandWindow([](bool,bool){});
                fresh.enableNativePanel();
                if (!fresh.loadStorage(root/L"data",L"zoom-options") || !fresh.start() ||
                    !fresh.invokeLifecycle("start") ||
                    fresh.debugRun("Vencord.Plugins.plugins.ImageZoom.settings.store.square")!="true" ||
                    !fresh.invokeLifecycle("stop")) return fail("restore original image option");
                fresh.stop();
            }
            if (!fs::remove(path)) return false;
            ++covered;
            std::printf("PASS original local draft %s input, discard, reopen and disable\n",name.c_str());
        }
        return covered==(dataReady ? 15u : 14u);
    } catch (const std::exception& error) {
        std::printf("FAIL local draft %s\n",error.what());
        return false;
    }
}
} // namespace bp::test
