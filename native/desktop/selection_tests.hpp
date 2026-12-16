// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "selection_review.hpp"
#include "navigation_tracker.hpp"
#include <cstdio>
#include <stdexcept>

namespace bp::test {
// Exercise a real UI Automation text provider in our own test process.
// The interactive runner restores focus and generates no keyboard input.
namespace review_test {
struct Case {
    int button{};
    std::wstring expected;
    ULONGLONG deadline{};
    bool checked{};
};
inline thread_local Case* pending{};
inline void CALLBACK inspect(HWND owner,UINT,UINT_PTR timer,DWORD) noexcept {
    if (!pending) return;
    const auto w=GetActiveWindow();
    if (!w || GetWindow(w,GW_OWNER)!=owner || !IsWindowVisible(w)) {
        if (GetTickCount64()>=pending->deadline) {
            const auto popup=GetWindow(owner,GW_ENABLEDPOPUP);
            if (popup && GetWindow(popup,GW_OWNER)==owner) PostMessageW(popup,WM_CLOSE,0,0);
        }
        return;
    }
    KillTimer(owner,timer);
    const auto field=GetDlgItem(w,622);
    wchar_t text[4002]{},name[96]{};
    pending->checked=GetFocus()==GetDlgItem(w,IDCANCEL) &&
        GetDlgItemTextW(w,621,name,static_cast<int>(std::size(name))) &&
        std::wstring_view(name)==L"A&B Open" &&
        (GetWindowLongW(GetDlgItem(w,623),GWL_STYLE)&ES_READONLY) &&
        GetDlgItemTextW(w,623,name,static_cast<int>(std::size(name))) &&
        std::wstring_view(name)==L"example.plugin.js" &&
        field && (GetWindowLongW(field,GWL_STYLE)&ES_READONLY) &&
        GetWindowTextW(field,text,static_cast<int>(std::size(text))) &&
        pending->expected==text;
    if (pending->checked) SendDlgItemMessageW(w,pending->button,BM_CLICK,0,0);
    if (IsWindow(w)) PostMessageW(w,WM_CLOSE,0,0);
}
template<typename Open>
bool review(HWND owner,int action,const selected_text::Result& excerpt,Open& open) {
    Case test{action,std::wstring(1993,L'a')+L"\r\n☀ end",GetTickCount64()+3000};
    if (!SetTimer(owner,101,16,inspect)) return false;
    pending=&test;
    struct Reset {
        HWND owner;
        ~Reset() { KillTimer(owner,101); pending=nullptr; }
    } reset{owner};
    int calls{};
    const bool accepted=selected_text::reviewSelection(owner,L"A&B\nOpen",L"example.plugin.js",excerpt,[&](const std::string& request) {
        ++calls;
        if (action!=IDYES || calls!=1) return false;
        using namespace winrt::Windows::Data::Json;
        const auto payload=JsonObject::Parse(winrt::to_hstring(request));
        return payload.Size()==2 && payload.GetNamedBoolean(L"openDraft") &&
            payload.GetNamedString(L"reviewedText")==excerpt.text && open(owner,request);
    });
    return test.checked && accepted==(action==IDYES) && calls==(action==IDYES ? 1 : 0);
}
inline bool confirmEdit(HWND owner,int action) {
    Case test{action,L"Replacement",GetTickCount64()+3000};
    if (!SetTimer(owner,102,16,inspect)) return false;
    pending=&test;
    const bool accepted=selected_text::Review(true).show(owner,L"A&B Open",L"example.plugin.js",test.expected);
    KillTimer(owner,102);
    pending=nullptr;
    return test.checked && accepted==(action==IDYES);
}
} // namespace review_test

template<typename Open>
bool selectedText(Open open) {
    using namespace selected_text;
    const auto previous=GetForegroundWindow();
    const auto app=GetModuleHandleW(nullptr);
    const HWND w=CreateWindowExW(WS_EX_TOOLWINDOW,L"Static",L"BetterPhoenix selection test",
        WS_OVERLAPPED|WS_CAPTION,250,180,810,610,nullptr,nullptr,app,nullptr);
    if (!w) return false;
    struct Restore {
        HWND owner,previous;
        ~Restore() {
            if (GetForegroundWindow()==owner && IsWindow(previous)) SetForegroundWindow(previous);
            DestroyWindow(owner);
        }
    } restore{w,previous};
    const auto check=[](bool ok,const char* reason) { if (!ok) throw std::runtime_error(reason); };
    const auto pump=[] {
        MSG m{};
        while (PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        MsgWaitForMultipleObjectsEx(0,nullptr,6,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    };
    try {
        const auto add=[&](DWORD style,LPCWSTR text,int y) {
            const auto h=CreateWindowExW(0,L"EDIT",text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOVSCROLL|style,
                15,y,400,54,w,nullptr,app,nullptr);
            check(h!=nullptr,"field");
            return h;
        };
        const HWND first=add(ES_MULTILINE,L"never sent sample\r\nsecond row ignore",10);
        const HWND password=add(ES_PASSWORD,L"placeholder",88);
        const HWND second=add(0,L"peer",166);
        const HWND hidden=add(0,L"hidden",244);
        ShowWindow(hidden,SW_HIDE);
        add(WS_DISABLED,L"disabled",322);
        ShowWindow(w,SW_SHOWNORMAL);
        ShowWindow(w,SW_SHOW);
        UpdateWindow(w);
        SetForegroundWindow(w);
        SetFocus(first);
        for (int i=0;i<12;++i) pump();
        const auto focusDeadline=GetTickCount64()+1200;
        while (GetForegroundWindow()!=w && GetTickCount64()<focusDeadline) {
            SetActiveWindow(w);
            SetForegroundWindow(w);
            SetFocus(first);
            pump();
        }
        if (GetForegroundWindow()!=w || GetFocus()!=first) {
            GUITHREADINFO state{sizeof(state)};
            const bool known=GetGUIThreadInfo(0,&state)!=FALSE;
            std::printf("FAIL test field activation: foreground=%d active=%d focus=%d visible=%d enabled=%d menu=%d\n",
                GetForegroundWindow()==w,GetActiveWindow()==w,GetFocus()==first,IsWindowVisible(w)!=FALSE,
                IsWindowEnabled(w)!=FALSE,known && (state.flags&GUI_INMENUMODE)!=0);
            return false;
        }
        Reader reader;
        const auto pid=GetCurrentProcessId();
        const auto observe=[&] {
            auto job=std::async(std::launch::async,[w,pid] {
                if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return navigation::Fields{};
                struct Clean { ~Clean() { CoUninitialize(); } } clean;
                navigation::FieldReader fields;
                RECT view{};
                if (!fields.open(true) || !navigation::viewport(w,pid,view)) return navigation::Fields{};
                const auto now=GetTickCount64();
                const auto before=fields.read(w,pid,view,true,now);
                const auto after=fields.read(w,pid,view,false,now+1);
                for (size_t i=0;i<after.size();++i)
                    if (before[i].focus!=after[i].focus || !EqualRect(&before[i].area,&after[i].area))
                        return navigation::Fields{};
                return after;
            });
            while (job.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) pump();
            return job.get();
        };
        RECT primary{},peer{};
        check(GetWindowRect(first,&primary) && GetWindowRect(second,&peer),"expected edit bounds");
        for (auto field:{first,second}) {
            SetFocus(field);
            const auto boxes=observe();
            int count=0;
            for (const auto& box:boxes) {
                if (IsRectEmpty(&box.area)) continue;
                const bool main=EqualRect(&box.area,&primary)!=FALSE;
                check((main || EqualRect(&box.area,&peer)) && box.focus==(field==(main ? first : second)),
                      "edit focus, hidden, disabled and password isolation");
                count+=main ? 1 : 4;
            }
            check(count==5,"expected two visible normal edit fields");
        }
        {
            constexpr UINT changed=WM_APP+303;
            RECT viewport{};
            check(navigation::viewport(w,pid,viewport),"edit viewport");
            navigation::Tracker tracker(w,pid,{false,false,true,true},w,changed);
            // Wait only for cache notifications, without a manager timer.
            const auto waitForFocus=[&](HWND field,bool opening) {
                SetFocus(field);
                tracker.sample(viewport,opening,false,true,true);
                const auto until=GetTickCount64()+3000;
                MSG msg{};
                while (GetTickCount64()<until) {
                    while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                        if (msg.hwnd==w && msg.message==changed) {
                            const auto result=tracker.sample(viewport,false,false,false,true);
                            int count=0;
                            for (const auto& position:result) {
                                if (IsRectEmpty(&position.area)) continue;
                                const bool a=EqualRect(&position.area,&primary)!=FALSE;
                                if ((!a && !EqualRect(&position.area,&peer)) ||
                                    position.focus!=(field==(a ? first : second))) return false;
                                count+=a ? 1 : 4;
                            }
                            return count==5;
                        }
                        TranslateMessage(&msg);
                        DispatchMessageW(&msg);
                    }
                    MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                }
                return false;
            };
            check(waitForFocus(first,true) && waitForFocus(second,false) && waitForFocus(first,false),
                  "event-driven field focus on disposable controls");
            std::puts("PASS native field reader delivers focus changes without a polling timer");
        }
        SetFocus(first);
        std::puts("PASS native field discovery, cached bounds, focus, password, hidden and disabled exclusion");
        const auto excerpt=[&](HWND h,int start,int end,bool change=false) {
            SetFocus(h);
            SendMessageW(h,EM_SETSEL,static_cast<WPARAM>(start),static_cast<LPARAM>(end));
            check(reader.begin(w,pid),"launch");
            check(!reader.begin(w,pid),"overlap");
            if (change) SetFocus(password);
            while (!reader.ready() && !reader.expired()) pump();
            return reader.take();
        };
        check(!reader.begin(w,pid+1),"foreign PID");
        check(!reader.begin(first,pid),"wrong window");
        check(excerpt(first,11,25).text==L"sample\nsecond","exact excerpt only");
        check(excerpt(first,0,0).text.empty(),"caret");
        check(excerpt(password,0,-1).text.empty(),"password");
        check(excerpt(first,0,6,true).text.empty(),"focus changed");
        // Only an unchanged whole field can be edited. Original plugins still
        // receive partial selections, without permission to return text.
        check(!excerpt(second,1,3).target,"partial text offered an edit");
        const auto original=excerpt(second,0,-1);
        check(original.target && original.text==L"peer","whole field could not be identified");
        check(!excerpt(password,0,-1).target,"password offered an edit");
        check(SetWindowTextW(first,L"peer")!=FALSE,"seed same text elsewhere");
        const auto otherField=excerpt(first,0,-1);
        check(otherField.target!=original.target,"another field reused the destination");
        check(SetWindowTextW(second,L"changed")!=FALSE,"change reviewed text");
        const auto stale=excerpt(second,0,-1);
        check(stale.target && stale.target!=original.target,"changed value reused the destination");
        const auto offer=[&](const Result& latest,std::wstring_view body,DWORD input) {
            return selected_text::replace(w,pid,original.target,latest,body,input,GetTickCount64()+700);
        };
        check(offer(stale,L"changed again",lastInput())==Edit::changed &&
              offer(otherField,L"changed again",lastInput())==Edit::changed,"stale proposal accepted");
        check(SetWindowTextW(second,L"peer")!=FALSE,"restore review value");
        const auto same=excerpt(second,0,-1);
        check(same.target==original.target,"stable selection lost identity");
        check(offer(same,L"send\n",lastInput())==Edit::changed &&
              offer(same,L"jump\t",lastInput())==Edit::changed &&
              offer(same,L"send\r",lastInput())==Edit::changed &&
              offer(same,L"peer",lastInput())==Edit::changed &&
              offer(same,L"sample",0)==Edit::changed,"control or expired input accepted");
        check(!compat::draftLine(L"line\u2028break") && !compat::draftLine(std::wstring(2001,L'A')) &&
              !compat::draftLine(std::wstring(1,static_cast<wchar_t>(0xd801))) &&
              compat::draftLine(L"Hello \U0001f604"),"plain text contract");
        check(review_test::confirmEdit(w,IDCANCEL) && review_test::confirmEdit(w,IDYES),"explicit replacement review");
        std::puts("PASS reviewed edit field identity, changed text, partial, control, input, cancel and explicit confirmation");
        std::wstring many(2001,L'x');
        check(SetWindowTextW(first,many.c_str())!=FALSE,"seed");
        check(excerpt(first,0,-1).state==State::invalid,"limit");
        check(excerpt(first,0,2000).text.size()==2000,"maximum");
        check(validate(L" \t\n").state==State::empty,"blank");
        check(validate(L"\u202E").state==State::invalid,"bidi");
        check(validate({L"x\0y",3}).state==State::invalid,"nul");
        check(validate(L"A\U0001f604B").text.size()==4,"emoji");
        const auto input=L"skip "+std::wstring(1993,L'a')+L"\r\n☀ end hidden";
        check(SetWindowTextW(first,input.c_str())!=FALSE,"preview input");
        auto passage=excerpt(first,5,2005);
        check(passage.state==State::available && passage.text.size()==1999,"preview selection");
        check(review_test::review(w,IDCANCEL,passage,open),"complete preview or cancel");
        // The manager is often in the tray when the user presses a
        // shortcut. Check the foreground after the real modal loop ends.
        const auto tray=CreateWindowExW(WS_EX_TOOLWINDOW,L"Static",L"Selection owner",WS_POPUP,
            0,0,1,1,nullptr,nullptr,app,nullptr);
        check(tray && !IsWindowVisible(tray),"hidden test owner");
        struct Tray { HWND w; ~Tray(){ DestroyWindow(w); } } cleanup{tray};
        auto checkRecipient=[&](HWND owner,const std::string&) {
            return owner==tray && !IsWindowVisible(tray) &&
                (GetForegroundWindow()==w || GetForegroundWindow()==tray);
        };
        check(review_test::review(tray,IDYES,passage,checkRecipient),"confirmation from the tray");
        check(review_test::review(w,IDYES,passage,open),"explicit consent");
        std::puts("PASS foreground text selection, password exclusion, full preview, cancel and consent");
        return true;
    } catch (const std::exception& e) {
        std::printf("FAIL selected text %s\n",e.what());
        return false;
    }
}
} // namespace bp::test
