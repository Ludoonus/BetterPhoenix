// SPDX-License-Identifier: Apache-2.0
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "updates.hpp"
#include "portable_setup.hpp"
#include <sstream>
#include <windows.h>
#include <roapi.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <array>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>

namespace {
using namespace bp::updates;
using namespace winrt::Windows::Data::Json;
unsigned checks = 0;
constexpr const char* abcHash = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
constexpr std::array<const char*,8> files = { "betterphoenix.exe","betterphoenix-native.exe","betterphoenix-update.exe","phoenix-themes.dll","LICENSE-Phoenix-Themes.txt","LICENSE-MinHook.txt","LICENSE-BetterPhoenix.txt","NOTICE-BetterPhoenix.txt" };
void require(bool value, const std::string& message) { ++checks; if (!value) throw std::runtime_error(message); }
template<class F> void rejects(F action, const char* message) {
    bool failed = false;
    try { action(); } catch (const std::exception& error) { failed = *error.what() != '\0'; }
    require(failed,message);
}
void write(const fs::path& path, const std::string& value) {
    fs::create_directories(path.parent_path()); std::ofstream output(path,std::ios::binary | std::ios::trunc);
    if (!output || !output.write(value.data(),static_cast<std::streamsize>(value.size()))) throw std::runtime_error("Could not write isolated update fixture");
}
std::string read(const fs::path& path) { std::ifstream input(path,std::ios::binary); if (!input) throw std::runtime_error("Could not read isolated update fixture"); return std::string(std::istreambuf_iterator<char>(input),{}); }
std::string json(const JsonObject& value) { return winrt::to_string(value.Stringify()); }
JsonObject object(const std::string& value) { return JsonObject::Parse(winrt::to_hstring(value)); }
HttpResponse response(unsigned status, const std::string& value) { return {status,std::vector<std::uint8_t>(value.begin(),value.end())}; }
struct Bundle { std::string manifest, api; Release release; };
Bundle bundle(const std::string& version) {
    JsonObject manifest; manifest.Insert(L"schemaVersion",JsonValue::CreateNumberValue(1)); manifest.Insert(L"version",JsonValue::CreateStringValue(winrt::to_hstring(version))); manifest.Insert(L"platform",JsonValue::CreateStringValue(L"windows-x64"));
    JsonArray entries;
    for (const auto name : files) { JsonObject f; f.Insert(L"path",JsonValue::CreateStringValue(winrt::to_hstring(name))); f.Insert(L"asset",JsonValue::CreateStringValue(winrt::to_hstring(std::string("windows-x64-") + name))); f.Insert(L"bytes",JsonValue::CreateNumberValue(3)); f.Insert(L"sha256",JsonValue::CreateStringValue(winrt::to_hstring(abcHash))); entries.Append(f); }
    manifest.Insert(L"files",entries); Bundle result; result.manifest = json(manifest);
    JsonObject api; api.Insert(L"tag_name",JsonValue::CreateStringValue(winrt::to_hstring("v" + version))); api.Insert(L"draft",JsonValue::CreateBooleanValue(false)); api.Insert(L"prerelease",JsonValue::CreateBooleanValue(false));
    const auto base = "https://github.com/Ludoonus/BetterPhoenix/releases/";
    api.Insert(L"html_url",JsonValue::CreateStringValue(winrt::to_hstring(std::string(base) + "tag/v" + version)));
    JsonArray assets;
    const auto add = [&](const std::string& name, std::size_t size) { JsonObject a; a.Insert(L"name",JsonValue::CreateStringValue(winrt::to_hstring(name))); a.Insert(L"size",JsonValue::CreateNumberValue(static_cast<double>(size))); a.Insert(L"browser_download_url",JsonValue::CreateStringValue(winrt::to_hstring(std::string(base) + "download/v" + version + "/" + name))); assets.Append(a); };
    add(manifestAssetName,result.manifest.size()); for (const auto name : files) add(std::string("windows-x64-") + name,3);
    api.Insert(L"assets",assets); result.api = json(api); result.release = parseRelease(200,result.api,"0.1.0").release; return result;
}
std::string changed(const Bundle& value, const std::function<void(JsonObject&)>& edit) { auto data = object(value.manifest); edit(data); return json(data); }
void testParsing() {
    // The caller deliberately has no COM/WinRT apartment. Public updater JSON
    // operations must initialize and retain their own thread-lifetime runtime.
    rejects([&] { parseRelease(200,"{ damaged","0.1.0"); },"Public updater JSON must be independently safe without caller initialization");
    require(compareVersions("0.1.0","0.2.0") < 0,"New minor version must compare newer");
    require(compareVersions("1.10.0","1.9.99") > 0,"Version comparison must be numeric");
    require(compareVersions("1.0.0","1.0.0") == 0,"Equal versions must compare equal");
    for (const auto* invalid : {"1.0","01.0.0","1.0.0-rc.1","v1.0.0","1.0.0+local","1.0.0/../../settings","2147483648.0.0"}) rejects([&] { compareVersions(invalid,"1.0.0"); },"Nonstable/unsafe version must be rejected");
    require(parseRelease(404,"not required","0.1.0").state == State::NoRelease,"404 must mean no published release");
    rejects([&] { parseRelease(403,"{}","0.1.0"); },"API failure must not mean up-to-date");
    const auto data = bundle("0.2.0");
    require(parseRelease(200,data.api,"0.1.0").state == State::Available,"New stable release must be available");
    require(parseRelease(200,data.api,"0.2.0").state == State::UpToDate,"Current release must be up-to-date");
    auto api = object(data.api); api.Insert(L"draft",JsonValue::CreateBooleanValue(true));
    rejects([&] { parseRelease(200,json(api),"0.1.0"); },"Draft releases cannot update the app");
    api = object(data.api); api.GetNamedArray(L"assets").GetObjectAt(0).Insert(L"browser_download_url",JsonValue::CreateStringValue(L"https://example.test/update.json"));
    rejects([&] { parseRelease(200,json(api),"0.1.0"); },"Release assets must belong to the official same release");
    require(parseManifest(data.manifest,data.release).files.size() == 8,"Manifest must include all binaries and licences");
    rejects([&] { parseManifest("{ damaged",data.release); },"Malformed manifest JSON must be rejected safely");
    for (const auto* path : {"../betterphoenix.exe",".local/theme.json","themes/user.theme.css","BetterPhoenix.exe","C:/betterphoenix.exe","betterphoenix.exe:alternate"}) {
        const auto invalid = changed(data,[&](JsonObject& value) { value.GetNamedArray(L"files").GetObjectAt(0).Insert(L"path",JsonValue::CreateStringValue(winrt::to_hstring(path))); });
        rejects([&] { parseManifest(invalid,data.release); },"Unsafe/nonallowlisted install path must be rejected");
    }
    rejects([&] { parseManifest(changed(data,[](JsonObject& value) { value.Insert(L"platform",JsonValue::CreateStringValue(L"linux-x64")); }),data.release); },"Wrong platform must be rejected");
    rejects([&] { parseManifest(changed(data,[](JsonObject& value) { value.Insert(L"version",JsonValue::CreateStringValue(L"0.3.0")); }),data.release); },"Manifest version must match its release");
    rejects([&] { parseManifest(changed(data,[](JsonObject& value) { value.GetNamedArray(L"files").GetObjectAt(0).Insert(L"sha256",JsonValue::CreateStringValue(L"not-a-sha256")); }),data.release); },"Invalid SHA-256 must be rejected");
    rejects([&] { parseManifest(changed(data,[](JsonObject& value) { value.GetNamedArray(L"files").GetObjectAt(0).Insert(L"bytes",JsonValue::CreateBooleanValue(true)); }),data.release); },"File size must have the correct type");
    rejects([&] { parseManifest(changed(data,[](JsonObject& value) { value.GetNamedArray(L"files").GetObjectAt(0).Insert(L"bytes",JsonValue::CreateNumberValue(4)); }),data.release); },"Manifest size must match release metadata");
    rejects([&] { parseManifest(changed(data,[](JsonObject& value) { value.GetNamedArray(L"files").RemoveAtEnd(); }),data.release); },"Incomplete distributions cannot be staged");
    rejects([&] { parseManifest(changed(data,[](JsonObject& value) { value.GetNamedArray(L"files").GetObjectAt(1).Insert(L"path",JsonValue::CreateStringValue(L"betterphoenix.exe")); }),data.release); },"Duplicate distribution targets must be rejected");
    rejects([&] { parseManifest(changed(data,[](JsonObject& value) { value.GetNamedArray(L"files").GetObjectAt(0).Insert(L"asset",JsonValue::CreateStringValue(L"unpublished.exe")); }),data.release); },"Manifest cannot fetch unbound assets");
}
// Run our own test executable in a disposable profile. The helper exits
// before the update worker inspects the completed receipt, as can happen
// while the manager is starting enabled plugins or decoding a wallpaper.
std::string zipManifest(const std::string& version) {
    std::ostringstream out;
    out<<"{\n  \"schemaVersion\": 1,\n  \"version\": \""<<version
       <<"\",\n  \"platform\": \"windows-x64\",\n  \"files\": [\n";
    for (size_t i=0;i<files.size();++i) {
        if (i) out<<",\n";
        out<<"    {\n      \"path\": \""<<files[i]<<"\",\n      \"asset\": \""<<files[i]
           <<"\",\n      \"bytes\": 3,\n      \"sha256\": \""<<abcHash<<"\"\n    }";
    }
    out<<"\n  ]\n}\n";
    return out.str();
}
void zipRestart(const fs::path& install,const fs::path& marker) {
    const std::string release=BETTERPHOENIX_VERSION;
    const auto folder=marker.parent_path()/L"stage-restart",manifest=folder/L"manifest.json";
    write(manifest,zipManifest(release));
    for (const auto& file:files) write(install/file,"abc");
    const std::string base="https://github.com/Ludoonus/BetterPhoenix/releases/";
    const auto archive=std::string("BetterPhoenix-windows-x64.zip");
    const auto url=base+"download/v"+release+"/"+archive;
    JsonObject row,info,asset;
    JsonArray assets;
    const auto text=[](JsonObject& target,const wchar_t* name,const std::string& content) {
        target.Insert(name,JsonValue::CreateStringValue(winrt::to_hstring(content)));
    };
    text(asset,L"name",archive); text(asset,L"url",url);
    asset.Insert(L"bytes",JsonValue::CreateNumberValue(1024)); assets.Append(asset);
    info.Insert(L"assets",assets); text(info,L"version",release); text(info,L"tag","v"+release);
    text(info,L"archiveSha256",abcHash); text(info,L"manifestAssetUrl",url); text(info,L"releaseUrl",base+"tag/v"+release);
    row.Insert(L"schemaVersion",JsonValue::CreateNumberValue(1)); row.Insert(L"release",info);
    text(row,L"version",release); text(row,L"platform","windows-x64");
    row.Insert(L"installRoot",JsonValue::CreateStringValue(install.wstring()));
    row.Insert(L"stageDirectory",JsonValue::CreateStringValue(folder.wstring()));
    row.Insert(L"manifestFile",JsonValue::CreateStringValue(manifest.wstring()));
    write(marker,json(row));
}
void testRestart(const fs::path& root, const fs::path& self) {
    enum class Case { Delayed, OtherGui, OtherHelper, Replaced, Unobserved, ChangedFile, EditedGuide, EditedJson, Shared, Nonportable, Locked };
    for (const auto scenario : {Case::Delayed,Case::OtherGui,Case::OtherHelper,Case::Replaced,Case::Unobserved,
            Case::ChangedFile,Case::EditedGuide,Case::EditedJson,Case::Shared,Case::Nonportable,Case::Locked}) {
        const auto base = root / (L"r" + std::to_wstring(static_cast<unsigned>(scenario)));
        const auto data = base / L"data", updates = data / L".local/updates";
        const auto runner = updates / L"runner-12345678-1234-4213-9123-123456789012.exe";
        const auto sentinel = updates / L"runner-01234567-89AB-CDEF-0123-456789ABCDEF.exe";
        const auto pending = updates / L"pending.json";
        require(fs::create_directories(updates) && fs::canonical(updates)==updates,"Unexpected fixture path");
        write(sentinel,"unrelated");
        zipRestart(base,pending);
        const auto docs=base/L"README-PORTABLE.txt",manifest=base/L"betterphoenix-update.json";
        const auto old=zipManifest("0.1.20")+(scenario==Case::EditedJson ? " " : "");
        std::string guide=portableSetup;
        for (size_t i=0;(i=guide.find(BETTERPHOENIX_VERSION,i))!=guide.npos;i+=6)
            guide.replace(i,std::string_view(BETTERPHOENIX_VERSION).size(),"0.1.20");
        if (scenario==Case::EditedGuide) guide+="personal edit";
        write(docs,guide); write(manifest,old);
        if (scenario!=Case::Nonportable) write(base/L"portable.flag","BetterPhoenix portable workspace mode v1\n");
        if (scenario==Case::Shared) fs::create_hard_link(manifest,base/L"unused.json");
        require(fs::copy_file(self,runner),"Cannot prepare isolated update helper");
        Manager manager(data,base,BETTERPHOENIX_VERSION);
        auto command = L"\"" + runner.wstring() + L"\" --wait-for-upgrade-test";
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        require(CreateProcessW(runner.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
            nullptr,updates.c_str(),&startup,&process)!=FALSE,"Cannot start isolated update helper");
        CloseHandle(process.hThread);
        const std::unique_ptr<void,decltype(&CloseHandle)> handle(process.hProcess,CloseHandle);
        const auto receipt = [&](bool completed) {
            JsonObject value;
            value.Insert(L"schemaVersion",JsonValue::CreateNumberValue(1));
            value.Insert(L"version",JsonValue::CreateStringValue(winrt::to_hstring(BETTERPHOENIX_VERSION)));
            value.Insert(L"phase",JsonValue::CreateStringValue(completed ? L"complete" : L"starting"));
            value.Insert(L"installRoot",JsonValue::CreateStringValue(base.wstring()));
            value.Insert(L"installedHashesVerified",JsonValue::CreateBooleanValue(true));
            const DWORD pid = completed && scenario==Case::OtherHelper ? 0 : process.dwProcessId;
            value.Insert(L"helperPid",JsonValue::CreateNumberValue(pid));
            const DWORD gui = completed && scenario!=Case::OtherGui ? GetCurrentProcessId() : 0;
            value.Insert(L"guiPid",JsonValue::CreateNumberValue(gui));
            write(updates / L"apply-last.json",json(value));
        };
        receipt(false);
        if (scenario!=Case::Unobserved) manager.observeRestart();
        require(fs::remove(pending),"Cannot release isolated helper");
        DWORD code{};
        require(WaitForSingleObject(handle.get(),5000)==WAIT_OBJECT_0 &&
            GetExitCodeProcess(handle.get(),&code) && !code,"Isolated helper failed");
        receipt(true);
        if (scenario==Case::Replaced) {
            require(fs::canonical(runner).parent_path()==updates,"Unexpected helper path");
            fs::rename(runner,updates / L"held.exe");
            write(runner,"replacement");
        }
        if (scenario==Case::Unobserved) manager.observeRestart();
        require(fs::remove(updates/L"stage-restart"/L"manifest.json"),"Release the staged manifest");
        if (scenario==Case::ChangedFile) write(base/files.front(),"bad");
        HANDLE locked=nullptr;
        if (scenario==Case::Locked) {
            locked=CreateFileW(manifest.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
            require(locked!=INVALID_HANDLE_VALUE,"Cannot lock test manifest");
        }
        manager.finishRestart();
        manager.finishRestart();
        if (locked) CloseHandle(locked);
        const bool kept=scenario==Case::OtherGui || scenario==Case::OtherHelper ||
            scenario==Case::Replaced || scenario==Case::Unobserved;
        require(fs::exists(runner)==kept,"Unexpected runner retirement");
        const bool refreshed=scenario==Case::Delayed || scenario==Case::EditedGuide;
        require(read(manifest)==(refreshed ? zipManifest(BETTERPHOENIX_VERSION) : old),
            "Portable inventory differed for restart case "+std::to_string(static_cast<int>(scenario)));
        require(read(docs)==(scenario==Case::Delayed ? portableSetup : guide),
            "Portable guide differed for restart case "+std::to_string(static_cast<int>(scenario)));
        if (scenario==Case::Shared) require(fs::equivalent(manifest,base/L"unused.json"),"Shared manifest changed");
        require(read(sentinel)=="unrelated","Cleanup touched another runner");
        if (scenario==Case::Replaced) require(read(runner)=="replacement","Replacement should be left intact");
    }
    std::puts("PASS delayed restart cleanup, different helper and GUI, replacement and unrelated files");
    std::puts("PASS portable inventory and guide refresh, edited files, changed payload, nonportable, links and locks");
}

void testStorage(const fs::path& root) {
    const auto workspace = root / L"workspace", install = root / L"install"; fs::create_directories(workspace); fs::create_directories(install);
    write(workspace / L".local/theme.json","user theme must remain unchanged");
    write(install / L"betterphoenix.exe","old executable");
    const auto good = bundle("0.2.0"), next = bundle("0.3.0"); bool noRelease = true, corrupt = false; unsigned requests = 0;
    Fetch fetch = [&](const std::string& url, std::uint64_t limit) {
        ++requests;
        HttpResponse result;
        if (url == releaseEndpoint) result = noRelease ? response(404,"") : response(200,good.api);
        else if (url == good.release.manifestAssetUrl) result = response(200,good.manifest);
        else if (url == next.release.manifestAssetUrl) result = response(200,next.manifest);
        else {
            bool bound = false;
            for (const auto& release : {good.release,next.release}) for (const auto& value : release.assets) if (value.url == url) bound = true;
            require(bound,"Transport must receive only URLs bound to the official release");
            result = response(200,corrupt && url.find("v0.3.0/") != std::string::npos ? "abd" : "abc");
        }
        require(result.body.size() <= limit,"Every request must carry its bounded expected size"); return result;
    };
    Manager manager(workspace,install,"0.1.0",fetch);
    require(manager.settings().automatic && manager.due(1000),"Automatic daily checks must default on");
    require(!manager.pending().has_value(),"No pending update is a normal state");
    manager.saveSettings({true,1000}); require(!manager.due(1001),"Daily checks must not repeat immediately");
    require(manager.due(1000 + 24ull * 60 * 60 * 1000 + 1),"Daily check should become due after one day");
    manager.saveSettings({false,0}); require(!manager.due(1000),"Disabled automatic checks must remain disabled");
    const auto checked = manager.check(); require(checked.state == State::NoRelease && requests == 1 && !manager.settings().automatic && manager.settings().lastCheckUnixMs > 0,"Manual no-release check must persist timestamp without changing preference");
    noRelease = false; require(manager.check().state == State::Available,"Manual checks must work with automatic checks disabled");
    {
        const auto retry=root/L"retry";
        fs::create_directory(retry);
        enum class Failure { Api, Download, None };
        auto failure=Failure::Api;
        Manager retryManager(retry,install,"0.1.0",[&](const std::string& url,std::uint64_t limit) {
            if ((failure==Failure::Api && url==releaseEndpoint) ||
                (failure==Failure::Download && url==good.release.manifestAssetUrl)) return response(503,"");
            return fetch(url,limit);
        });
        constexpr auto hour=60ull*60*1000;
        std::optional<Pending> verified;
        for (auto kind:{Failure::Api,Failure::Download}) {
            failure=kind;
            rejects([&] { retryManager.checkAndStage(verified); },"Failed automatic check should be reported");
            Manager reopened(retry,install,"0.1.0",fetch);
            const auto prefs=reopened.settings();
            require(!verified && !reopened.pending() && prefs.lastCheckFailed && prefs.lastCheckUnixMs,
                "A failed check did not survive restart");
            require(!reopened.due(prefs.lastCheckUnixMs+hour-1) && reopened.due(prefs.lastCheckUnixMs+hour),
                "Failed checks need a bounded startup retry");
        }
        auto prefs=retryManager.settings();
        prefs.automatic=false;
        retryManager.saveSettings(prefs);
        require(!retryManager.due(prefs.lastCheckUnixMs+48*hour),"A failed check ignored automatic update opt-out");
        failure=Failure::None;
        require(retryManager.checkAndStage(verified).state==State::Available && verified &&
                verified->version==good.release.version && !retryManager.settings().lastCheckFailed &&
                !retryManager.settings().automatic,"A verified manual update did not clear failure and preserve opt-out");
        prefs=retryManager.settings();
        prefs.automatic=true;
        retryManager.saveSettings(prefs);
        require(!retryManager.due(prefs.lastCheckUnixMs+hour) && retryManager.due(prefs.lastCheckUnixMs+24*hour),
            "A successful retry must restore daily checks");
        const auto saved=verified->stageDirectory;
        failure=Failure::Download;
        rejects([&]{retryManager.checkAndStage(verified);},"A second unavailable download looked successful");
        require(verified && verified->stageDirectory==saved && retryManager.pending()->stageDirectory==saved,
            "Failed refresh replaced a previously verified pending update");
        std::puts("PASS retry after failed API and download, daily reset, pending retention and manual opt-out");
    }
    // A valid payload may fit under MAX_PATH while its .pending-{GUID}
    // sibling does not. Exercise the real atomic write and pending reload.
    if (root.native().size() < 157) {
        const auto deep = root / std::wstring(157-root.native().size(), L'd');
        fs::create_directory(deep);
        Manager nested(deep,install,"0.1.0",fetch);
        const auto candidate = nested.stage(good.release);
        require(candidate.stageDirectory.native().size() + 46 >= MAX_PATH &&
                nested.pending().has_value(), "Long temporary update names should stage and reload");
    }
    const auto staged = manager.stage(good.release);
    require(staged.version == "0.2.0" && staged.files.size() == 8 && staged.stageDirectory.parent_path() == fs::canonical(workspace / L".local/updates"),"Verified update must stage inside owned project storage");
    require(manager.pending().has_value() && manager.pending()->version == staged.version,"stage() then pending() must work without an outer COM apartment");
    require(read(install / L"betterphoenix.exe") == "old executable" && read(workspace / L".local/theme.json") == "user theme must remain unchanged","Staging cannot overwrite installation or user settings");
    const auto pendingPath = workspace / L".local/updates/pending.json";
    const auto previous = read(pendingPath);
    corrupt = true; rejects([&] { manager.stage(next.release); },"Hash-invalid download must fail before publishing pending");
    require(read(pendingPath) == previous && manager.pending()->version == "0.2.0","Failed update must preserve the previous verified pending release");
    unsigned stages = 0; for (const auto& item : fs::directory_iterator(workspace / L".local/updates")) if (item.is_directory() && item.path().filename().wstring().rfind(L"stage-",0) == 0) ++stages;
    require(stages == 1,"Failed download must clean only its newly owned staging directory");
    const auto firstFile = staged.stageDirectory / L"betterphoenix.exe"; write(firstFile,"abd");
    rejects([&] { manager.pending(); },"Tampered staged bytes must be rehashed before apply readiness");
    write(firstFile,"abc"); require(manager.pending().has_value(),"Restored known bytes must validate again");
    auto pendingData = object(previous); pendingData.Insert(L"stageDirectory",JsonValue::CreateStringValue((root / L"workspace-other").wstring())); write(pendingPath,json(pendingData));
    rejects([&] { manager.pending(); },"Pending storage cannot escape by a shared path prefix"); write(pendingPath,previous);
    rejects([&] { validateInstallPath(install,"../settings.json"); },"Install allowlist must reject traversal independently");
    const auto sentinel = workspace / L".local/theme.json";
    fs::remove(install / L"betterphoenix.exe");
    if (CreateSymbolicLinkW((install / L"betterphoenix.exe").c_str(),sentinel.c_str(),SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        rejects([&] { validateInstallPath(install,"betterphoenix.exe"); },"Linked install targets cannot redirect writes into user settings");
        DeleteFileW((install / L"betterphoenix.exe").c_str());
        require(read(sentinel) == "user theme must remain unchanged","Linked-target rejection must preserve user data");
    }
    write(install / L"betterphoenix.exe","old executable");
    require(manager.pending().has_value(),"Previous pending release must remain usable after rejected paths");
    unsigned cancelledRequests = 0;
    Manager cancelled(workspace,install,"0.1.0",[&](const std::string&,std::uint64_t) { ++cancelledRequests; return response(404,""); });
    cancelled.cancel(); cancelled.cancel();
    rejects([&] { cancelled.check(); },"Cancelled manager must reject checks before touching transport");
    require(cancelledRequests == 0,"Cancellation must prevent new network work");
    Manager* active = nullptr;
    Manager interrupted(workspace,install,"0.1.0",[&](const std::string& address,std::uint64_t) {
        if (address == good.release.manifestAssetUrl) return response(200,good.manifest);
        active->cancel(); return response(200,"abc");
    });
    active = &interrupted;
    rejects([&] { interrupted.stage(good.release); },"Cancellation during an asset download must abort staging");
    require(read(pendingPath) == previous && manager.pending().has_value(),"Cancelled staging must preserve the previous verified pending update");
    Manager installedVersion(workspace,install,"0.2.0",fetch);
    rejects([&] { installedVersion.pending(); },"Equal-version pending metadata cannot hide mismatching installed bytes");
    for (const auto name : files) write(install / winrt::to_hstring(name).c_str(),"abc");
    require(!installedVersion.pending().has_value(),"A fully validated already-installed transaction must report no pending update");
    require(read(pendingPath) == previous,"Recognizing installed files must leave helper-owned marker cleanup untouched");
    Manager newerVersion(workspace,install,"0.3.0",fetch);
    require(!newerVersion.pending().has_value(),"An older exact installed payload cannot become an installable downgrade");
    write(install / L"NOTICE-BetterPhoenix.txt","abd");
    rejects([&] { installedVersion.pending(); },"One mismatching installed distribution file must reject already-installed recognition");
    write(install / L"NOTICE-BetterPhoenix.txt","abc");
    write(staged.stageDirectory / L"NOTICE-BetterPhoenix.txt","abd");
    rejects([&] { installedVersion.pending(); },"Tampered staged payload must still fail even when installed bytes match");
    write(staged.stageDirectory / L"NOTICE-BetterPhoenix.txt","abc");
    require(!installedVersion.pending().has_value() && read(pendingPath) == previous,"A valid installed transaction must remain nonpending without deleting evidence");
}
}
int wmain(int argc, wchar_t** argv) {
    if (argc != 2) { std::cerr << "Usage: desktop-update-tests <isolated-project-test-workspace>\n"; return 2; }
    if (std::wstring_view(argv[1])==L"--wait-for-upgrade-test") {
        for (int n=0;n<400;++n) {
            if (GetFileAttributesW(L"pending.json")==INVALID_FILE_ATTRIBUTES)
                return GetLastError()==ERROR_FILE_NOT_FOUND ? 0 : 1;
            Sleep(10);
        }
        return 1;
    }
    int result = 0;
    try {
        const fs::path input(argv[1]); if (!input.is_absolute() || !fs::is_directory(input)) throw std::runtime_error("Pass an existing absolute project-owned test workspace");
        const auto workspace = fs::canonical(input); const auto root = workspace / (L"native-updates-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        require(fs::create_directory(root),"Isolated updater fixture directory must be unique");
        testParsing(); testStorage(root); testRestart(root,fs::canonical(argv[0]));
        const auto physical = fs::canonical(root);
        require(physical.parent_path() == workspace && physical.filename().wstring().rfind(L"native-updates-",0) == 0,"Updater fixture cleanup must remain inside its workspace"); fs::remove_all(physical);
        std::cout << "PASS: Native updater: " << checks << " offline checks (semver, release/manifest validation, bounded assets, SHA-256, retention, preferences, pending revalidation).\n";
    } catch (const winrt::hresult_error&) { std::cerr << "Native updater test failed: invalid Windows JSON fixture\n"; result = 1; }
      catch (const std::exception& error) { std::cerr << "Native updater test failed: " << error.what() << "\n"; result = 1; }
    return result;
}
