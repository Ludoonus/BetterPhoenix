// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <ole2.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <memory>
#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <string_view>
#include "automation_start.hpp"
#include "titlebar_anchor.hpp"
#include "window_event.hpp"
#include "panel_occlusion.hpp"

#pragma comment(lib, "uiautomationcore.lib")

namespace bp::compat::panel {
// UI Automation supplies screen coordinates. A reply spanning two window
// origins can confirm size, but never gives a trustworthy new offset.
struct AccountFreshness {
    ULONGLONG measured{},moving{};
    void confirm(ULONGLONG now) { measured=now; moving=0; }
    bool usable(ULONGLONG now,bool sameView) const {
        return (measured && now-measured<=2000) || (sameView && moving && now-moving<=250);
    }
    // A menu query can take longer than an account lookup. Publish an
    // unchanged, independently verified row before asking for popup geometry.
    // A new group, viewport, DPI or ID set still needs a full layout commit.
    void beforeMenus(ULONGLONG now,bool sameView,const RECT& previous,const RECT& reply) {
        if (sameView && !IsRectEmpty(&reply) && EqualRect(&previous,&reply)) confirm(now);
    }
    // Publishing a confirmed growth only removes space from the old
    // plugin row. Keep the old cutout on contraction until the menu query
    // completes. Never project a new group or a different screen position.
    bool protectGrowth(ULONGLONG now,bool sameGroup,RECT& slot,const RECT& reply) {
        if (!sameGroup || !usable(now,true) || IsRectEmpty(&slot) || IsRectEmpty(&reply) ||
            reply.top<0 || reply.top>=slot.top || reply.bottom!=slot.bottom ||
            reply.left!=slot.left || reply.right!=slot.right) return false;
        slot=reply;
        confirm(now);
        return true;
    }
    // Return true only if the panel needs another layout pass.
    bool translated(ULONGLONG now,bool sameView,RECT& slot,const RECT& reply) {
        if (!sameView || IsRectEmpty(&slot) || IsRectEmpty(&reply)) {
            moving=0;
            return false;
        }
        const auto height=reply.bottom-reply.top;
        if (slot.right-slot.left!=reply.right-reply.left || height>slot.bottom ||
            !usable(now,true)) {
            // A new column or an expired anchor needs a stable measurement.
            slot={};
            measured=moving=0;
            return true;
        }
        moving=now;
        // The account group grows up from the bottom. Keep the verified
        // bottom and both horizontal edges, even if the window has moved.
        if (height==slot.bottom-slot.top) return false;
        slot.top=slot.bottom-height;
        return true;
    }
};

// Resolve the semantic account group on the external client's UIA provider.
// Prefer stable control IDs. Only older providers need button names. No process-wide
// scans, content reads, fixed sidebar offsets or input automation.
class AccountAnchor {
public:
    enum class Scope { account, menus, titlebar };
private:
    const Scope scope_;
    const bool watchVoice_;
    bool voiceKnown_{},inVoice_{};
    using Element = Microsoft::WRL::ComPtr<IUIAutomationElement>;
    using Collection = Microsoft::WRL::ComPtr<IUIAutomationElementArray>;
    using Condition = Microsoft::WRL::ComPtr<IUIAutomationCondition>;
    HWND client_;
    DWORD pid_{};
    struct Signal {
        std::mutex mutex;
        std::condition_variable wake;
        bool resized{};
    };
    // Windows may deliver a final callback after removal. Neither the
    // provider nor its callback owns the anchor, HWND or plugin runtime.
    class BoundsChanged final : public Microsoft::WRL::RuntimeClass<
        Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,IUIAutomationPropertyChangedEventHandler> {
        std::weak_ptr<Signal> signal_;
    public:
        explicit BoundsChanged(const std::shared_ptr<Signal>& signal):signal_(signal) {}
        HRESULT STDMETHODCALLTYPE HandlePropertyChangedEvent(IUIAutomationElement*,PROPERTYID id,VARIANT) override {
            if (id==UIA_BoundingRectanglePropertyId) {
                if (auto signal=signal_.lock()) {
                    { std::lock_guard lock(signal->mutex); signal->resized=true; }
                    signal->wake.notify_one();
                }
            }
            return S_OK;
        }
    };
    struct Watch {
        IUIAutomation* api;
        Element target;
        bool subscribed{};
        Microsoft::WRL::ComPtr<BoundsChanged> handler;
        explicit Watch(IUIAutomation* automation):api(automation) {}
        ~Watch() { reset(); }
        void reset() {
            if (subscribed) api->RemovePropertyChangedEventHandler(target.Get(),handler.Get());
            subscribed=false;
            target.Reset();
        }
        void follow(const Element& next,const std::shared_ptr<Signal>& signal) {
            if (target.Get()==next.Get()) return;
            reset();
            if (!next) return;
            if (!handler) handler=Microsoft::WRL::Make<BoundsChanged>(signal);
            PROPERTYID property=UIA_BoundingRectanglePropertyId;
            // A provider may not implement events. Keep polling and avoid
            // repeating a failed registration on every idle sample.
            target=next;
            subscribed=handler && SUCCEEDED(api->AddPropertyChangedEventHandlerNativeArray(
                target.Get(),TreeScope_Element,nullptr,handler.Get(),&property,1));
        }
    };
    const std::shared_ptr<Signal> signal_=std::make_shared<Signal>();
    std::mutex& mutex_=signal_->mutex;
    std::condition_variable& wake_=signal_->wake;
    bool stopping_{},invalidated_{},usesIds_{};
    HWND notify_{};
    UINT update_{};
    WindowEvent focus_, menus_, visibility_, viewportChanges_;
    Popovers popovers_{};
    RECT bounds_{}, viewport_{};
    RECT lastClient_{}; // Accessed only by the owner of viewportChanges_.
    ULONGLONG nextCheckOnMove_{};
    ULONGLONG lastResize_{};
    UINT sampledDpi_{};
    AccountFreshness freshness_;
    std::thread thread_;

