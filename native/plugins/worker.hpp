// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "host.hpp"
#include "compat/application_start.hpp"
#include "compat/visual_endpoint.hpp"
#include "panel_limits.hpp"
#include "public_controls.hpp"
#include "shortcut_queue.hpp"
#include <optional>
#include <algorithm>
#include <cstdint>
#include <atomic>
#include <memory>

namespace bp::addon {

// One private, inherited, page-backed mapping per child. The parent writes
// identity before launch and updates the client window only on status changes.
// This is fault containment, not a sandbox for arbitrary native code.
struct Channel {
    static constexpr DWORD version=27;
    // A thread wakeup carries no data. The manager reads only validated
    // bounded records. Its normal status check recovers any lost wake.
    static constexpr UINT paletteChanged=WM_APP+74;
    static constexpr UINT controlsChanged=WM_APP+75;
    DWORD protocol, settingsOnly, managerThread, requestedData;
    enum Dialog : LONG { Waiting, Open, Closed };
    volatile LONG dialog;
    wchar_t id[257], entry[1024], error[512], notice[513];
    DWORD capabilities, hasSettings, shortcuts, navigation;
    // An edge carries no account, channel, server or accessibility data.
    // Retain the client stamp only until this notification is consumed.
    volatile LONG64 selectedClient;
    wchar_t shortcutSource[65];
    // A status count only. No plugin code or module text crosses the process boundary.
    volatile LONG pendingModules;
    volatile LONG commandRevision;
    ShortcutQueue shortcutKeys;
    volatile LONG settingsTicket;
    // Settings, command previews and logs share a single bounded request.
    enum View : LONG { Idle, Edit, ReadLog, Commands, Reply };
    volatile LONG viewState;
    startup::Snapshot managerStartup;
    char view[65536];
    panel_inspection::Mailbox inspection;
    // Only the selected media plugin is queried, on the existing manager
    // status timer. The worker sends app identities, never track contents.
    volatile LONG sourceQuery, sourceChange;
    wchar_t requested[256], selected[256], sources[32][256];
    DWORD sourceCount, connected;
    void updateSources(PluginHost& host, const std::wstring& plugin) {
        if (InterlockedCompareExchange(&sourceChange, 0, 0)) {
            const std::wstring source(requested, wcsnlen_s(requested, std::size(requested)));
            if (!host.selectMusicSource(plugin, source))
                publish(L"Could not switch players. Start playback and select the app again.");
            InterlockedExchange(&sourceChange, 0);
        }
        if (InterlockedCompareExchange(&sourceQuery, 0, 0) != 1) return;
        const auto list = host.musicSources(plugin);
        sourceCount = 0;
        for (const auto& name : list.available) {
            if (sourceCount == std::size(sources)) break;
            if (name.empty() || name.size() >= std::size(sources[0]) || name.find(L'\0') != std::wstring::npos) continue;
            wcscpy_s(sources[sourceCount++], name.c_str());
        }
        wcsncpy_s(selected, list.selected.c_str(), _TRUNCATE);
        connected = list.connected;
        InterlockedExchange(&sourceQuery, 2);
    }
    // A single writer and a single reader. A newer preview may replace an
    // unread one. Neither process waits on a suspended or exiting peer.
    enum : LONG { idle, writing, readyCss, reading };
    // Worker -> manager. The producer never blocks the UI, and an
    // untrusted worker cannot select the destination of a write.
    volatile LONG paletteState;
    StyleLayers palette;
    bool publishPalette(const StyleLayers& value) {
        if (!value.valid() || settingsOnly) return false;
        const bool notify=InterlockedCompareExchange(&paletteState,writing,idle)==idle;
        if (!notify && InterlockedCompareExchange(&paletteState,writing,readyCss)!=readyCss) return false;
        palette=value;
        InterlockedExchange(&paletteState,readyCss);
        if (notify && managerThread) PostThreadMessageW(managerThread,paletteChanged,0,0);
        return true;
    }
    void receivePalette(StyleLayers& last) {
        if (paletteState!=readyCss || InterlockedCompareExchange(&paletteState,reading,readyCss)!=readyCss) return;
        const auto next=palette;
        InterlockedExchange(&paletteState,idle);
        last=next.valid() && !settingsOnly ? next : StyleLayers{};
    }
    volatile LONG cssState;
    char css[maxPanelCssBytes+1];
    PanelAppearance appearance;
    bool publishCss(const std::string& sheet,const PanelAppearance& next={}) {
        if (sheet.size()>maxPanelCssBytes || !next.valid()) return false;
        if (InterlockedCompareExchange(&cssState,writing,idle)!=idle &&
            InterlockedCompareExchange(&cssState,writing,readyCss)!=readyCss) return false;
        appearance=next;
        memcpy(css,sheet.c_str(),sheet.size()+1);
        InterlockedExchange(&cssState,readyCss);
        return true;
    }
    void receiveCss(PluginHost& host) {
        if (cssState!=readyCss || InterlockedCompareExchange(&cssState,reading,readyCss)!=readyCss) return;
        std::string sheet(css,strnlen_s(css,std::size(css)));
        const auto current=appearance;
        InterlockedExchange(&cssState,idle);
        host.setPanelCss(sheet,current);
    }
    // Manager -> worker only. Keys are UTF-8, separated by NUL. Replace a
    // pending snapshot as a unit, never block the UI waiting for a reader.
    enum : LONG { registryIdle, registryWriting, registryReady, registryReading };
    volatile LONG registryState;
    DWORD registrySize, catalogRevision, themeSize, themeRevision, themeEnabled, useQuickCss;
    char themeMetadata[compat::maxThemeMetadata];
    char registry[64 * 1024];
    SharedControls controls;
    DWORD menuSize;
    char menu[compat::maxMenuBytes];
    bool publishRegistry(const PluginRegistrySnapshot& snapshot) {
        const auto& keys = snapshot.keys;
        if (snapshot.menu.size()>sizeof(menu) || keys.size() > sizeof(registry) || snapshot.themes.metadata.size() > sizeof(themeMetadata)) return false;
        if (InterlockedCompareExchange(&registryState, registryWriting, registryIdle) != registryIdle &&
            InterlockedCompareExchange(&registryState, registryWriting, registryReady) != registryReady) return false;
        themeRevision = snapshot.themes.revision;
        themeEnabled = snapshot.themes.enabled;
        useQuickCss = snapshot.themes.useQuickCss;
        themeSize = static_cast<DWORD>(snapshot.themes.metadata.size());
        memcpy(themeMetadata, snapshot.themes.metadata.data(), themeSize);
        menuSize=static_cast<DWORD>(snapshot.menu.size());
        memcpy(menu,snapshot.menu.data(),menuSize);
        catalogRevision = snapshot.revision;
        registrySize = static_cast<DWORD>(keys.size());
        memcpy(registry, keys.data(), keys.size());
        InterlockedExchange(&registryState, registryReady);
        return true;
    }
    void receiveRegistry(PluginHost& host) {
        if (registryState != registryReady ||
            InterlockedCompareExchange(&registryState, registryReading, registryReady) != registryReady) return;
        PluginRegistrySnapshot snapshot;
        snapshot.themes.revision = themeRevision;
        snapshot.themes.enabled = themeEnabled;
        snapshot.themes.useQuickCss = useQuickCss != 0;
        snapshot.themes.metadata.assign(themeMetadata, (std::min)(sizeof(themeMetadata), static_cast<size_t>(themeSize)));
        snapshot.menu.assign(menu,(std::min)(sizeof(menu),static_cast<size_t>(menuSize)));
        snapshot.revision = catalogRevision;
        snapshot.keys.assign(registry, (std::min)(sizeof(registry), static_cast<size_t>(registrySize)));
        InterlockedExchange(&registryState, registryIdle);
        host.adoptWorkerRegistry(snapshot);
    }
    // Worker -> manager. One bounded operation, even when a plugin issues
    // many switches in one callback. Nothing here can select a new file.
    volatile LONG changesState;
    compat::ThemeChanges changes;
    void sendChanges(PluginHost& host) {
        if (!host.hasThemeChanges()) return;
        if (InterlockedCompareExchange(&changesState, writing, idle) != idle) return;
        const auto delta = host.takeThemeChanges();
        const bool notify=changes.empty();
        if (delta.revision != changes.revision) changes = delta;
        else changes.append(delta);
        InterlockedExchange(&changesState, idle);
        if (notify && managerThread) PostThreadMessageW(managerThread,controlsChanged,0,0);
    }
    compat::ThemeChanges takeChanges() {
        if (InterlockedCompareExchange(&changesState, reading, idle) != idle) return {};
        const auto delta = changes;
        changes = {};
        InterlockedExchange(&changesState, idle);
        return delta;
    }
    // Keep requests separate from activation. Only the manager can approve
    // a change. Duplicate requests for the same target share a slot.
    enum : LONG { pendingReview = 4 };
    struct Proposal {
        volatile LONG state;
        DWORD revision, action;
        char id[1025];
    } proposals[8];

    // One bounded proposal, consumed once by the trusted manager. No target
    // window, selection identity or UI Automation interface enters the worker.
    volatile LONG draftState;
    DWORD draftTicket;
    ULONGLONG draftAt;
    wchar_t draftLine[compat::draftLimit+1];
    bool proposeDraft(DWORD ticket,std::wstring_view text) {
        if (!ticket || settingsOnly || !resolve() || !managerThread || !compat::draftLine(text) ||
            InterlockedCompareExchange(&draftState,writing,idle)!=idle) return false;
        draftTicket=ticket;
        draftAt=GetTickCount64();
        std::copy(text.begin(),text.end(),draftLine);
        draftLine[text.size()]=0;
        InterlockedExchange(&draftState,pendingReview);
        if (PostThreadMessageW(managerThread,controlsChanged,0,0)) return true;
        if (InterlockedCompareExchange(&draftState,writing,pendingReview)==pendingReview) {
            SecureZeroMemory(draftLine,sizeof(draftLine));
            InterlockedExchange(&draftState,idle);
        }
        return false;
    }
    std::optional<compat::DraftRequest> takeDraft() {
        if (draftState!=pendingReview ||
            InterlockedCompareExchange(&draftState,reading,pendingReview)!=pendingReview) return {};
        struct Release {
            Channel& c;
            ~Release() {
                SecureZeroMemory(c.draftLine,sizeof(c.draftLine));
                c.draftTicket=0;
                InterlockedExchange(&c.draftState,idle);
            }
        } release{*this};
        if (GetTickCount64()-draftAt>3000 || !draftTicket) return {};
        const size_t size=wcsnlen_s(draftLine,std::size(draftLine));
        if (!size || size>compat::draftLimit) return {};
        compat::DraftRequest request;
        request.ticket=draftTicket;
        request.text.assign(draftLine,size);
        if (!compat::draftLine(request.text)) return {};
        return request;
    }