    static Condition control(IUIAutomation* api, LONG type) {
        VARIANT id{};
        id.vt = VT_I4;
        id.lVal = type;
        Condition result;
        api->CreatePropertyCondition(UIA_ControlTypePropertyId, id, &result);
        return result;
    }

    static Condition accountGroup(IUIAutomation* api,IUIAutomationCondition* group) {
        VARIANT role{};
        role.vt=VT_BSTR;
        role.bstrVal=SysAllocString(L"user-panels");
        if (!role.bstrVal) return {};
        Condition id,result;
        const auto status=api->CreatePropertyCondition(UIA_AutomationIdPropertyId,role,&id);
        VariantClear(&role);
        if (SUCCEEDED(status) && id) api->CreateAndCondition(group,id.Get(),&result);
        return result;
    }

    // Only a voice-status mount needs this query. Ask the verified account
    // group for a visible leave button. Never return any UIA text, channel
    // identifier, member list or provider pointer to the plugin.
    static Condition voiceControl(IUIAutomation* api) {
        const auto button=control(api,UIA_ButtonControlTypeId);
        auto named=[&](const wchar_t* label) {
            VARIANT name{};
            name.vt=VT_BSTR;
            name.bstrVal=SysAllocString(label);
            Condition result;
            if (name.bstrVal) api->CreatePropertyCondition(UIA_NamePropertyId,name,&result);
            VariantClear(&name);
            return result;
        };
        const auto disconnect=named(L"Disconnect"),call=named(L"Leave Call"),voice=named(L"Leave Voice");
        IUIAutomationCondition* choices[]{disconnect.Get(),call.Get(),voice.Get()};
        VARIANT hidden{};
        hidden.vt=VT_BOOL;
        hidden.boolVal=VARIANT_FALSE;
        VARIANT active{};
        active.vt=VT_BOOL;
        active.boolVal=VARIANT_TRUE;
        Condition labels,visible,enabled,result;
        if (!button || !disconnect || !call || !voice ||
            FAILED(api->CreateOrConditionFromNativeArray(choices,3,&labels)) || !labels ||
            FAILED(api->CreatePropertyCondition(UIA_IsOffscreenPropertyId,hidden,&visible)) || !visible ||
            FAILED(api->CreatePropertyCondition(UIA_IsEnabledPropertyId,active,&enabled)) || !enabled)
            return {};
        IUIAutomationCondition* all[]{button.Get(),labels.Get(),visible.Get(),enabled.Get()};
        if (FAILED(api->CreateAndConditionFromNativeArray(all,4,&result))) return {};
        return result;
    }