    // One pending destination per worker. It expires if focus changes or
    // the manager was busy, and it cannot overwrite a plugin switch request.
    Proposal page;
    ULONGLONG requestedAt;
    bool openPage(const compat::PageRequest& request) {
        if (settingsOnly || !resolve() || request.plugin.size()>=sizeof(page.id) ||
            request.plugin.find('\0')!=std::string::npos ||
            InterlockedCompareExchange(&page.state,writing,idle)!=idle) return false;
        page.revision=request.revision;
        page.action=static_cast<DWORD>(request.page);
        memcpy(page.id,request.plugin.c_str(),request.plugin.size()+1);
        requestedAt=GetTickCount64();
        InterlockedExchange(&page.state,pendingReview);
        if (managerThread) PostThreadMessageW(managerThread,controlsChanged,0,0);
        return true;
    }
    std::optional<compat::PageRequest> takePage() {
        if (page.state!=pendingReview || InterlockedCompareExchange(&page.state,reading,pendingReview)!=pendingReview)
            return {};
        const auto elapsed=GetTickCount64()-requestedAt;
        const auto length=strnlen_s(page.id,sizeof(page.id));
        compat::PageRequest request{static_cast<compat::SettingsPage>(page.action),page.revision,
                                    std::string(page.id,length)};
        InterlockedExchange(&page.state,idle);
        using Page=compat::SettingsPage;
        if (elapsed>1500 || length>=sizeof(page.id) || request.page<Page::Themes || request.page>Page::Plugin ||
            (request.page==Page::Plugin)!=!request.plugin.empty()) return {};
        return request;
    }

    bool propose(const compat::PluginRequest& request) {
        if (request.id.empty() || request.id.size()>=sizeof(proposals[0].id) ||
            request.id.find('\0')!=std::string::npos) return false;
        Proposal* empty=nullptr;
        for (auto& slot:proposals) {
            const auto state=InterlockedCompareExchange(&slot.state,writing,pendingReview);
            if (state==idle && !empty) empty=&slot;
            if (state!=pendingReview) continue;
            const bool matches=request.id==slot.id;
            if (matches) {
                slot.revision=request.revision;
                slot.action=static_cast<DWORD>(request.action);
            }
            InterlockedExchange(&slot.state,pendingReview);
            if (matches) return true;
        }
        if (!empty || InterlockedCompareExchange(&empty->state,writing,idle)!=idle) return false;
        empty->revision=request.revision;
        empty->action=static_cast<DWORD>(request.action);
        memcpy(empty->id,request.id.c_str(),request.id.size()+1);
        InterlockedExchange(&empty->state,pendingReview);
        return true;
    }
    bool hasRequest() const {
        for (const auto& slot:proposals) if (slot.state==pendingReview) return true;
        return false;
    }
    std::optional<compat::PluginRequest> takeRequest() {
        for (auto& slot:proposals) {
            if (InterlockedCompareExchange(&slot.state,reading,pendingReview)!=pendingReview) continue;
            const auto n=strnlen_s(slot.id,sizeof(slot.id));
            const auto op=slot.action;
            const auto revision=slot.revision;
            std::string target(slot.id,n);
            InterlockedExchange(&slot.state,idle);
            if (n && n<sizeof(slot.id) && op>=1 && op<=3)
                return compat::PluginRequest{std::move(target),revision,static_cast<compat::PluginAction>(op)};
        }
        return {};
    }
    volatile LONG ready, stopping, hasNotice, panel;
    volatile LONG64 client, lastTick;
    VisualReport visuals;
    void bind(HWND window) {
        DWORD pid = 0;
        if (window) GetWindowThreadProcessId(window, &pid);
        const auto pair = (static_cast<ULONG64>(pid) << 32) | HandleToUlong(window);
        if (InterlockedExchange64(&client, static_cast<LONG64>(pair))!=static_cast<LONG64>(pair))
            InterlockedExchange64(&selectedClient,0);
    }
    HWND resolve() {
        const auto pair = static_cast<ULONG64>(InterlockedCompareExchange64(&client, 0, 0));
        const auto window = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(static_cast<DWORD>(pair)));
        DWORD pid = 0;
        if (!window || !GetWindowThreadProcessId(window, &pid) || pid != pair >> 32) return nullptr;
        return window;
    }
    void publish(const std::wstring& text) {
        if (text.empty() || InterlockedCompareExchange(&hasNotice, 0, 0)) return;
        wcsncpy_s(notice, text.c_str(), _TRUNCATE);
        InterlockedExchange(&hasNotice, 1);
    }
};

struct Mapping {
    HANDLE handle = nullptr;
    Channel* data = nullptr;
    ~Mapping() {
        if (data) UnmapViewOfFile(data);
        if (handle) CloseHandle(handle);
    }
    bool attach(HANDLE h) {
        handle = h;
        if (!handle) return false;
        data = static_cast<Channel*>(MapViewOfFile(h, FILE_MAP_WRITE, 0, 0, sizeof(Channel)));
        return data != nullptr;
    }
};

class Worker {
    // A reload can reuse a command revision or a process ID. Keep the
    // manager's per-instance identity out of the child process.
    inline static std::atomic<std::uint64_t> nextInstance_{0};
    const std::uint64_t instance_=nextInstance_.fetch_add(1,std::memory_order_relaxed)+1;
    Mapping mapping_;
    MusicSources lastSources_;
    struct StyleUpdate { std::string css; PanelAppearance appearance; };
    std::optional<StyleUpdate> pendingCss_;
    StyleLayers lastColors_;
    std::optional<PluginRegistrySnapshot> pendingRegistry_;
    HANDLE job_ = nullptr, process_ = nullptr;
    DWORD thread_ = 0;
    DWORD epoch_{};
    std::string controls_;
    std::wstring shortcutSource_;
public:
    std::uint64_t instance() const {
        return process_ && WaitForSingleObject(process_,0)==WAIT_TIMEOUT ? instance_ : 0;
    }
    Worker() = default;
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;
    ~Worker() {
        if (process_ && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT) {
            InterlockedExchange(&mapping_.data->stopping, 1);
            PostThreadMessageW(thread_,WM_NULL,0,0);
            WaitForSingleObject(process_, 850);
        }
        // Only our per-plugin job is closed. A hung child cannot outlive it.
        if (job_) CloseHandle(job_);
        if (process_) {
            WaitForSingleObject(process_, 250);
            CloseHandle(process_);
        }
    }