    static bool matches(IUIAutomation* api,IUIAutomationElement* group,bool identified) {
        const auto button=control(api,UIA_ButtonControlTypeId);
        const auto property=identified ? UIA_AutomationIdPropertyId : UIA_NamePropertyId;
        Microsoft::WRL::ComPtr<IUIAutomationCacheRequest> request;
        Collection buttons;
        int count{};
        if (!button || FAILED(api->CreateCacheRequest(&request)) || !request ||
            FAILED(request->AddProperty(property)) ||
            FAILED(group->FindAllBuildCache(TreeScope_Descendants,button.Get(),request.Get(),&buttons)) || !buttons ||
            FAILED(buttons->get_Length(&count)) || count>64) return false;
        bool settings=false,microphone=false,sound=false;
        for (int j=0;j<count;++j) {
            Element entry;
            if (FAILED(buttons->GetElement(j,&entry)) || !entry) continue;
            BSTR text{};
            const auto status=identified ? entry->get_CachedAutomationId(&text) : entry->get_CachedName(&text);
            if (SUCCEEDED(status) && text) {
                const std::wstring_view name(text,SysStringLen(text));
                if (identified) {
                    settings|=name==L"user-panel-settings";
                    microphone|=name==L"user-panel-mute";
                    sound|=name==L"user-panel-deafen";
                } else {
                    settings|=name==L"User Settings";
                    microphone|=name==L"Mute" || name==L"Unmute";
                    sound|=name==L"Deafen" || name==L"Undeafen";
                }
            }
            SysFreeString(text);
        }
        return settings && microphone && sound;
    }

    bool measure(IUIAutomationElement* group, RECT view, RECT& area,bool identified) const {
        POINT origin{};
        RECT screen{};
        if (!ClientToScreen(client_, &origin) || FAILED(group->get_CurrentBoundingRectangle(&screen))) return false;
        OffsetRect(&screen, -origin.x, -origin.y);
        const auto dpi = GetDpiForWindow(client_);
        if (!dpi) return false;
        const LONG width = MulDiv(screen.right - screen.left, 96, dpi);
        const LONG height = MulDiv(screen.bottom - screen.top, 96, dpi);
        if (screen.left < 0 || screen.top < view.bottom / 2 || screen.left > view.right / 3 ||
            screen.right > view.right || screen.bottom > view.bottom ||
            width < 210 || width > 850 || height < 28 || (!identified && height > 190)) return false;
        area = screen;
        return true;
    }

    Element locate(IUIAutomation* api,RECT view,RECT& area,bool& identified) const {
        Element root;
        const auto group=control(api,UIA_GroupControlTypeId);
        if (!group || FAILED(api->ElementFromHandle(client_,&root)) || !root) return {};
        const auto named=accountGroup(api,group.Get());
        for (const bool exact:{true,false}) {
            if (exact && !named) continue;
            Collection groups;
            int count{};
            if (FAILED(root->FindAll(TreeScope_Descendants,exact ? named.Get() : group.Get(),&groups)) ||
                !groups || FAILED(groups->get_Length(&count)) || count>1024) return {};
            if (!count) continue;
            Element found;
            for (int i=0;i<count;++i) {
                Element item;
                RECT candidate{};
                if (FAILED(groups->GetElement(i,&item)) || !item ||
                    !measure(item.Get(),view,candidate,exact) || !matches(api,item.Get(),exact)) continue;
                if (found) return {};
                found=item;
                area=candidate;
            }
            // If the client provides a named account group, never substitute
            // an overlapping ancestor because one of its buttons was missing.
            identified=exact;
            return found;
        }
        return {};
    }

    // Inspect only descendants of the selected Phoenix client. Include the
    // focused element in the same geometry query as menus. No channel names,
    // document text, global keyboard state or additional event hooks.
    static void includeFocus(IUIAutomation* api,Condition& popups,IUIAutomationTreeWalker** lists) {
        const auto list=control(api,UIA_ListControlTypeId);
        const auto tree=control(api,UIA_TreeControlTypeId);
        VARIANT yes{};
        yes.vt=VT_BOOL;
        yes.boolVal=VARIANT_TRUE;
        Condition containers,focused,combined;
        if (list && tree && SUCCEEDED(api->CreateOrCondition(list.Get(),tree.Get(),&containers)) &&
            SUCCEEDED(api->CreatePropertyCondition(UIA_HasKeyboardFocusPropertyId,yes,&focused)) &&
            SUCCEEDED(api->CreateOrCondition(popups.Get(),focused.Get(),&combined)) &&
            SUCCEEDED(api->CreateTreeWalker(containers.Get(),lists)) && *lists)
            popups=combined;
    }

    static bool popoverBounds(IUIAutomation* api,IUIAutomationElement* root,IUIAutomationCondition* types,
                              IUIAutomationCacheRequest* cache,IUIAutomationTreeWalker* lists,
                              POINT origin,RECT view,RECT account,Popovers& result) {
        if (!api || !root || !types || !cache) return false;
        Collection elements;
        int count{};
        if (FAILED(root->FindAllBuildCache(TreeScope_Descendants,types,cache,&elements)) || !elements ||
            FAILED(elements->get_Length(&count))) return false;
        if (count>64) { result.full=true; return true; }
        for (int i=0;i<count;++i) {
            Element item;
            RECT r{},intersection{};
            BOOL offscreen{};
            if (FAILED(elements->GetElement(i,&item)) || !item ||
                FAILED(item->get_CachedBoundingRectangle(&r))) return false;
            if (IsRectEmpty(&r) || (SUCCEEDED(item->get_CachedIsOffscreen(&offscreen)) && offscreen)) continue;
            OffsetRect(&r,-origin.x,-origin.y);
            if (!IntersectRect(&intersection,&r,&view)) continue;
            CONTROLTYPEID role{};
            if (lists && FAILED(item->get_CachedControlType(&role))) return false;
            if (!lists || role==UIA_MenuControlTypeId || role==UIA_ToolTipControlTypeId ||
                role==UIA_WindowControlTypeId) {
                result.add(intersection);
                continue;
            }
            if (role!=UIA_ListItemControlTypeId && role!=UIA_TreeItemControlTypeId &&
                role!=UIA_HyperlinkControlTypeId && role!=UIA_ButtonControlTypeId &&
                role!=UIA_DataItemControlTypeId) continue;
            if (intersection.left>=account.right || intersection.right<=account.left ||
                intersection.top>=account.top) continue;
            Element parent;
            RECT list{};
            CONTROLTYPEID container{};
            if (FAILED(lists->GetParentElementBuildCache(item.Get(),cache,&parent)) || !parent ||
                FAILED(parent->get_CachedControlType(&container)) ||
                (container!=UIA_ListControlTypeId && container!=UIA_TreeControlTypeId) ||
                FAILED(parent->get_CachedBoundingRectangle(&list))) continue;
            OffsetRect(&list,-origin.x,-origin.y);
            result.focus(intersection,list,account);
        }
        return true;
    }

    bool project(const RECT& view,RECT& result) const {
        result=bounds_;
        if (!EqualRect(&view,&viewport_)) {
            if (!usesIds_ || bounds_.right>view.right || view.bottom<=0) return false;
            // Keep a recognized bottom-aligned group pinned until the
            // provider supplies the new viewport's measured geometry.
            OffsetRect(&result,0,view.bottom-viewport_.bottom);
            if (result.top<view.bottom/2 || result.bottom>view.bottom) return false;
        }
        return true;
    }