    bool launch(const fs::path& app, const fs::path& workspace, PluginInfo& p, HWND client,
                const std::string& css, const PluginRegistrySnapshot& registry, bool settingsOnly=false,
        const PanelAppearance& appearance={}) {
        p.status = L"Could not start an isolated plugin process.";
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        if (!mapping_.attach(CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE,
                0, sizeof(Channel), nullptr))) return false;
        auto& channel = *mapping_.data;
        channel.protocol = Channel::version;
        channel.managerThread=GetCurrentThreadId();
        channel.settingsOnly = settingsOnly;
        if (settingsOnly && !p.canConfigure()) return false;
        if (!channel.publishRegistry(registry)) {
            p.status = L"Enabled plugin names exceed the 64 KiB worker limit.";
            return false;
        }
        if (!channel.publishCss(css,appearance)) return false;
        const auto file = p.entryFile.lexically_relative(workspace).wstring();
        if (file.empty() || file.size() >= std::size(channel.entry) || p.id.size() >= std::size(channel.id)) {
            p.status = L"Plugin ID or entry path is too long.";
            return false;
        }
        wcscpy_s(channel.id, p.id.c_str());
        wcscpy_s(channel.entry, file.c_str());
        channel.capabilities = p.capabilities;
        channel.bind(client);
        job_ = CreateJobObjectW(nullptr, nullptr);
        if (!job_) return false;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
            JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_PROCESS_MEMORY;
        limit.BasicLimitInformation.ActiveProcessLimit = 1;
        limit.ProcessMemoryLimit = 160u * 1024 * 1024;
        if (!SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &limit, sizeof(limit))) return false;

        STARTUPINFOEXW start{};
        start.StartupInfo.cb = sizeof(start);
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 2, 0, &size);
        if (!size) return false;
        auto bytes = std::make_unique<BYTE[]>(size);
        start.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(bytes.get());
        if (!InitializeProcThreadAttributeList(start.lpAttributeList, 2, 0, &size)) return false;
        auto command = L"\"" + app.wstring() + L"\" --plugin-worker " +
            std::to_wstring(reinterpret_cast<ULONG_PTR>(mapping_.handle));
        PROCESS_INFORMATION info{};
        const bool created = UpdateProcThreadAttribute(start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                &mapping_.handle, sizeof(HANDLE), nullptr, nullptr) &&
            UpdateProcThreadAttribute(start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                &job_, sizeof(HANDLE), nullptr, nullptr) &&
            CreateProcessW(app.c_str(), command.data(), nullptr, nullptr, TRUE,
                EXTENDED_STARTUPINFO_PRESENT, nullptr, workspace.c_str(), &start.StartupInfo, &info);
        DeleteProcThreadAttributeList(start.lpAttributeList);
        if (!created) return false;
        thread_ = info.dwThreadId;
        CloseHandle(info.hThread);
        process_ = info.hProcess;
        const auto deadline = GetTickCount64() + 1800;
        while (InterlockedCompareExchange(&channel.ready, 0, 0) == 0 && GetTickCount64() < deadline)
            if (WaitForSingleObject(process_, 8) != WAIT_TIMEOUT) break;
        const LONG ready = InterlockedCompareExchange(&channel.ready, 0, 0);
        if (ready != 1) {
            if (ready==-1) p.requestedData=channel.requestedData;
            p.status = ready == -1 && channel.error[0] ? std::wstring(channel.error, wcsnlen_s(channel.error, std::size(channel.error)))
                                        : L"The plugin stopped during startup or took too long.";
            return false;
        }
        if (wcsnlen_s(channel.shortcutSource,std::size(channel.shortcutSource))==64)
            shortcutSource_.assign(channel.shortcutSource,64);
        return true;
    }
    const std::wstring& shortcutSource() const { return shortcutSource_; }

    VisualState visuals(HWND client) const { return mapping_.data->visuals.read(client); }

    HWND keyboardPanel() const {
        auto& c=*mapping_.data;
        const auto panel=static_cast<HWND>(LongToHandle(InterlockedCompareExchange(&c.panel,0,0)));
        if (!panel || !IsWindowVisible(panel) || WaitForSingleObject(process_,0)!=WAIT_TIMEOUT) return nullptr;
        const auto client=c.resolve();
        DWORD pid{};
        if (!client || GetPropW(panel,L"BetterPhoenix.LayerClient")!=client ||
            !IsWindowVisible(client) || IsIconic(client) || !GetWindowThreadProcessId(panel,&pid) ||
            pid!=GetProcessId(process_)) return nullptr;
        return panel;
    }

    MusicSources musicSources() {
        auto& c = *mapping_.data;
        if (InterlockedCompareExchange(&c.sourceQuery, 0, 0) == 2) {
            lastSources_.available.clear();
            const size_t count = (std::min)(std::size(c.sources), static_cast<size_t>(c.sourceCount));
            for (size_t i = 0; i < count; ++i)
                lastSources_.available.emplace_back(c.sources[i], wcsnlen_s(c.sources[i], std::size(c.sources[i])));
            lastSources_.selected.assign(c.selected, wcsnlen_s(c.selected, std::size(c.selected)));
            lastSources_.connected = c.connected != 0;
        }
        InterlockedExchange(&c.sourceQuery, 1);
        return lastSources_;
    }
    bool selectMusicSource(const std::wstring& source) {
        auto& c = *mapping_.data;
        if (source.size() >= std::size(c.requested) || InterlockedCompareExchange(&c.sourceChange,0,0)) return false;
        wcscpy_s(c.requested, source.c_str());
        InterlockedExchange(&c.sourceChange, 1);
        InterlockedExchange(&c.sourceQuery, 1);
        return true;
    }
    bool active(HWND client) const {
        if (!client || mapping_.data->resolve()!=client || !IsWindowVisible(client) || IsIconic(client))
            return false;
        const auto foreground=GetForegroundWindow();
        DWORD pid{};
        return foreground==client || (foreground && GetWindowThreadProcessId(foreground,&pid) &&
            pid==GetProcessId(process_));
    }
    std::optional<compat::DraftRequest> takeDraftRequest(HWND client) {
        auto request=mapping_.data->takeDraft();
        if (request && active(client)) return request;
        return {};
    }
    std::optional<compat::PageRequest> takePageRequest(HWND client) {
        auto request=mapping_.data->takePage();
        if (request && active(client)) return request;
        return {};
    }
    bool receiveControls() {
        auto& shared=mapping_.data->controls;
        return shared.state==SharedControls::ready && shared.receive(GetProcessId(process_),epoch_,controls_);
    }
    const std::string& controls() const { return controls_; }
    std::optional<compat::ControlEdit> takeControlEdit(HWND client) {
        auto edit=mapping_.data->controls.outbound.take();
        if (edit && active(client)) return edit;
        return {};
    }
    bool sendControlEdit(HWND client,const compat::ControlEdit& edit) {
        if (!client || mapping_.data->resolve()!=client || controls_.empty() || epoch_!=edit.revision ||
            GetProcessId(process_)!=edit.owner || !mapping_.data->controls.inbound.put(edit)) return false;
        PostThreadMessageW(thread_,WM_NULL,0,0);
        return true;
    }
    bool hasRequest() const { return mapping_.data->hasRequest(); }
    std::optional<compat::PluginRequest> takeRequest() { return mapping_.data->takeRequest(); }
    bool pendingShortcut() const { return mapping_.data->shortcutKeys.pending(); }
    LONG takeSettingsTicket() { return InterlockedExchange(&mapping_.data->settingsTicket,0); }
    bool shortcut(WORD word,LONG ticket=0) {
        auto& c=*mapping_.data;
        if (!c.shortcuts || WaitForSingleObject(process_,0)!=WAIT_TIMEOUT) return false;
        if (!word) return true;
        if (pendingRegistry_) {
            if (!c.publishRegistry(*pendingRegistry_)) return false;
            pendingRegistry_.reset();
        }
        if (!c.shortcutKeys.enqueue(word,ticket)) return false;
        // Wake an idle plugin without increasing its timer frequency. The
        // request itself stays in the private channel for this worker.
        PostThreadMessageW(thread_,WM_NULL,0,0);
        return true;
    }
    bool wantsNavigation() const {
        return mapping_.data && !mapping_.data->settingsOnly && mapping_.data->navigation==1;
    }
    void navigationChanged(HWND window) {
        if (!window || !wantsNavigation()) return;
        auto& c=*mapping_.data;
        if (c.resolve()!=window) return;
        const auto bound=InterlockedCompareExchange64(&c.client,0,0);
        if (!InterlockedExchange64(&c.selectedClient,bound)) PostThreadMessageW(thread_,WM_NULL,0,0);
    }
    bool hasSettings() const { return mapping_.data->hasSettings != 0; }
    Channel::Dialog dialog() const {
        return static_cast<Channel::Dialog>(InterlockedCompareExchange(&mapping_.data->dialog,0,0));
    }

    StylePalette colors(PanelAppearance::Mode mode,RelativeRounding* rounding=nullptr) {
        if (!mapping_.data || mapping_.data->settingsOnly) return {};
        mapping_.data->receivePalette(lastColors_);
        if (rounding && lastColors_.rounding!=RelativeRounding::inherit) *rounding=lastColors_.rounding;
        return lastColors_.forMode(mode);
    }
    unsigned pendingModules() const {
        const LONG count=InterlockedCompareExchange(&mapping_.data->pendingModules,0,0);
        return count>=0 && count<=128 ? static_cast<unsigned>(count) : 0u;
    }
    LONG commandRevision() const {
        return InterlockedCompareExchange(&mapping_.data->commandRevision,0,0);
    }
    bool requestStyles(uint64_t ticket) {
        if (!mapping_.data || mapping_.data->settingsOnly || !mapping_.data->inspection.request(ticket))
            return false;
        PostThreadMessageW(thread_,WM_NULL,0,0);
        return true;
    }
    bool takeStyles(uint64_t ticket,panel_inspection::Snapshot& snapshot) {
        return mapping_.data && mapping_.data->inspection.take(ticket,snapshot);
    }
    bool requestView(const std::string& request, Channel::View view) {
        auto& c = *mapping_.data;
        const auto state = InterlockedCompareExchange(&c.viewState, 0, 0);
        if ((c.settingsOnly && view!=Channel::Edit) || (view==Channel::Edit && !hasSettings()) || (view==Channel::Commands && !commandRevision()) ||
            request.size()>=sizeof(c.view) || request.find('\0')!=request.npos ||
            (state != Channel::Idle && state != Channel::Reply)) return false;
        // Share only fixed timestamps when a settings view is requested.
        if (view==Channel::Edit) c.managerStartup=startup::trace;
        // Starting a new request also discards any abandoned reply.
        memcpy(c.view, request.c_str(), request.size() + 1);
        InterlockedExchange(&c.viewState,view);
        PostThreadMessageW(thread_,WM_NULL,0,0);
        return true;
    }

    bool pollView(std::string& result) {
        auto& c = *mapping_.data;
        if (InterlockedCompareExchange(&c.viewState, 0, 0) != Channel::Reply) return false;
        result.assign(c.view, strnlen_s(c.view, sizeof(c.view)));
        SecureZeroMemory(c.view,sizeof(c.view));
        InterlockedExchange(&c.viewState, Channel::Idle);
        return true;
    }

    void setPanelCss(const std::string& css,const PanelAppearance& appearance={}) {
        if (mapping_.data->publishCss(css,appearance)) {
            pendingCss_.reset();
            PostThreadMessageW(thread_,WM_NULL,0,0);
        }
        else pendingCss_=StyleUpdate{css,appearance};
    }
    void setRegistry(const PluginRegistrySnapshot& snapshot) {
        if (mapping_.data->publishRegistry(snapshot)) pendingRegistry_.reset();
        else pendingRegistry_ = snapshot;
    }
    compat::ThemeChanges takeThemeChanges() { return mapping_.data->takeChanges(); }
    bool healthy(HWND client) {
        if (WaitForSingleObject(process_, 0) != WAIT_TIMEOUT) return false;
        auto& channel = *mapping_.data;
        channel.bind(client);
        if (pendingRegistry_ && channel.publishRegistry(*pendingRegistry_)) pendingRegistry_.reset();
        if (pendingCss_ && channel.publishCss(pendingCss_->css,pendingCss_->appearance)) pendingCss_.reset();
        const auto tick = static_cast<ULONGLONG>(InterlockedCompareExchange64(&channel.lastTick, 0, 0));
        return GetTickCount64() - tick < 5000;
    }

    std::wstring takeNotice() {
        auto& c = *mapping_.data;
        if (!InterlockedCompareExchange(&c.hasNotice, 0, 0)) return {};
        std::wstring text(c.notice, wcsnlen_s(c.notice, std::size(c.notice)));
        InterlockedExchange(&c.hasNotice, 0);
        return text;
    }
};