    void invalidate() {
        { std::lock_guard lock(mutex_); invalidated_=true; }
        wake_.notify_one();
    }

    void sample() {
        Microsoft::WRL::ComPtr<IUIAutomation> api;
        Condition popups,voice;
        Microsoft::WRL::ComPtr<IUIAutomationTreeWalker> lists;
        Microsoft::WRL::ComPtr<IUIAutomationCacheRequest> geometry;
        if (!uia::startReader(mutex_,wake_,stopping_,[&] {
            // Build a complete subscription on each attempt. A failed
            // cache request must not silently disable popup cutouts.
            api.Reset();
            lists.Reset();
            popups.Reset();
            geometry.Reset();
            if (FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&api))) ||
                !api) return false;
            if (watchVoice_ && !(voice=voiceControl(api.Get()))) return false;
            if (!notify_) return true;
            const auto menu=control(api.Get(),UIA_MenuControlTypeId);
            const auto tip=control(api.Get(),UIA_ToolTipControlTypeId);
            const auto dialog=control(api.Get(),UIA_WindowControlTypeId);
            IUIAutomationCondition* roles[]{menu.Get(),tip.Get(),dialog.Get()};
            if (!menu || !tip || !dialog || FAILED(api->CreateOrConditionFromNativeArray(roles,3,&popups)) ||
                !popups || FAILED(api->CreateCacheRequest(&geometry)) || !geometry ||
                FAILED(geometry->AddProperty(UIA_BoundingRectanglePropertyId)) ||
                FAILED(geometry->AddProperty(UIA_IsOffscreenPropertyId))) return false;
            if (scope_==Scope::menus) return true;
            if (FAILED(geometry->AddProperty(UIA_ControlTypePropertyId))) return false;
            includeFocus(api.Get(),popups,&lists);
            return lists!=nullptr;
        })) return;
        Element cached,root;
        TitlebarReader titlebar;
        TitlebarRefresh header;
        RECT headerSlot{};
        Watch watch(api.Get());
        unsigned polls{},misses{},settle{};
        DWORD retryDelay{};
        ULONGLONG nextCheck{},nextVoice{};
        bool inVoice=false,voiceKnown=false;
        bool requested=false,identified=false;
        for (;;) {
            DWORD pid{};
            RECT view{}, area{};
            bool sampledHeader=false,reusedAccount=false;
            if (!GetWindowThreadProcessId(client_, &pid) || pid != pid_) return;
            const UINT dpi = GetDpiForWindow(client_);
            POINT before{},end{};
            const bool positioned=ClientToScreen(client_,&before)!=FALSE;
            const bool visible=dpi && IsWindowVisible(client_) && !IsIconic(client_) && GetClientRect(client_, &view);
            if (scope_==Scope::account && visible) {
                if (cached && (!measure(cached.Get(),view,area,identified) ||
                    (++polls % 10 == 0 && !matches(api.Get(),cached.Get(),identified)))) cached.Reset();
                reusedAccount=cached!=nullptr;
                if (!cached) {
                    cached = locate(api.Get(),view,area,identified);
                    nextVoice=0;
                }
            } else if (scope_==Scope::titlebar && visible) {
                // Coordinate-only window moves already follow the client.
                // Avoid querying the accessibility tree on every such event.
                const auto now=GetTickCount64();
                if (header.due(now,view,dpi,cached!=nullptr,requested)) {
                    sampledHeader=true;
                    cached=titlebar.locate(api.Get(),client_,pid_,view,dpi,area);
                    headerSlot=area;
                    header={view,dpi,now};
                } else area=headerSlot;
            } else {
                cached.Reset();
                header={};
            }
            if (voice && cached && GetTickCount64()>=nextVoice) {
                Element button;
                voiceKnown=SUCCEEDED(cached->FindFirst(TreeScope_Descendants,voice.Get(),&button));
                inVoice=voiceKnown && button;
                // Focus events and window movement may arrive in bursts.
                // Do not perform an accessibility walk for each event.
                nextVoice=GetTickCount64()+500;
            }
            // A provider returns screen bounds. Do not cache an offset
            // measured across two different client origins during a drag.
            const bool observed=(scope_!=Scope::titlebar || sampledHeader) && positioned && ClientToScreen(client_,&end);
            const bool stableOrigin=observed && end.x==before.x && end.y==before.y;
            if (observed && !stableOrigin) {
                std::unique_lock pause(mutex_);
                if (scope_==Scope::titlebar) {
                    // Never reuse an offset measured across two screen origins.
                    if (visible && sampledDpi_==dpi && EqualRect(&view,&viewport_) && !IsRectEmpty(&bounds_) &&
                        freshness_.usable(GetTickCount64(),true)) freshness_.moving=GetTickCount64();
                    header={};
                    cached.Reset();
                } else if (scope_==Scope::account) {
                    const bool sameView=visible && cached && sampledDpi_==dpi && usesIds_==identified &&
                        EqualRect(&view,&viewport_);
                    if (freshness_.translated(GetTickCount64(),sameView,bounds_,area) && notify_)
                        PostMessageW(notify_,update_,TRUE,0);
                }
                if (wake_.wait_for(pause,std::chrono::milliseconds(24),[&]{return stopping_;})) return;
                requested=true;
                continue;
            }
            const auto sampledAt=GetTickCount64();
            if (notify_ && scope_!=Scope::menus) {
                if (cached) {
                    std::lock_guard lock(mutex_);
                    const bool same=sampledDpi_==dpi && usesIds_==identified && EqualRect(&view,&viewport_);
                    // The geometry call already confirmed the new occupied
                    // strip. Do not let a slow popup provider hold up that
                    // cutout or the worker's move to its new position.
                    if (freshness_.protectGrowth(sampledAt,same && reusedAccount && identified &&
                            stableOrigin,bounds_,area))
                        PostMessageW(notify_,update_,TRUE,0);
                    else freshness_.beforeMenus(sampledAt,same,bounds_,area);
                }
                watch.follow(cached,signal_);
            }
            Popovers latest;
            bool measured=false;
            const bool inspect=scope_==Scope::menus ? visible : cached!=nullptr;
            if (notify_ && inspect && (requested || GetTickCount64()>=nextCheck)) {
                POINT origin{},after{};
                if (!root) api->ElementFromHandle(client_,&root);
                measured=ClientToScreen(client_,&origin) &&
                    popoverBounds(api.Get(),root.Get(),popups.Get(),geometry.Get(),lists.Get(),origin,view,area,latest) &&
                    ClientToScreen(client_,&after) && after.x==origin.x && after.y==origin.y;
                if (!measured) root.Reset();
                nextCheck=GetTickCount64()+(measured && latest.empty() ? 1800 : 300);
            }
            std::unique_lock lock(mutex_);
            const RECT current=cached ? area : RECT{};
            // Phoenix can report the old group even on a fresh UIA lookup.
            // Keep the last verified anchor during a brief settling period.
            // Popup geometry and shutdown still run on every wake.
            const auto now=GetTickCount64();
            const bool settling=visible && usesIds_ && !IsRectEmpty(&bounds_) && sampledDpi_==dpi && lastResize_ &&
                now-lastResize_<500 && (!cached || area.bottom-view.bottom!=bounds_.bottom-viewport_.bottom);
            retryDelay=settling ? (retryDelay ? std::min<DWORD>(128,retryDelay*2) : 16) : 0;
            const bool reflow=!settling && scope_!=Scope::menus &&
                (!EqualRect(&bounds_,&current) || sampledDpi_!=dpi || !EqualRect(&viewport_,&view) ||
                 (watchVoice_ && cached && (inVoice!=inVoice_ || voiceKnown!=voiceKnown_)));
            if (!inspect && !settling) { latest={}; measured=true; nextCheck=0; }
            const bool changed=measured && latest!=popovers_;
            if (measured) popovers_=latest;
            if (!settling) {
                usesIds_=cached && identified;
                voiceKnown_=cached && voiceKnown;
                inVoice_=voiceKnown_ && inVoice;
                bounds_=current;
                viewport_=view;
                sampledDpi_=dpi;
                // Menu completion is not a new measurement of the account row.
                freshness_.confirm(sampledAt);
            }
            if (notify_ && (changed || reflow)) PostMessageW(notify_,update_,reflow,0);
            const auto ready=[&]{ return stopping_ || invalidated_ || signal_->resized; };
            // Menus on a sprite, toast or document do not need an account
            // search or an idle timer. Retain a fallback while a menu is open
            // in case a provider omits the closing notification.
            if (requested || measured) misses=0;
            // Two popups can share a button while a tooltip fades beside a
            // menu. Some providers omit the hide event. Bound the extra reads
            // to four stable samples and stop immediately on a clear view.
            if (changed) settle=popovers_.count>1 ? 4u : popovers_.count ? 1u : 0u;
            else if (settle) --settle;
            if (scope_==Scope::menus && popovers_.empty() && (measured || ++misses>=2)) wake_.wait(lock,ready);
            else {
                // A provider can move a menu after its opening event. Follow
                // changes promptly, then back off once its bounds stabilize.
                // Don't add an idle interval on top of a slow menu scan. A
                // blocked provider must still hit the two-second expiry.
                const auto delay=settle ? 32u : retryDelay ? retryDelay :
                    cached && now-sampledAt>=600 ? 32u :
                    !popovers_.empty() || scope_==Scope::menus ? 300 : cached ? 600 : 2500;
                wake_.wait_for(lock,std::chrono::milliseconds(delay),ready);
            }
            if (stopping_) return;
            requested=invalidated_ || !popovers_.empty();
            invalidated_=false;
            // Batch focus changes from one menu opening. Never query UIA
            // in the callback, on the renderer or on the plugin thread.
            if ((requested || signal_->resized) &&
                wake_.wait_for(lock,std::chrono::milliseconds(8),[&]{return stopping_;})) return;
            requested|=invalidated_;
            invalidated_=false;
            signal_->resized=false;
        }
    }

public:
    AccountAnchor(HWND client,DWORD pid,HWND notify=nullptr,UINT update=0,Scope scope=Scope::account,
                  bool watchVoice=false)
        : scope_(scope),watchVoice_(watchVoice && scope==Scope::account),client_(client),pid_(pid),
          notify_(notify),update_(update),thread_([this] {
        if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            sample();
            CoUninitialize();
        }
    }) {
        if (!notify_) return;
        const auto refresh=[](void* self,LONG,LONG) { static_cast<AccountAnchor*>(self)->invalidate(); };
        focus_.listen(client_,EVENT_OBJECT_FOCUS,this,refresh,true);
        if (scope_!=Scope::menus) {
            // Some providers omit bounds events as the native controls grow.
            // Briefly check their size during motion, without an idle timer.
            GetClientRect(client_,&lastClient_);
            viewportChanges_.listen(client_,EVENT_OBJECT_LOCATIONCHANGE,this,[](void* self,LONG object,LONG child) {
                if (object!=OBJID_WINDOW || child!=CHILDID_SELF) return;
                auto& anchor=*static_cast<AccountAnchor*>(self);
                RECT current{};
                if (!GetClientRect(anchor.client_,&current)) return;
                if (EqualRect(&current,&anchor.lastClient_)) {
                    if (anchor.scope_==Scope::titlebar) return;
                    const auto now=GetTickCount64();
                    if (now<anchor.nextCheckOnMove_) return;
                    anchor.nextCheckOnMove_=now+48;
                    { std::lock_guard lock(anchor.mutex_); anchor.signal_->resized=true; }
                    anchor.wake_.notify_one();
                    return;
                }
                anchor.lastClient_=current;
                std::lock_guard lock(anchor.mutex_);
                anchor.lastResize_=GetTickCount64();
                anchor.signal_->resized=true;
                anchor.wake_.notify_one();
                if (anchor.usesIds_ || anchor.scope_==Scope::titlebar) PostMessageW(anchor.notify_,anchor.update_,TRUE,0);
            },true);
        }
        // The client can open a context menu or tooltip without transferring
        // keyboard focus. Only this client HWND may wake the geometry reader.
        menus_.listen(client_,EVENT_SYSTEM_MENUSTART,this,refresh,true,EVENT_SYSTEM_MENUPOPUPEND);
        visibility_.listen(client_,EVENT_OBJECT_SHOW,this,[](void* self,LONG object,LONG) {
            if (object==OBJID_CLIENT || object==OBJID_WINDOW) static_cast<AccountAnchor*>(self)->invalidate();
        },true,EVENT_OBJECT_HIDE);
    }
    ~AccountAnchor() {
        viewportChanges_.reset();
        visibility_.reset();
        menus_.reset();
        focus_.reset();
        { std::lock_guard lock(mutex_); stopping_ = true; }
        wake_.notify_one();
        // An in-process provider can be servicing a final WM_GETOBJECT on
        // this window thread. Dispatch only synchronous sends while it exits.
        // Leave posted messages, input and timers in the owning message loop.
        if (pid_==GetCurrentProcessId() && GetWindowThreadProcessId(client_,nullptr)==GetCurrentThreadId()) {
            const HANDLE handle=thread_.native_handle();
            while (MsgWaitForMultipleObjectsEx(1,&handle,INFINITE,QS_SENDMESSAGE,MWMO_INPUTAVAILABLE)==WAIT_OBJECT_0+1) {
                MSG message{};
                PeekMessageW(&message,nullptr,0,0,PM_NOREMOVE|PM_QS_SENDMESSAGE);
            }
        }
        thread_.join();
    }
    bool usesIds() { std::lock_guard lock(mutex_); return usesIds_; }
    Popovers popovers() { std::lock_guard lock(mutex_); return popovers_; }
    // Between the native group's expansion and the worker's next layout
    // pass, protect the new controls from both old pixels and hit targets.
    Popovers accountObstructions(RECT slot,const SIZE* presenting=nullptr) {
        RECT view{};
        if (presenting) view={0,0,presenting->cx,presenting->cy};
        const bool valid=presenting || GetClientRect(client_,&view)!=FALSE;
        std::lock_guard lock(mutex_);
        if (scope_!=Scope::account) return popovers_;
        auto cuts=popovers_;
        RECT protectedArea{},overlap{};
        if (!valid || IsRectEmpty(&bounds_) || !project(view,protectedArea)) cuts.full=true;
        else if (IntersectRect(&overlap,&protectedArea,&slot)) cuts.add(overlap);
        return cuts;
    }
    bool owns(HWND w, DWORD pid,Scope scope=Scope::account) const {
        return w==client_ && pid==pid_ && scope==scope_;
    }
    HWND client() const { return client_; }
    bool menusOnly() const { return scope_==Scope::menus; }
    bool watchesVoice() const { return watchVoice_; }
    bool read(RECT view, RECT& result, UINT dpi, bool* voice=nullptr) {
        std::lock_guard lock(mutex_);
        const bool changed=sampledDpi_!=dpi || !EqualRect(&view,&viewport_);
        if (changed && !signal_->resized && (!lastResize_ || GetTickCount64()-lastResize_>=500)) {
            signal_->resized=true;
            wake_.notify_one();
        }
        if (!dpi || sampledDpi_!=dpi || !freshness_.usable(GetTickCount64(),!changed) || IsRectEmpty(&bounds_)) return false;
        if (voice) {
            if (!voiceKnown_) return false;
            *voice=inVoice_;
        }
        return project(view,result);
    }
};
} // namespace bp::compat::panel