inline int runWorker(HANDLE handle, PaletteCompiler compilePalette) {
    Mapping mapping;
    if (!mapping.attach(handle)) return 2;
    auto& c = *mapping.data;
    if (c.protocol != Channel::version || c.settingsOnly>1 || c.id[std::size(c.id) - 1] || c.entry[std::size(c.entry) - 1]) return 2;
    const auto fail = [&](const std::wstring& message) {
        wcsncpy_s(c.error, message.c_str(), _TRUNCATE);
        InterlockedExchange(&c.ready, -1);
        return 1;
    };
    try {
        const auto workspace = fs::current_path();
        const std::wstring id = c.id;
        const bool configuring=c.settingsOnly!=0;
        const bool media=!configuring && (c.capabilities & BPH_CAP_MEDIA_READ);
        LONG foregroundTicket=0;
        bool settingsRequested=false;
        std::optional<std::string> pendingControls;
        const auto changed=[&] {
            if (c.managerThread) PostThreadMessageW(c.managerThread,Channel::controlsChanged,0,0);
        };
        const auto publishControls=[&] {
            if (pendingControls && c.controls.publish(*pendingControls)) {
                pendingControls.reset();
                changed();
            }
        };
        PluginHost host(workspace);
        if (!configuring) host.setPublicControls({
            [&](const std::string& rows) { pendingControls=rows; publishControls(); },{},
            [&](const compat::ControlEdit& edit) {
                if (!c.resolve() || !c.controls.outbound.put(edit)) return false;
                changed();
                return true;
            }
        });
        if (!configuring) host.setSettingsShortcut([&] {
            if (!foregroundTicket || settingsRequested) return false;
            settingsRequested=true;
            return true;
        });
        host.setClientWindowResolver([&] { return c.resolve(); });
        if (!configuring) host.setDraftRequests([&c](std::uint32_t ticket,std::wstring_view text) {
            return c.proposeDraft(ticket,text);
        });
        if (!configuring) host.setPageRequests([&](const compat::PageRequest& request) { return c.openPage(request); });
        if (!configuring) host.setPluginRequests([&](const compat::PluginRequest& request) { return c.propose(request); });
        if (!configuring) host.setPendingModules([&c](unsigned count) {
            InterlockedExchange(&c.pendingModules,static_cast<LONG>(count));
        });
        if (!configuring) host.setCommandWindow([&c,generation=0u](bool visible,bool draftOnly) mutable {
            // Changes, including replacement under the same name, notify the
            // desktop without querying the JS realm during its idle timer.
            generation=(generation%0x7fffffffu)+1;
            // Publish the route and revision in one atomic store. A negative
            // revision means that the only action is a local draft.
            const auto revision=static_cast<LONG>(generation);
            InterlockedExchange(&c.commandRevision,!visible ? 0 : draftOnly ? -revision : revision);
        });
        const auto plugins = host.scan();
        const auto selected = std::find_if(plugins.begin(), plugins.end(), [&](const PluginInfo& p) {
            return p.id == id && p.available && p.runtime == L"js" && p.capabilities == c.capabilities &&
                p.entryFile.lexically_relative(workspace) == fs::path(c.entry);
        });
        if (selected == plugins.end()) return fail(L"Plugin changed. Refresh the plugin list.");
        c.receiveRegistry(host);
        c.receiveCss(host);
        if (configuring && !selected->canConfigure()) return fail(L"Plugin changed. Refresh the plugin list.");
        if (!(configuring ? host.startSettings(id) : host.start(id))) {
            c.requestedData=host.requestedData(id);
            return fail(host.status(id));
        }
        std::optional<StyleLayers> pendingColors, delivered;
        ULONGLONG nextStyles{};
        const auto publishColors=[&] {
            if (configuring || !compilePalette) return;
            std::string css;
            StyleLayers next;
            if (host.takeStyleSource(id,css,next.rounding)) {
                const auto& appearance=host.panelAppearance();
                next.preview=compilePalette(css,appearance.mode);
                if (appearance.mode!=appearance.appliedMode)
                    next.applied=compilePalette(css,appearance.appliedMode);
                // Bound rapid dynamic sheets. Repeated writes of the same
                // resolved colors do not wake the manager or renderer.
                if (delivered && *delivered==next) pendingColors.reset();
                else pendingColors=next;
                nextStyles=GetTickCount64()+80;
            }
            if (pendingColors && c.publishPalette(*pendingColors)) {
                delivered=*pendingColors;
                pendingColors.reset();
            }
        };
        if (!configuring) c.sendChanges(host);
        publishColors();
        c.hasSettings = host.hasSettings(id);
        c.navigation = !configuring && host.wantsNavigation();
        c.shortcuts = !configuring && host.shortcut(id);
        // An add-on can register its first local menu after ready. Bind
        // the evaluated bytes at startup, but grant no action until its
        // own matching registration and the user permission are both live.
        if (!configuring) {
            const auto source=host.shortcutSource(id);
            if (source.size()==64) wcsncpy_s(c.shortcutSource,source.c_str(),_TRUNCATE);
        }
        if (media) { c.sourceQuery = 1; c.updateSources(host,id); }
        c.publish(host.takeNotice());
        InterlockedExchange64(&c.lastTick, GetTickCount64());
        InterlockedExchange(&c.ready, 1);
        MSG message{};
        ULONGLONG nextVisualCheck{};
        while (!InterlockedCompareExchange(&c.stopping, 0, 0) && GetMessageW(&message, nullptr, 0, 0) > 0) {
            c.receiveRegistry(host);
            c.receiveCss(host);
            if (!configuring) {
                if (c.navigation) {
                    const auto sourceClient=InterlockedExchange64(&c.selectedClient,0);
                    if (sourceClient && sourceClient==InterlockedCompareExchange64(&c.client,0,0))
                        host.navigationChanged(c.resolve());
                }
                publishControls();
                if (c.controls.inbound.state==SharedControls::ready) {
                    const auto input=c.controls.takeInput();
                    if (!pendingControls && !input.empty() && c.resolve() && host.editSettings(id,input)!="ok")
                        c.publish(L"This plugin setting could not be applied. Check its settings in BetterPhoenix.");
                }
            }
            TranslateMessage(&message);
            const auto handled=DispatchMessageW(&message);
            if (!configuring && message.message==compat::panel::display::firstFrameMessage && handled) {
                const auto client=c.resolve();
                c.visuals.publish(client,host.visuals(client));
            }
            for (LONG count=0; !configuring && count<ShortcutQueue::capacity; ++count) {
                const auto key=c.shortcutKeys.front();
                if (!key || InterlockedCompareExchange(&c.stopping,0,0)) break;
                // The transaction can finish while DispatchMessage is running.
                // Apply its snapshot before the callback reads enabled plugins.
                c.receiveRegistry(host);
                foregroundTicket=c.shortcutKeys.frontTicket();
                settingsRequested=false;
                const bool handledKey=host.shortcut(id,key);
                // Only synchronous requests survive. A timer, plugin startup,
                // local list shortcut or failed handler cannot open a window.
                if (handledKey && settingsRequested && foregroundTicket>0)
                    InterlockedExchange(&c.settingsTicket,foregroundTicket);
                foregroundTicket=0;
                if (!handledKey) c.publish(L"The plugin could not handle this shortcut.");
                c.sendChanges(host);
                c.shortcutKeys.complete();
            }
            if (message.message!=WM_TIMER && message.message!=WM_NULL) continue;
            const auto now=GetTickCount64();
            if (!configuring && now>=nextStyles) publishColors();
            if (message.message!=WM_TIMER) continue;
            InterlockedExchange64(&c.lastTick,now);
            // Use the existing heartbeat. Never wake a hidden or idle worker
            // to report a frame or query JavaScript from the manager.
            if (!configuring && now>=nextVisualCheck) {
                nextVisualCheck=now+500;
                const auto client=c.resolve();
                c.visuals.publish(client,host.visuals(client));
            }
            if (!host.stopTimedOut().empty()) return 3;
            if (media) c.updateSources(host,id);
            const HWND panel=host.keyboardPanel(id);
            InterlockedExchange(&c.panel,HandleToLong(panel));
            if (configuring) {
                // Minimizing the owner hides the layer but keeps its dialog.
                if (panel && host.settingsDialogOpen(id)) InterlockedExchange(&c.dialog,Channel::Open);
                else if (!host.settingsDialogOpen(id))
                    InterlockedCompareExchange(&c.dialog,Channel::Closed,Channel::Open);
            }
            if (!configuring) c.inspection.respond([&]{return host.inspectStyles(id);});
        const auto view = InterlockedCompareExchange(&c.viewState, 0, 0);
            if (view == Channel::Edit || (!configuring && (view == Channel::ReadLog || view == Channel::Commands))) {
                if (view==Channel::Edit) startup::trace=c.managerStartup;
                const std::string request(c.view, strnlen_s(c.view, sizeof(c.view)));
                const auto response = view == Channel::ReadLog ? host.pluginLog(id) :
                    view == Channel::Commands ? host.commandView(id,request) : host.editSettings(id,request);
                if (view==Channel::Commands) SecureZeroMemory(c.view,sizeof(c.view));
                if (response.size() < sizeof(c.view))
                    memcpy(c.view, response.c_str(), response.size() + 1);
                else c.view[0] = 0;
                InterlockedExchange(&c.viewState, Channel::Reply);
            }

            if (!configuring) c.sendChanges(host);
            if (!InterlockedCompareExchange(&c.hasNotice, 0, 0)) c.publish(host.takeNotice());
        }
        host.stopAll();
        return 0;
    } catch (...) { return fail(L"Plugin worker failed. Check its package and settings."); }
}

} // namespace bp::addon
