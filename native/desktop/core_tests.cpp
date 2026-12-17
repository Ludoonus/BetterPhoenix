// SPDX-License-Identifier: Apache-2.0
#include "navigation_target.hpp"
#include "settings_target.hpp"
#include "navigation_bounds.hpp"
#include "../plugins/compat/automation_start.hpp"
#include "core.hpp"
#include "plugin_client.hpp"
#include "plugin_preferences.hpp"
#include "local_libraries.hpp"
#include "vencord_library.hpp"
#include "quick_css.hpp"
#include "../plugins/compat/js_compat.hpp"
#include "settings_palette.hpp"
#include "start_link.hpp"
#include "plugin_palette.hpp"
#include "theme_report.hpp"
#include "linked_css.hpp"
#include "betterdiscord_catalog.hpp"
#include "theme_source.hpp"
#include "css_watch.hpp"
#include <cstring>
#include <cstdio>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <wincodec.h>
#include <roapi.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <thread>

namespace {
using namespace bp;
using namespace winrt::Windows::Data::Json;
unsigned checks = 0;
void require(bool condition, const std::string& message) {
    ++checks;
    if (!condition) throw std::runtime_error(message);
}
template<class Action> void rejects(Action action, const std::string& label) {
    bool rejected = false;
    try { action(); }
    catch (const std::exception& error) { rejected = *error.what() != '\0'; }
    require(rejected, label + " must fail with an actionable standard exception");
}
std::string read(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Test file could not be opened");
    return std::string(std::istreambuf_iterator<char>(input), {});
}
void write(const fs::path& path, const std::string& value) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output || !output.write(value.data(), static_cast<std::streamsize>(value.size()))) throw std::runtime_error("Test fixture could not be written");
}
JsonObject json(const fs::path& path) { return JsonObject::Parse(wide(read(path))); }
std::wstring unique() {
    GUID value{}; winrt::check_hresult(CoCreateGuid(&value));
    wchar_t name[40]{}; StringFromGUID2(value, name, 40);
    return std::wstring(name + 1, 36);
}
std::wstring hash(const std::string& input) {
    BCRYPT_ALG_HANDLE algorithm = nullptr; BCRYPT_HASH_HANDLE state = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) throw std::runtime_error("Test SHA-256 unavailable");
    std::array<BYTE, 32> digest{};
    const bool success = BCryptCreateHash(algorithm, &state, nullptr, 0, nullptr, 0, 0) >= 0 &&
        BCryptHashData(state, reinterpret_cast<PUCHAR>(const_cast<char*>(input.data())), static_cast<ULONG>(input.size()), 0) >= 0 &&
        BCryptFinishHash(state, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0;
    if (state) BCryptDestroyHash(state);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!success) throw std::runtime_error("Test image hash failed");
    std::wostringstream value;
    for (BYTE byte : digest) value << std::hex << std::setfill(L'0') << std::setw(2) << static_cast<unsigned>(byte);
    return value.str();
}
void makeImage(const fs::path& path, UINT width, UINT height, bool jpeg = false, USHORT orientation = 1) {
    winrt::com_ptr<IWICImagingFactory> imaging;
    winrt::check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(imaging.put())));
    winrt::com_ptr<IWICStream> stream;
    winrt::check_hresult(imaging->CreateStream(stream.put()));
    winrt::check_hresult(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE));
    winrt::com_ptr<IWICBitmapEncoder> encoder;
    winrt::check_hresult(imaging->CreateEncoder(jpeg ? GUID_ContainerFormatJpeg : GUID_ContainerFormatPng, nullptr, encoder.put()));
    winrt::check_hresult(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));
    winrt::com_ptr<IWICBitmapFrameEncode> frame;
    winrt::check_hresult(encoder->CreateNewFrame(frame.put(), nullptr));
    winrt::check_hresult(frame->Initialize(nullptr));
    winrt::check_hresult(frame->SetSize(width, height));
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppRGBA;
    winrt::check_hresult(frame->SetPixelFormat(&format));
    if (jpeg && orientation != 1) {
        winrt::com_ptr<IWICMetadataQueryWriter> metadata;
        winrt::check_hresult(frame->GetMetadataQueryWriter(metadata.put()));
        PROPVARIANT value{}; value.vt = VT_UI2; value.uiVal = orientation;
        winrt::check_hresult(metadata->SetMetadataByName(L"/app1/ifd/{ushort=274}", &value));
    }
    std::vector<BYTE> pixels(static_cast<std::size_t>(width) * height * 4);
    for (std::size_t i = 0; i < pixels.size(); i += 4) { pixels[i] = 240; pixels[i + 1] = static_cast<BYTE>((i / 4) % 255); pixels[i + 2] = 100; pixels[i + 3] = 255; }
    winrt::com_ptr<IWICBitmap> bitmap;
    winrt::check_hresult(imaging->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppRGBA, width * 4, static_cast<UINT>(pixels.size()), pixels.data(), bitmap.put()));
    winrt::com_ptr<IWICFormatConverter> converter;
    winrt::check_hresult(imaging->CreateFormatConverter(converter.put()));
    winrt::check_hresult(converter->Initialize(bitmap.get(), format, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
    winrt::check_hresult(frame->WriteSource(converter.get(), nullptr));
    winrt::check_hresult(frame->Commit());
    winrt::check_hresult(encoder->Commit());
}
std::uint64_t filetime(FILETIME value) {
    ULARGE_INTEGER stamp{}; stamp.LowPart = value.dwLowDateTime; stamp.HighPart = value.dwHighDateTime; return stamp.QuadPart;
}
JsonObject status(const std::string& revision, const wchar_t* phase, std::int64_t age = 0) {
    FILETIME now{}, start{}, end{}, kernel{}, user{};
    GetSystemTimeAsFileTime(&now);
    winrt::check_bool(GetProcessTimes(GetCurrentProcess(), &start, &end, &kernel, &user));
    const auto unixTime = static_cast<std::int64_t>((filetime(now) - 116444736000000000ULL) / 10000ULL) - age;
    JsonObject value;
    value.Insert(L"schemaVersion", JsonValue::CreateNumberValue(1));
    value.Insert(L"sessionId", JsonValue::CreateStringValue(L"isolated-native-core-tests"));
    value.Insert(L"pid", JsonValue::CreateNumberValue(GetCurrentProcessId()));
    value.Insert(L"heartbeatUnixMs", JsonValue::CreateNumberValue(static_cast<double>(unixTime)));
    value.Insert(L"processCreationTime", JsonValue::CreateStringValue(std::to_wstring(filetime(start))));
    value.Insert(L"revision", JsonValue::CreateStringValue(wide(revision)));
    value.Insert(L"phase", JsonValue::CreateStringValue(phase));
    value.Insert(L"message", JsonValue::CreateStringValue(L"Test-owned process receipt"));
    return value;
}
void receipt(const fs::path& path, const JsonObject& value) { write(path, utf8(value.Stringify().c_str())); }
void testContract(const fs::path& fixture) {
    const auto cases = json(fixture).GetNamedArray(L"cases");
    require(cases.Size() >= 22, "Shared theme contract must contain all cases");
    for (const auto& item : cases) {
        const auto value = item.GetObject();
        const auto name = utf8(value.GetNamedString(L"name").c_str());
        const auto document = utf8(value.GetNamedObject(L"theme").Stringify().c_str());
        bool accepted = false;
        try { const auto parsed = parseTheme(document); validateTheme(parseTheme(serializeTheme(parsed))); accepted = true; }
        catch (const std::exception&) {}
        require(accepted == value.GetNamedBoolean(L"valid"), "Shared contract mismatch: " + name);
    }
}
void testWatchedCss(const fs::path& root) {
    const auto folder=root/L"Local styles", moved=root/L"Moved styles";
    const auto source=folder/L"Night Ω.CSS", other=folder/L"Other.css";
    const auto old=folder/L"in progress.tmp";
    const std::string first=":root{--accent:#456789;}", second=":root{--accent:#bb4599;}";
    using css_watch::checkPath;
    require(checkPath(source,root)==source,"Accept a directly selected local .CSS path");
    for (const auto& bad : {fs::path(L"Night.css"), root/L".local"/L"quick.css",
            root/L".LOCAL"/L"layers"/L"quick.css", root/L"a.txt", root/L"night.txt:stream.css",
            fs::path(LR"(\\host.invalid\share\night.css)")})
        rejects([&] { checkPath(bad,root); },"Reject a nonlocal or managed CSS path");
    write(source,"\xef\xbb\xbf"+first+"\n");
    require(css_watch::read(source)==first+"\r\n","BOM and line endings in watched CSS");
    for (const auto& bad : {std::string(" \r\n"),first+'\0',first+'\xff',std::string(theme_source::maxBytes+1,'x')}) {
        write(source,bad);
        rejects([&] { css_watch::read(source); },"Invalid or oversize CSS");
    }
    write(source,first);
    fs::create_hard_link(source,other);
    rejects([&] { css_watch::read(source); },"No indirect writes through two names");
    fs::remove(other);
    {
        css_watch::Handle lock(CreateFileW(source.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,
            OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
        require(lock.get()!=INVALID_HANDLE_VALUE,"Acquire the CSS writer");
        rejects([&] { css_watch::read(source); },"Wait until editor closes the file");
    }
    constexpr UINT notification=WM_APP+47;
    const HWND owner=CreateWindowExW(0,L"Static",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
    require(owner!=nullptr,"CSS notification message window");
    css_watch::Watch watch;
    const auto next=[&]() -> WPARAM {
        MSG message{};
        const auto until=GetTickCount64()+3500;
        do {
            if (PeekMessageW(&message,owner,notification,notification,PM_REMOVE)) return message.wParam;
            Sleep(4);
        } while (GetTickCount64()<until);
        throw std::runtime_error("Missed a watched CSS notification");
    };
    const auto changed=[&] {
        for (int i=0;i<12;++i) if (watch.change(next())) return true;
        return false;
    };
    // A single save can enqueue both a size and a last-write notification.
    // Drain messages from completed test cases before testing a specific pair.
    const auto reset=[&](const fs::path& selected) {
        watch.stop();
        MSG message{};
        while (PeekMessageW(&message,owner,notification,notification,PM_REMOVE)) {}
        watch.start(owner,notification,selected,root);
    };
    reset(source);
    write(other,second);
    require(!watch.change(next()) && watch.active(),"Sibling edits must not replace Quick CSS");
    write(source,second);
    require(changed() && css_watch::read(source)==second,"In-place editor save");
    watch.stop();
    write(old,first);
    reset(source);
    require(MoveFileExW(old.c_str(),source.c_str(),MOVEFILE_REPLACE_EXISTING) && changed() &&
        css_watch::read(source)==first,"Editor atomic replacement");
    fs::remove(source);
    require(changed() && watch.active(),"Removal and replacement use the same watch");
    write(source,second);
    require(changed() && css_watch::read(source)==second,"Restored file after temporary absence");
    reset(source);
    write(source,first);
    const auto previous=next();
    reset(other);
    write(other,first);
    const auto current=next();
    require(previous!=current,"A new watch needs a distinct generation");
    require(!watch.change(previous),"A queued callback cannot consume a new watch");
    require(watch.change(current),"The new watch must still receive the event");
    reset(source);
    fs::rename(folder,moved);
    write(moved/source.filename(),second);
    const auto event=next();
    rejects([&] { watch.change(event); },"Disconnect a renamed folder");
    require(!watch.active() && watch.path().empty(),"Do not follow a moved folder");
    fs::rename(moved,folder);
    DWORD before{},after{};
    require(GetProcessHandleCount(GetCurrentProcess(),&before)!=FALSE,"Initial handle count");
    for (unsigned i=0;i<100;++i) {
        watch.start(owner,notification,source,root);
        if (i%3==0) write(source,first);
        watch.stop();
    }
    require(!watch.active() && !watch.change(previous) && GetProcessHandleCount(GetCurrentProcess(),&after) &&
        after<=before+8,"Cancelling pending CSS reads leaked handles");
    require(DestroyWindow(owner)!=FALSE,"Release the CSS message window");
    std::puts("PASS watched CSS validation, replacement, folder identity, stale notifications and 100 cancellations");
}
void testThemeSource(const fs::path& root) {
    const auto folder=root/L"Theme package";
    const auto entry=folder/L"Example.THEME.CSS";
    const std::string original=R"CSS(/* @name Example */
/* @import "absent.css"; */
@IMPORT /* prelude */ url( "colors/theme base.css" );
@import 'extra.css';
@import url(colors/channels.css);
:root{--accent:rgb(var(--ink));}
)CSS";
    write(entry,original);
    write(folder/L"colors/theme base.css","\xef\xbb\xbf@import '../extra.css';\n:root{--sidebar-bg:#abcdef;}");
    write(folder/L"colors/channels.css",":root{--ink:20 40 60;}");
    write(folder/L"extra.css",":root{--ink:1 2 3;--background-primary:#123456;}");
    const auto sheet=theme_source::read(folder);
    const auto result=quick_css::compile(preset(0),sheet.css);
    require(sheet.files==5 && !sheet.skipped && result.mapped==3 && !result.skipped &&
            result.theme.colors[1]==RGB(171,205,239) && result.theme.colors[2]==RGB(18,52,86) &&
            result.theme.colors[4]==RGB(20,40,60),"Ordered relative theme imports");
    require(sheet.css.starts_with("/* @name Example */") && sheet.css.find("/* Begin colors/theme base.css */")!=sheet.css.npos &&
            sheet.css.find("/* Begin extra.css */")!=sheet.css.rfind("/* Begin extra.css */") &&
            sheet.css.find("\xef\xbb\xbf")==sheet.css.npos && read(entry)==original,"Source markers, metadata, repeated imports or source preservation");
    require(!theme_source::pluginFolder(folder),"CSS-only folder misclassified as a plugin");
    write(folder/L"index.ts","export default {};");
    require(theme_source::pluginFolder(folder),"Plugin entry lost to CSS drop");
    write(folder/L"second.theme.css",":root{--accent:#def;}");
    rejects([&]{theme_source::read(folder);},"Ambiguous entry file");
    require(theme_source::read(entry).css==sheet.css,"Explicit theme entry in ambiguous folder");
    write(entry,R"CSS(@charset "UTF-8";
        @import url("https://example.invalid/no.css");
        @import "no-file.css" print;
        @import "//example.invalid/skip.css";
        @import "extra.css";
        .notice{content:"@import 'ignored.css';"}
        @import "late.css";)CSS");
    const auto offline=theme_source::read(entry);
    require(offline.files==2 && offline.skipped==3 && offline.css.find("https://example.invalid/no.css")!=offline.css.npos &&
        offline.css.find("--background-primary:#123456")!=offline.css.npos,"Offline imports or quoted and late import handling");
    const auto partial=quick_css::compile(preset(0),offline.css);
    require(partial.firstGap.find("@import")!=partial.firstGap.npos && partial.mapped==1,
            "Skipped imports should be reported without dropping supported rules");
    const std::string variants=R"CSS(
        @import url("extra.css") only screen and (prefers-color-scheme: dark);
        @import "colors/theme base.css" SCREEN and (prefers-color-scheme : LIGHT);
        @import "missing.css" screen and (width > 800px);
        @media all { :root { --accent:#abc; } }
        @media screen and (prefers-color-scheme: light) { :root { --accent:#def; } }
    )CSS";
    write(entry,variants);
    const auto modes=theme_source::read(entry);
    auto light=preset(0); light.cssMode=L"light";
    const auto darkTheme=quick_css::compile(preset(0),modes.css).theme;
    const auto lightTheme=quick_css::compile(light,modes.css).theme;
    require(modes.files==4 && modes.skipped==1 && read(entry)==variants &&
            darkTheme.colors[1]==preset(0).colors[1] && lightTheme.colors[1]==RGB(171,205,239) &&
            darkTheme.colors[4]==RGB(170,187,204) && lightTheme.colors[4]==RGB(221,238,255),
            "Conditional imports must switch with the theme mode and preserve the source");
    write(root/L"outside.css",":root{--accent:#bad;}");
    write(folder/L"loop.css","@import 'Example.THEME.CSS';");
    write(folder/L"invalid.css",std::string("/*\xff*/"));
    write(folder/L"zero.css",std::string("/*\0*/",5));
    write(folder/L"huge.css",std::string(theme_source::maxBytes,' '));
    write(folder/L"not-css.txt",":root{--accent:#bad;}");
    for (const auto* ref : {"loop.css","../outside.css","colors/../../outside.css","/outside.css","C:/outside.css",
             "colors/not-found.css","invalid.css","zero.css","huge.css","not-css.txt","extra.css:stream.css"}) {
        write(entry,std::string("@import '")+ref+"';");
        rejects([&]{theme_source::read(entry);},std::string("Reject ")+ref);
    }
    for (const auto* invalid : {"@import 'extra.css'", "@import url(extra.css;", "@import 'extra.css' screen {",
                                "@charset 'latin1';", "/* incomplete", "@import 'unfinished;"}) {
        write(entry,invalid);
        rejects([&]{theme_source::read(entry);},"Incomplete import prelude");
    }
    std::string repeated;
    for (int i=0;i<64;++i) repeated+="@import 'extra.css';";
    write(entry,repeated);
    rejects([&]{theme_source::read(entry);},"Repeated import budget");
    for (int i=0;i<13;++i)
        write(folder/(std::to_string(i)+".css"),"@import '"+std::to_string(i+1)+".css';");
    write(folder/L"13.css",":root{--accent:#fff;}");
    rejects([&]{theme_source::read(folder/L"0.css");},"Import depth");
    std::puts("PASS local CSS imports nested order repeats comments offline limits containment and cycles");
}

void testEnabledPlugins(const fs::path& root) {
    namespace list=bp::vencord_library;
    const auto path=root/L"Enabled list"/L"settings.json";
    write(path,R"({"plugins":{"One":{"enabled":true},"Two":{"enabled":false},"Text":{"enabled":"true"},"Other":13}})");
    require(list::enabled(path)==list::Names{L"One"},"Expected only explicit boolean enabled flags");
    write(path,R"({"settings":{"plugins":{"File":{"enabled":true,"folder":"path"},"Two":{"enabled":true}}},"plugins":{"Outer":{"enabled":true}}})");
    require(list::enabled(path)==list::Names{L"File",L"Two"},"Do not merge other backup fields");
    for (const auto data:{"not json","{}","{\"plugins\":{}}","{\"plugins\":{\"One\":{\"enabled\":1}}}"}) {
        write(path,data);
        rejects([&]{list::enabled(path);},"Invalid or empty Vencord plugin list");
    }
}
void testLocalLibraries(const fs::path& root) {
    namespace lib=bp::local_libraries;
    using lib::Kind;
    const auto work=root/L"Local libraries",bdRoot=work/L"BetterDiscord",vc=work/L"Vencord";
    const lib::Roots sources{bdRoot,vc};
    require(lib::scan(sources).sources.empty() && !fs::exists(work),"Discovery created a missing library");
    require(lib::scan({L"relative",root.root_path()}).sources.empty(),"Discovery accepted an unsafe root");
    const auto script=bdRoot/L"plugins/Ámbar.plugin.js";
    write(script,"not executable");
    write(bdRoot/L"plugins/Ámbar.config.json","{}");
    write(bdRoot/L"plugins/plugin.js","ignored");
    write(bdRoot/L"plugins/shared/Hidden.plugin.js","ignored");
    write(bdRoot/L"themes/b.THEME.CSS","body{}");
    write(bdRoot/L"themes/base.css","ignored");
    write(bdRoot/L"data/canary/custom.css","body{}");
    write(bdRoot/L"data/unknown/custom.css","ignored");
    write(vc/L"themes/Winter.theme.css","body{}");
    write(vc/L"themes/alpha.css","body{}");
    write(vc/L"settings/quickCss.css","body{}");
    write(vc/L"settings/settings.json","{}");
    write(vc/L"settings/other.json","ignored");
    const auto found=lib::scan(sources);
    const auto& rows=found.sources;
    require(!found.incomplete && rows.size()==8,"Expected 8 local libraries, found "+std::to_string(rows.size()));
    require(rows[0].kind==Kind::files && rows[0].files==lib::Paths{script} &&
        rows[1].kind==Kind::preferences && rows[1].files.size()==1 && rows[2].files.size()==1 &&
        rows[3].kind==Kind::quickCss && rows[3].name.ends_with(L"canary"),"Incorrect BetterDiscord file grouping");
    require(rows[4].files==lib::Paths{vc/L"themes/alpha.css",vc/L"themes/Winter.theme.css"} &&
        rows[5].kind==Kind::enabled && rows[6].kind==Kind::preferences && rows[7].kind==Kind::quickCss,"Vencord files or ordering incorrect");
    require(rows[0].name.ends_with(L"(1)") && rows[4].name.ends_with(L"(2)") &&
        !rows[5].name.ends_with(L"(1)") && !rows[6].name.ends_with(L"(1)"),
        "A single settings file is not a count of plugins");
    for (const auto& row:rows) lib::validate(row.files);
    require(read(script)=="not executable","Discovery modified a plugin");
    fs::remove(script);
    rejects([&]{ lib::validate(rows.front().files); },"Review after a file disappeared");
    fs::create_directory(script);
    rejects([&]{ lib::validate(rows.front().files); },"Review after a folder replaced a file");
    rejects([]{ lib::validate({}); },"Review empty selection");
    for (size_t i=0;i<addon_import::maxRows;++i)
        write(vc/L"themes"/(L"Color "+std::to_wstring(i)+L".css"),"body{}");
    const auto batches=lib::scan({{},vc});
    require(batches.sources.size()==5 && batches.sources[0].files.size()==addon_import::maxRows &&
        batches.sources[1].files.size()==2 && batches.sources[0].name!=batches.sources[1].name,
        "Large libraries should split into independent review batches");
}
void testPluginPreferences(const fs::path& root) {
    namespace prefs=bp::plugin_preferences;
    const auto work=root/L"Imported settings",files=work/L"Backups";
    const auto bd=files/L"Café.config.json",vc=files/L"VencordBackup.json";
    const std::string original=R"({"show":true,"old":1,"size":10,"enabled":true,"secret":"ignore","nested":{"api_key":1},"key/\"":{"note":"♥","list":[false,null,4]}})";
    write(bd,"\xef\xbb\xbf"+original);
    write(vc,R"({"settings":{"plugins":{"Sunny":{"enabled":true,"tint":"blue","font":12,"cookie":"skip","other":{"sessionId":1}},"Running":{"open":1},"Absent":{"n":2}},"appearance":{"zoom":5}},"quickCss":"body{}"})");
    const auto make=[&](std::wstring name,bool vencord) {
        PluginInfo p;
        p.id=p.name=name;
        p.entryFile=work/L"plugins"/(name+(vencord ? L".vencord.js" : L".plugin.js"));
        p.available=p.singleFile=true;
        p.runtime=L"js";
        return p;
    };
    std::vector<PluginInfo> plugins{make(L"Café",false),make(L"Sunny",true),make(L"Running",true)};
    plugins[2].running=true;
    addon::Store db(work);
    const std::wstring first=L"js:Café",second=L"js:Sunny";
    const std::string old=R"(D["Café","old"])",show=R"(D["Café","show"])";
    db.insertMissing({{first,{{old,"11"}}}});
    const auto review=prefs::inspect(work,{bd,vc,bd},plugins);
    require(review.size()==4 && review[0].ready() && review[1].ready() && !review[2].ready() && !review[3].ready() &&
        review[0].settings->count==3 && review[1].settings->count==2,"Match installed, disabled plugins once per review");
    require(db.load(first).size()==1 && db.load(second).empty(),"Review must not save settings");
    write(bd,R"({"show":false})");
    const std::vector<addon_import::Settings> selected{review[0].settings,review[1].settings};
    plugins[1].enabled=true;
    rejects([&]{prefs::apply(work,selected,plugins);},"Changed plugin eligibility");
    plugins[1].enabled=false;
    require(db.load(first).size()==1,"Changing another plugin cancels the whole import");
    prefs::apply(work,selected,plugins);
    const auto after=db.load(first),values=db.load(second);
    require(after.size()==4 && after.at(old)=="11" && after.at(show)=="true" && after.at(R"(D["Café","size"])")=="10" &&
        JsonObject::Parse(wide(after.at(R"(D["Café","key/\""])"))).GetNamedString(L"note")==L"♥",
        "Original BdApi.Data names and values match the snapshot without overwriting existing keys");
    const auto options=JsonObject::Parse(wide(values.at(prefs::vencordKey)));
    require(values.size()==1 && options.Size()==2 && options.GetNamedString(L"tint")==L"blue" &&
        options.GetNamedNumber(L"font")==12 && db.load(L"js:Running").empty() && db.load(L"js:Absent").empty(),
        "Vencord import is scoped to settings without switches, account or global preferences");
    require(!prefs::inspect(work,{bd,vc},plugins).front().ready() && !prefs::inspect(work,{vc},plugins).front().ready(),
        "Existing preferences win on retry");
    const auto lib=files/L"Sections.config.json",plain=files/L"Direct.config.json";
    auto sections=make(L"Sections",false);
    sections.librarySettings=true;
    plugins.push_back(sections);
    plugins.push_back(make(L"Direct",false));
    const std::string display=R"(D["Sections","BDFDB/display"])";
    write(lib,R"({"display":{"compact":true,"future":5}})");
    const auto legacy=prefs::inspect(work,{lib},plugins);
    require(legacy.size()==1 && legacy[0].ready() && legacy[0].settings->data.contains(display) &&
        !legacy[0].chooseProfile,"Legacy library sections need the editor namespace");
    write(lib,R"({"all":{"display":{"compact":true},"enabled":true,"auth":{"password":"ignore"}}})");
    write(plain,read(lib));
    const auto shared=prefs::inspect(work,{lib,plain},plugins);
    require(shared.size()==2 && shared[0].ready() && shared[0].settings->data.size()==1 &&
        shared[0].settings->data.contains(display) && !shared[0].chooseProfile && !shared[1].ready(),
        "Unsafe nested sections or switches escaped filtering");
    write(plain,R"({"all":{"compact":true}})");
    const auto directAll=prefs::inspect(work,{plain},plugins);
    require(directAll[0].ready() && directAll[0].settings->data.contains(R"(D["Direct","all"])"),
        "An ordinary plugin's key named all was unwrapped");
    write(lib,R"({"10000000000000001234":{"display":{"compact":false}},"all":{"display":{"compact":true}}})");
    const auto scoped=prefs::inspect(work,{lib,lib},plugins);
    require(scoped.size()==3 && scoped[0].chooseProfile && scoped[1].chooseProfile &&
        scoped[0].ready() && scoped[1].ready() && !scoped[2].ready() &&
        scoped[0].name.find(L"10000000000000001234")==std::wstring::npos &&
        scoped[1].name.find(L"10000000000000001234")==std::wstring::npos,"Profile choice and masked labels");
    rejects([&]{prefs::apply(work,{scoped[0].settings,scoped[1].settings},plugins);},"Merging two profiles");
    require(db.load(L"js:Sections").empty(),"A partial profile was committed");
    const size_t chosen=scoped[0].name.ends_with(L"1234") ? 0u : 1u;
    prefs::apply(work,{scoped[chosen].settings},plugins);
    const auto selectedProfile=db.load(L"js:Sections");
    require(selectedProfile.size()==1 && selectedProfile.at(display)==R"({"compact":false})" &&
        !prefs::inspect(work,{lib},plugins).front().ready(),"The selected profile or the existing settings changed");
    const auto direct=files/L"settings.json",bad=files/L"bad.json",missing=files/L"Different.config.json";
    write(direct,R"({"plugins":{"Running":{"enabled":false,"flag":true,"__proto__":{},"list":[{"constructor":"ignore"}]}}})");
    write(missing,original);
    write(bad,"{");
    plugins[2].running=false;
    const auto quick=prefs::quickCss(vc);
    require(quick.css=="body{}" && quick.images.names.empty() && quick.images.root.empty() && !quick.skipped,"Quick CSS is independent of plugin preferences");
    const auto css=files/L"Quick CSS.json";
    write(css,R"json({"quickCss":"@import 'local.css';\n@import 'https://example.org/base.css';\n:root{--accent:#112233}"})json");
    write(files/L"local.css","body{color:red;}");
    auto preview=prefs::quickCss(css);
    require(preview.skipped==2 && preview.imports.pending.size()==2 && preview.css.find("color:red")==std::string::npos &&
        preview.imports.matches(preview.css),"A backup cannot open sibling stylesheets");
    rejects([&]{prefs::quickCss(bd);},"Missing Quick CSS");
    write(css,R"({"quickCss":false})");
    rejects([&]{prefs::quickCss(css);},"Wrong Quick CSS type");
    write(css,"{\"quickCss\":\""+std::string(theme_source::maxEditorBytes+1,'x')+"\"}");
    rejects([&]{prefs::quickCss(css);},"Quick CSS backup byte limit");
    auto other=prefs::inspect(work,{direct,bad,missing},plugins);
    require(other.size()==3 && other[0].ready() && other[0].settings->count==1 && !other[1].ready() && !other[2].ready(),
        "Direct Vencord file, nested exclusions, malformed and unmatched files");
    write(bad,std::string(prefs::maxInput+1,' '));
    require(!prefs::inspect(work,{bad},plugins)[0].ready(),"Oversized backup rejected");
    rejects([&]{db.insertMissing({{first,{{"new","1"}}},{second,{{prefs::vencordKey,"{}"}}}});},"Concurrent value collision");
    require(db.load(first)==after && db.load(second)==values,"Rollback includes earlier owners");
    rejects([&]{db.insertMissing({{first,{{"x",std::string(addon::maxValue+1,'0')}}}});},"Preference quota");
    require(db.load(first)==after,"Preference quota failure leaves data intact");

    auto alias=make(L"Display name",false);
    alias.entryFile=work/L"plugins/On  Disk.plugin.js";
    const auto named=files/L"On--Disk.config.json";
    write(named,R"({"sort":"custom","enabled":true})");
    const auto imported=prefs::inspect(work,{named},{alias});
    const auto key=R"(D["On--Disk","sort"])";
    require(imported.front().ready() && imported.front().settings->count==1 &&
        imported.front().settings->plugin==alias.id && imported.front().settings->data.at(key)==R"("custom")",
        "Match BdApi.Data(meta.slug, key) using the exact filename slug");
    auto conflict=make(L"On--Disk",false);
    require(!prefs::inspect(work,{named},{alias,conflict}).front().ready() &&
        !prefs::inspect(work,{named},{conflict,alias}).front().ready(),"Do not guess between plugin names and slugs");
    conflict.id=L"Another name";
    require(!prefs::inspect(work,{named},{alias,conflict}).front().ready(),"Ambiguous filename slug");
    alias.librarySettings=true;
    require(!prefs::inspect(work,{named},{alias}).front().ready(),"Library profile keys use the declared identity");
    alias.librarySettings=false;
    prefs::apply(work,{imported.front().settings},{alias});
    require(db.load(L"js:Display name").at(key)==R"("custom")" && db.load(L"js:On--Disk").empty(),
        "Slug determines the key but never the owner");

    const auto existing=std::string(R"({ "tint": "kept", "extra":9007199254740993, "x":"\u0026", "choice":null })")+"\r\n";
    const auto merged=files/L"More.json";
    write(merged,R"({"plugins":{"Sunny":{"tint":"new","choice":3,"font":25,"enabled":true,"apiKey":"skip","view":{"left":true}}}})");
    const auto replace=[&](std::string value) {
        const auto current=db.load(second);
        addon::Values next;
        if (!value.empty()) next.emplace(prefs::vencordKey,std::move(value));
        require(db.save(second,current,next),"Prepare an existing Vencord settings record");
    };
    replace(existing);
    const auto changes=prefs::inspect(work,{merged},plugins);
    const auto more=changes[0].settings;
    require(changes.size()==1 && changes[0].ready() && more->count==2 && more->priorVencord==existing,
        "Only absent top-level Vencord options are offered");
    const auto before=db.load(first);
    write(bd,R"({"never":true})");
    const auto extra=prefs::inspect(work,{bd},plugins).front().settings;
    for (auto changed:{"{}", ""}) {
        replace(changed);
        const auto current=db.load(second);
        rejects([&]{prefs::apply(work,{extra,more},plugins);},"Stale or deleted Vencord settings must cancel the whole import");
        require(db.load(first)==before && db.load(second)==current,"Stale reviewed merge rolled back earlier plugins");
    }
    for (auto invalid:{"[]","null","0","{","{\"a\":1}junk"}) {
        replace(invalid);
        require(!prefs::inspect(work,{merged},plugins).front().ready(),"Never overwrite an invalid saved record");
    }
    replace(existing);
    prefs::apply(work,{more},plugins);
    const auto saved=db.load(second).at(prefs::vencordKey);
    const auto obj=JsonObject::Parse(wide(saved));
    require(saved.starts_with(existing.substr(0,existing.rfind('}'))) && saved.ends_with("}\r\n") &&
        obj.Size()==6 && obj.GetNamedNumber(L"font")==25 && obj.GetNamedObject(L"view").GetNamedBoolean(L"left") &&
        obj.GetNamedString(L"tint")==L"kept" && obj.GetNamedValue(L"choice").ValueType()==JsonValueType::Null &&
        !prefs::inspect(work,{merged},plugins).front().ready(),"Save missing fields once and preserve all prior bytes");
    replace(" {  } ");
    const auto blank=prefs::inspect(work,{merged},plugins).front().settings;
    prefs::apply(work,{blank},plugins);
    require(JsonObject::Parse(wide(db.load(second).at(prefs::vencordKey))).Size()==4,
        "Merge into an empty Vencord object without a leading comma");
    replace("{\"pad\":\""+std::string(addon::maxValue-10,'a')+"\"}");
    require(!prefs::inspect(work,{merged},plugins).front().ready(),"Merged record respects the 64 KiB quota");
    rejects([&]{db.writeReviewed({{first,{{"new","x"}}}},{{first,{{"different","y"}}}});},
        "A comparison key must be part of the reviewed write");
}

void testMixedImports(const fs::path& root) {
    namespace links=bp::linked_css;
    const auto folder=root/L"Mixed";
    const auto entry=folder/L"Mixed.theme.css";
    const std::string original="/* \xe2\x98\x85 */\n@import 'base.css';\r\n"
        "@import 'light.css' (prefers-color-scheme: light);\n"
        "@import 'https://styles.example.org/a/main.css';\n"
        "@import 'https://ignored.example.org/print.css' print;\n"
        ":root{--accent:var(--tone);}\n"
        "/* @import 'https://ignored.example.org/comment.css'; */\n"
        "@import 'https://ignored.example.org/late.css';";
    write(entry,original);
    write(folder/L"base.css",":root{--tone:#010101;--sidebar-bg:#111111;}");
    write(folder/L"light.css","@import 'https://light.example.org/colors.css';\n@import 'https://styles.example.org/a/main.css';");
    auto sheet=theme_source::read(entry);
    const links::Hosts approved{"light.example.org","styles.example.org"};
    require(links::origins(sheet.css).empty() && links::origins(sheet.css,sheet.imports)==approved,
            "Only original leading imports are eligible after local rules");
    const auto editor=theme_source::editorText(sheet.css,&sheet.imports)+"\r\n:root{--background-primary:#334455;}";
    require(links::origins(editor,sheet.imports)==approved && editor.find("\r\r\n")==editor.npos,
            "Windows formatting or a trailing edit lost the original imports");
    std::vector<std::string> calls;
    const auto fetch=[&](const links::Link& url,size_t)->std::string {
        calls.push_back(url.url());
        if (url.path=="/colors.css") return ":root{--sidebar-bg:#223344;}";
        if (url.path=="/a/main.css") return "@import './tone.css';@import 'https://denied.example.org/no.css';";
        if (url.path=="/a/tone.css") return ":root{--tone:#abcdef;--background-image:url(./sky.png);}";
        throw std::runtime_error("Unexpected download");
    };
    const auto changed=std::string("/* changed */")+editor;
    require(links::origins(changed,sheet.imports).empty(),"Stale positions after an edit");
    rejects([&]{links::expand(changed,approved,fetch,sheet.imports);},"Edited imports cannot use stale approvals");
    rejects([&]{links::expand(editor,{"other.example.org"},fetch,sheet.imports);},"Denied imports");
    require(calls.empty(),"Contacted a site before approval");
    const auto copy=links::expand(editor,approved,fetch,sheet.imports);
    require(calls==std::vector<std::string>{"https://light.example.org/colors.css","https://styles.example.org/a/main.css",
            "https://styles.example.org/a/tone.css"} && copy.loaded==5 && copy.skipped==3 &&
            copy.css.find("https://styles.example.org/a/sky.png")!=copy.css.npos && read(entry)==original,
            "Mixed import order, nested approval, URL resolution, cache or original file changed");
    auto light=preset(0); light.cssMode=L"light";
    const auto dark=quick_css::compile(preset(0),copy.css);
    require(dark.theme.colors[1]==RGB(17,17,17) && dark.theme.colors[4]==RGB(171,205,239) &&
            dark.theme.colors[2]==RGB(51,68,85) && quick_css::compile(light,copy.css).theme.colors[1]==RGB(34,51,68),
            "Offline snapshot lost media scope or source order");

    calls.clear();
    std::string many;
    for (int i=0;i<63;++i) many+="@import 'base.css';";
    write(entry,many+"@import 'https://light.example.org/colors.css';");
    const auto full=theme_source::read(entry);
    rejects([&]{links::expand(full.css,approved,fetch,full.imports);},"Local and remote file counts must combine");
    for (int i=0;i<12;++i) write(folder/(std::to_string(i)+".css"),
        i==11 ? "@import 'https://light.example.org/colors.css';" : "@import '"+std::to_string(i+1)+".css';");
    const auto deep=theme_source::read(folder/L"0.css");
    rejects([&]{links::expand(deep.css,approved,fetch,deep.imports);},"Local and remote nesting must combine");
    require(calls.empty(),"Over-budget links started downloads");
    std::puts("PASS mixed CSS original imports approval CRLF cache media cascade and shared limits");
}

#include "betterdiscord_catalog_tests.inc"

void testLinkedCss() {
    namespace links=bp::linked_css;
    const auto direct=links::stylesheet(" HTTPS://Themes.Example.org/styles/main.css\r\n");
    const auto hosts=links::origins(direct);
    const auto preview=quick_css::compile(preset(0),direct,quick_css::Target::linkedPreview);
    require(!preview.mapped && preview.skipped==1 && preview.panelCss.empty(),"No changes before approval");
    rejects([&]{quick_css::compile(preset(0),direct);},"An unresolved URL cannot be saved as a theme");
    require(hosts==links::Hosts{"themes.example.org"},"CSS origin must match the displayed hostname");
    const auto source=direct+direct+R"CSS(
        @import "https://other.example.org/print.css" print;
        :root{--accent:var(--tone)}
        /* @import "https://other.example.org/no.css"; */
        @import "https://other.example.org/late.css";
    )CSS";
    require(links::origins(source)==hosts,"Only supported leading imports qualify");
    const auto named=links::link("https://example.org/gh/library@v2/theme+/blue sky&sea.css");
    const auto encoded=links::link("https://example.org/gh/library@v2/theme+/blue%20sky&sea.css");
    require(named && encoded && named->url()=="https://example.org/gh/library@v2/theme+/blue%20sky&sea.css" &&
            encoded->url()==named->url(),"CSS path characters or canonical spaces");
    for (auto invalid:{"https://a.example/a%2fb.css","https://a.example/a%5Cb.css","https://a.example/a%2520.css",
                      "https://a.example/%2e%2e/a.css","https://a.example/a%.css","https://a.example/a%0d.css",
                      "https://a.example/a#.css","https://a.example/ab\tc.css","https://me@a.example/ok.css"})
        require(!links::link(invalid),"Ambiguous remote path");
    for (auto invalid : {"http://example.org/a.css","https://name@example.org/a.css","https://example.org:8080/a.css",
        "https://example.org/../a.css","https://example.org/n.txt","https://example.org/a.css?q=1",
        "https://file.local/a.css","https://127.0.0.1/theme.css","https://example.org/dir\\x.css",
        "https://example.org/a*/bad.css","//other.example.org/s.css","file:///a.css"})
        require(!links::link(invalid),"Unsupported stylesheet address");
    std::vector<std::string> calls;
    const auto fetch=[&](const links::Link& url,size_t) -> std::string {
        calls.push_back(url.url());
        if (url.path=="/styles/main.css") return R"CSS(@charset "UTF-8";
            @import "./base.css";
            @import "https://other.example.org/extra.css";
            @import "local.css" print;
            :root{--sidebar-bg:#112233})CSS";
        if (url.path=="/styles/base.css") return "@import '../palette.css';";
        if (url.path=="/palette.css") return "\xef\xbb\xbf:root{--tone:oklch(75% .1 215)}";
        throw std::runtime_error("Unapproved URL");
    };
    rejects([&]{links::expand(source,{},fetch);},"Refuse an empty permission set");
    rejects([&]{links::expand(source,{"elsewhere.example.org"},fetch);},"Refuse unapproved sites");
    require(calls.empty(),"Denied imports started a download");
    const auto snapshot=links::expand(source,hosts,fetch);
    const auto compiled=quick_css::compile(preset(0),snapshot.css);
    require(calls==std::vector<std::string>{"https://themes.example.org/styles/main.css",
            "https://themes.example.org/styles/base.css","https://themes.example.org/palette.css"} &&
            snapshot.loaded==6 && snapshot.skipped==5 && snapshot.css.find("local.css")==snapshot.css.npos &&
            compiled.theme.colors[1]==RGB(17,34,51) && compiled.theme.colors[4]==RGB(88,190,213),
            "Nested imports, approved host cache, offline compilation or source order");
    const std::string conditional=R"CSS(
        @import "https://themes.example.org/styles/main.css" screen and (prefers-color-scheme: light);
        @import "https://other.example.org/skip.css" screen and (prefers-contrast: more);
        :root { --accent:#456; }
    )CSS";
    require(links::origins(conditional)==hosts,"Only supported conditions can request a download");
    calls.clear();
    const auto themed=links::expand(conditional,hosts,fetch);
    auto light=preset(0); light.cssMode=L"light";
    require(calls.size()==3 && quick_css::compile(preset(0),themed.css).theme.colors[1]==preset(0).colors[1] &&
            quick_css::compile(light,themed.css).theme.colors[1]==RGB(17,34,51),
            "Linked theme snapshot did not preserve the media group");
    const auto bad=[&](const std::string& css) {
        rejects([&]{links::expand(direct,hosts,[&](const links::Link&,size_t){return css;});},"Invalid remote import");
    };
    bad("@import './main.css';");
    bad(std::string(links::maxBytes,' '));
    bad(std::string("a\0b",3));
    bad("/*\xff*/");
    bad("@import 'unterminated");
    std::string many;
    for (int i=0;i<65;++i) many+=direct;
    rejects([&]{links::expand(many,hosts,[](const links::Link&,size_t){return "a{}";});},"Repeated import limit");
    int depth=0;
    rejects([&]{links::expand(direct,hosts,[&](const links::Link&,size_t){
        return "@import '"+std::to_string(++depth)+".css';";
    });},"Recursive depth limit");
    require(depth==12,"Linked CSS depth was not bounded");
    std::puts("PASS linked CSS explicit hosts relative cache limits denial and offline palette");
}

void testRelativeImages(const fs::path& root) {
    const auto folder=root/L"Theme pictures";
    const auto entry=folder/L"Theme.theme.css";
    const std::string original=R"CSS(@import "dark/colors.css";
        @import "light/colors.css" (prefers-color-scheme: light);
        body{background-image:var(--picture)})CSS";
    const std::string child=R"CSS(/* url(ghost.png) */
        :root{--label:"url(ghost.png)";--picture:URL('art/blue sky.PNG')})CSS";
    write(entry,original);
    write(folder/L"dark/colors.css",child);
    write(folder/L"light/colors.css",child);
    const auto sheet=theme_source::read(folder);
    auto base=preset(0);
    const auto dark=quick_css::compile(base,sheet.css);
    base.cssMode=L"light";
    const auto light=quick_css::compile(base,sheet.css);
    require(dark.localImage=="dark/art/blue sky.PNG" && light.localImage=="light/art/blue sky.PNG" &&
            !dark.wallpaper && sheet.images.names.size()==2 && sheet.images.contains(dark.localImage) &&
            sheet.images.contains(light.localImage) && sheet.css.find("/* url(ghost.png) */")!=sheet.css.npos &&
            read(entry)==original && read(folder/L"dark/colors.css")==child && read(folder/L"light/colors.css")==child,
            "Nested image references lost source scope or changed an original");
    rejects([&]{sheet.images.checked(dark.localImage);},"Missing image");
    write(folder/wide(dark.localImage),"image placeholder");
    require(sheet.images.checked(dark.localImage)==fs::canonical(folder/wide(dark.localImage)),
            "Referenced local image path");
    rejects([&]{sheet.images.checked("light/unlisted.png");},"Unlisted path");
    rejects([&]{theme_source::ImageFiles{}.checked(dark.localImage);},"No folder after restart");
    write(entry,"@import 'dark/colors.css';");
    write(folder/L"dark/colors.css",":root{--background-image:url(../art/sky.jpg)}");
    const auto shared=theme_source::read(entry);
    require(quick_css::compile(base,shared.css).localImage=="art/sky.jpg","Parent folder in selected theme");
    const std::string direct=":root{--background-image:url('./art/sky.jpg')}";
    write(entry,direct);
    const auto single=theme_source::read(entry);
    require(single.css==direct && single.images.contains(quick_css::compile(base,direct).localImage),
            "Top-level stylesheet changed or lost its base");
    write(entry,"@import 'dark/colors.css';");
    for (auto name:{"../../outside.png","/root.png","//network/art.jpg","C:/outside.png","file:///sky.jpg",
                    "image.jpg?query","dir./x.png","x.svg","stream:photo.png","a%2fb.png","~/../outside.txt"}) {
        write(folder/L"dark/colors.css",std::string(":root{--accent:#abc;--background-image:url(")+name+")}");
        const auto invalid=theme_source::read(entry);
        require(invalid.images.names.empty() && !quick_css::compile(base,invalid.css).hasImage(),
                "An unsupported file escaped the selected theme");
    }
    namespace links=bp::linked_css;
    const auto source=links::stylesheet("https://themes.example.org/themes/start.css");
    unsigned requests=0;
    const auto remote=links::expand(source,links::origins(source),[&](const links::Link& ref,size_t)->std::string {
        ++requests;
        require(ref.resource==links::Resource::css,"Fetching CSS must not load an image");
        if (ref.path=="/themes/start.css") return "@import 'parts/colors.css';body{background:var(--photo)}";
        require(ref.path=="/themes/parts/colors.css","Relative stylesheet URL");
        return ":root{--photo:/* hero */url(../art/bg.webp);--light:url(/cover.png)}";
    });
    const auto linked=quick_css::compile(base,remote.css);
    require(requests==2 && linked.wallpaper && linked.wallpaper->url()=="https://themes.example.org/themes/art/bg.webp" &&
            linked.localImage.empty() && remote.css.find("https://themes.example.org/cover.png")!=remote.css.npos,
            "Resolve images against the linked file without a download");
    std::puts("PASS relative images nested source bases modes local boundaries and separate remote approval");
}

void testWallpaperCss() {
    auto base=preset(0);
    const auto sheet=R"CSS(
        :root { --art: url('https://Images.example/sky.JPG'); --background-image: var(--art); }
        .theme-light { --background-image: url(https://light.example/day.png) !important; }
        :root { --background-image: var(--art); }
        .avatar { background-image:url(https://ignored.example/avatar.png) }
    )CSS";
    const auto dark=quick_css::compile(base,sheet);
    require(dark.wallpaper && dark.wallpaper->url()=="https://images.example/sky.JPG" &&
        dark.wallpaper->resource==linked_css::Resource::image && dark.panelCss.find("https:")==std::string::npos &&
        dark.theme.wallpaperAsset.empty(),"CSS should only offer a wallpaper for review");
    base.cssMode=L"light";
    const auto light=quick_css::compile(base,sheet);
    require(light.wallpaper && light.wallpaper->host=="light.example","CSS mode or priority ignored");
    const auto body=quick_css::compile(base,std::string(sheet)+R"CSS(
        body { background-image:var(--missing,URL("https://body.example/hero.webp")) !important;
               background:url(https://later.example/ignored.jpg) }
    )CSS");
    require(body.wallpaper && body.wallpaper->host=="body.example","Body image cascade and fallback");
    const auto layered=quick_css::compile(base,std::string(sheet)+R"CSS(
        .window, body { background: transparent; }
        #app .layer { background: var( --background-image ) center/cover no-repeat; }
    )CSS");
    require(layered.wallpaper && layered.wallpaper->host=="light.example","Transparent body suppressed separate image layer");
    const auto painted=R"CSS(
        :root { --background-image:url(https://art.example/a.png); --soft:5px; --fit:contain; }
        body { background:none; }
        #shell .sky::before { content:""; backdrop-filter:blur(var(--soft)) !important; }
        .avatar::before { content:""; backdrop-filter:blur(17px); }
        #shell .sky { background:var(--background-image); background-position:25% bottom;
                      background-size:var(--fit,cover); }
        #shell .sky::before { backdrop-filter:blur(30px); display:var(--visible,block); }
    )CSS";
    const auto layeredEffect=quick_css::compile(base,painted);
    require(layeredEffect.wallpaper && layeredEffect.filters==wallpaper::Filters{{wallpaper::Effect::blur,5}} && layeredEffect.imageFrame.fit &&
        layeredEffect.imageFrame.x==0.25 && layeredEffect.imageFrame.y==1,
        "Wallpaper layer lost its framing or matched another backdrop");
    for (const auto* overrideCss : {
        "body{--visible:none}", "#shell .sky::before{content:none}",
        "#shell .sky::before{backdrop-filter:none!important}",
        "#shell .sky::after{content:'';backdrop-filter:blur(1px)}",
        "body{background:url(other.png)}", "#shell .sky{background:none}",
        ".other{background:var(--background-image)}" })
        require(quick_css::compile(base,std::string(painted)+overrideCss).filters.empty(),
                "Ambiguous, overridden or hidden wallpaper blurred");
    const auto directFilter=quick_css::compile(base,
        "body{background-image:url(art.png);filter:blur(var(--size, 2.5px))} .card{filter:blur(17px)}");
    require(directFilter.localImage=="art.png" && directFilter.filters==wallpaper::Filters{{wallpaper::Effect::blur,2.5}},"Direct wallpaper filter");
    for (const auto* effect:{"blur(-1px)","blur(infpx)","blur(33px)","blur(4%)","blur(2px) brightness(-2)",
                            "blur(3px) blur(1px)","url(unknown)","blur(var(--missing))"})
        require(quick_css::compile(base,std::string("body{background:url(test.png);filter:")+effect+"}").filters.empty(),
                "Unsupported filter was partly applied");
    using wallpaper::Effect;
    using wallpaper::Filters;
    const auto effectList=quick_css::compile(base,R"CSS(
        :root { --power:75%; --screen-filter: saturate(calc(var(--saturation-factor, 1) * 1)); }
        body { background:url(art.png);
               filter:var(--screen-filter) brightness(calc(var(--power) + 5%)) blur(calc(2 * 2px))
                      contrast(125%) opacity(.5) hue-rotate(-.25turn) }
    )CSS");
    require(effectList.filters==Filters{{Effect::saturate,1},{Effect::brightness,.8},{Effect::blur,4},
            {Effect::contrast,1.25},{Effect::opacity,.5},{Effect::hue,270}},
            "Wallpaper filter list lost order, variables or units");
    const auto forwarded=quick_css::compile(base,R"CSS(
        :root { --background-image:url(art.png); --base-filter:saturate(calc(var(--factor, 0.75) * 2)); }
        .backdrop { background:var(--background-image) center/cover no-repeat; filter:var(--base-filter) }
        .avatar { filter:blur(30px) }
    )CSS");
    require(forwarded.filters==Filters{{Effect::saturate,1.5}} &&
            wallpaper::describe(forwarded.filters)==L"\nSaturation 150%","Wallpaper layer filter isolation");
    require(background_css::filters("GRAYSCALE() invert(200%) blur() opacity(100%) SEPia() hue-rotate(100grad)")==
            Filters{{Effect::grayscale,1},{Effect::invert,1},{Effect::blur,0},
                {Effect::opacity,1},{Effect::sepia,1},{Effect::hue,90}},
            "Filter defaults, percentages and hue rotation");
    require(!bp::css::parse("rgb(calc(1px * 2) 2 3)"),"Image lengths leaked into color parsing");
    require(background_css::filters("none")==Filters{},"Explicit filter reset");
    for (auto invalid:{"blur(4)","brightness(-10%)","contrast(2 3)","calc(2)","saturate(1.5rad)",
                        "brightness(1) blur(3px) url(example)","blur(1px) blur(1px)","opacity(0.5)junk",
                        "contrast(calc(50% + 1))","hue-rotate(45)","hue-rotate(50%)","opacity(nan)",
                        "blur(calc(1px / 0))","saturate(1)drop-shadow(1px 2px)","grayscale(2px)",
                        "invert() invert() invert() invert() invert() invert() invert() invert() invert()"})
        require(!background_css::filters(invalid),"Invalid wallpaper filter accepted");
    const auto lone=quick_css::compile(base,":root{--background-image:url(https://art.example/a.png)}");
    require(lone.wallpaper && !lone.mapped && lone.panelCss.empty(),"Wallpaper-only theme");
    require(!quick_css::compile(base,std::string(sheet)+"body{background:none;--accent:#abc}").wallpaper,
            "Explicit none must suppress wallpaper");
    for (const auto* value:{"url(http://site.example/w.png)", "url(https://user@site.example/w.jpg)",
                            "url(https://site.example/w.jpg?a=1)", "url(https://site.example/w.svg)",
                            "url(https://site.example/w.css)", "url(https://localhost/w.jpg)", "url(file:///w.jpg)",
                            "url(https://127.0.0.1/w.png)", "url(//site.example/w.png)", "url(../w.png)",
                            "url(https://site.example/w.png),url(https://other.example/w.jpg)", "var(--background-image)"}) {
        require(!quick_css::compile(base,std::string(":root{--accent:#abc;--background-image:")+value+"}").wallpaper,
                "Unreviewable or unsupported wallpaper offered");
    }
    const auto framed=quick_css::compile(base,R"CSS(
        :root { --art:url("https://images.example/a.jpg"); --x:25%; --fit:contain; }
        body { background-size:cover; background:var(--art) var(--x) bottom / var(--fit) no-repeat fixed; }
    )CSS");
    const auto bounds=phoenix_wallpaper::place(framed.imageFrame,300,100,100,100);
    require(framed.wallpaper && framed.imageFrame.fit && framed.imageFrame.x==0.25 && framed.imageFrame.y==1 &&
            bounds.left==50 && bounds.width==100,"Shorthand URL, position, size or native projection");
    const auto later=quick_css::compile(base,R"CSS(
        body { background-position:top left !important; background:url("dark/art/blue sky.PNG") right bottom/contain;
               background-size:cover; }
    )CSS");
    require(later.localImage=="dark/art/blue sky.PNG" && !later.imageFrame.fit &&
            later.imageFrame.x==0 && later.imageFrame.y==0,"Shorthand priority and subsequent size override");
    const auto reset=quick_css::compile(base,R"CSS(
        :root { background-position:right; background-size:contain; background:url(art/sun.png); }
    )CSS");
    require(reset.localImage=="art/sun.png" && reset.imageFrame.centeredFill(),"Shorthand did not reset layout");
    const auto fill=quick_css::compile(base,"body{background:url(art/sky.jpg) right center/cover}");
    require(fill.hasImage() && !fill.imageFrame.fit && fill.imageFrame.x==1 && fill.imageFrame.y==0.5,
            "Explicit cover must use fill");
    const auto aligned=quick_css::compile(base,R"CSS(
        :root { --align: bottom; background-image:url(art/moon.png); background-position:var(--align); }
    )CSS");
    require(aligned.imageFrame.y==1 && aligned.imageFrame.x==0.5 && base.framing.centeredFill(),
            "One-axis keyword or preview changed existing framing");
    for (auto bad:{"url(x.png),url(y.jpg)","url(x.png) 200% 0/contain","url(x.png) left/cover/cover",
                   "url(x.png) repeat","url(x.png) top/unknown","url(x.png) url(y.jpg)"})
        require(!quick_css::compile(base,std::string("body{--accent:#ace;background:")+bad+"}").hasImage(),
                std::string("Invalid or unsupported shorthand was offered as a single picture ")+bad);
    std::puts("PASS native CSS background shorthand alignment size projection and reset");
    std::puts("PASS theme wallpaper cascade mode scopes priority URL boundaries and no implicit load");
}

void testRegisteredSwitches(const fs::path& root) {
    auto theme=preset(0);
    const std::string sheet=R"CSS(
        :root { container-name:app; --accent-color:#112233; }
        body { container-name:page; }
        @container app style(--option: bright) { body { --accent-color:#445566; } }
        @container page style(--option: bright) { .bright { top:4px; } }
        @container page style(--option: dim) { .dim { top:8px; } }
    )CSS";
    const std::string option=R"CSS(
        @property --option {
            syntax: 'dim | bright | other'; /* comments can contain } */
            inherits: false; example: "not;a{block}"; initial-value: bright
        }
    )CSS";
    const auto test=[&](const std::string& css,bool onRoot,bool onBody) {
        const auto projected=quick_css::compile(theme,sheet+css);
        require(projected.theme.colors[4]==(onRoot ? RGB(68,85,102) : RGB(17,34,51)) &&
                projected.panelCss.find(onBody ? ".bright{top:4px;}" : ".dim{top:8px;}")!=std::string::npos &&
                projected.panelCss.find(onBody ? ".dim{" : ".bright{")==std::string::npos,
                "Unexpected registered container value "+css);
        return projected.skipped;
    };
    test(option,true,true);
    test(option+":root { --option: dim; }",false,true);
    test(option+":root { --option: dim; } body { --option:inherit; }",false,false);
    test(option+"body { --option:var(--alias); } :root { --alias:dim; }",true,false);
    test(option+"body { --option:dim!important; --option:bright; }",true,false);
    test(option+"body { --option:DIM; }",true,true);
    test(option+"body { --option:unknown; }",true,true);
    test(option+"body { --option:var(--option); }",true,true);
    const std::string inherit=R"CSS(@property --option { syntax:"bright|dim"; inherits:TRUE; initial-value:dim; })CSS";
    test(option+inherit,false,false);
    test(inherit+":root{--option:bright;} body{--option:unset;}",true,true);
    test(inherit+":root{--option:bright;} body{--option:initial;}",true,false);
    test(inherit+":root{--value:bright;--option:var(--value);} body{--value:dim;}",true,true);
    test(inherit+":root{--option:bright;} body{--option:var(--missing);}",true,true);
    test(inherit+"@media (prefers-color-scheme:light){"+option+"}",false,false);
    test(option+"@container app style(--option: bright){"+inherit+"}",true,true);
    const auto baseline=test(inherit,false,false);
    for (const auto* invalid:{
        "syntax:'bright'; initial-value:bright", "syntax:'bright'; inherits:false",
        "syntax:'dim'; inherits:false; initial-value:bright",
        "syntax:'<color>'; inherits:false; initial-value:bright",
        "syntax:'bright | '; inherits:false; initial-value:bright",
        "syntax:'initial | bright'; inherits:false; initial-value:bright",
        "syntax:'bright'; inherits:maybe; initial-value:bright",
        "syntax:'bright'; inherits:false; initial-value:bright; :root { --accent-color:#bad; }"
    }) require(test(inherit+"@property --option{"+invalid+"}",false,false)>baseline,
               "Invalid registration displaced a valid one or was silently accepted");
    rejects([&]{quick_css::compile(theme,sheet+"@property --a{inherits:true;");},"Unclosed registration");
    std::string oversized;
    for (int i=0;i<=256;++i)
        oversized+="@property --p"+std::to_string(i)+"{syntax:'on';inherits:false;initial-value:on;}";
    rejects([&]{quick_css::compile(theme,sheet+oversized);},"Registration count budget");
    const auto path=root/L"switches.theme.css";
    write(path,sheet+option);
    theme.layers={{theme_library::imported(theme_source::read(path)),true}};
    theme.quickCss=inherit;
    require(quick_css::compileProfile(theme).theme.colors[4]==RGB(17,34,51),"Later Quick CSS registration ignored");
    theme.quickCss.clear();
    require(quick_css::compileProfile(theme).theme.colors[4]==RGB(68,85,102) && read(path)==sheet+option,
            "Clearing Quick CSS failed to recover the theme default or changed its bytes");
    std::puts("PASS native keyword registrations defaults inheritance layer order invalid input and query isolation");
}

void testCssCascade(const fs::path& root) {
    auto base=preset(0);
    const auto sheet=R"CSS(
        @container page style(--enabled: yes) {
            body, .theme-light:not(.custom) {
                --background-base-lowest: var(--deep);
                --background-base-lower: #223344;
                --chat-background-default: var(--main);
                --bg-surface-raised: #445566;
                --brand-500: var(--inherited);
                --border-subtle: rgba(10,20,30,0.25);
                --text-default: var(--copy);
                --text-muted: var(--secondary);
            }
            :root { --accent-color: #bad; }
        }
        :root {
            container-name: page;
            --deep: #112233; --main: #334455;
            --toggle: yes; --enabled: var(--toggle);
            --inherited: var(--local); --local: #556677;
        }
        body { --local: #f00; }
        :is(.theme-dark, .theme-light .theme-dark) { --copy: #667788; }
        .theme-dark { --copy: #010101; }
        .theme-light { --copy: #878787; }
        :is(.theme-darker, .theme-light .theme-darker) { --copy: #aabbcc; }
        :is(.theme-midnight, .theme-light .theme-midnight) { --copy: #ddeeff; }
        @media (prefers-color-scheme: dark) { :root { --secondary: #778899; } }
        @media (prefers-color-scheme: light) { :root { --secondary: #998877; } }
        .theme-dark .nested { --text-muted: #bad; }
        @container wrong style(--enabled: yes) { body { --accent-color: #bad; } }
        @supports (color: red) { body { --accent-color: #bad; } }
        .unsupported[data-test="};,"] { content: "}"; }
    )CSS";
    {
        const auto layer=desktop::compilePluginPalette(
            ":root{--bg-primary:#102030; --text-normal:#bbaacc; --neutral-69-hsl:120 100% 50%;"
            "--bg-tertiary:#4568;} .theme-light{--accent:#aabbcc;} .card{--bg-elevated:#123;}",
            PanelAppearance::dark);
        require(layer.valid() && layer.mask==0x46 && layer.rgb[1]==0x00ff00 &&
            layer.rgb[2]==0x102030 && layer.rgb[6]==0xbbaacc,"Global plugin style projection");
        StylePalette selected;
        selected.merge(layer,0x40);
        require(selected.mask==6 && !selected.rgb[6],"Plugin overrode a pinned color");
        const auto other=desktop::compilePluginPalette(":root{--bg-primary:#eadada;}",PanelAppearance::light);
        const StyleLayers split{layer,other};
        require(split.valid() && split.forMode(PanelAppearance::dark)==layer &&
            split.forMode(PanelAppearance::light)==other && !split.forMode(PanelAppearance::darker).mask,
            "Draft mode displaced the saved palette");
        auto prefs=split;
        prefs.rounding=RelativeRounding::down;
        require(prefs.valid() && prefs!=split && prefs.forMode(PanelAppearance::dark)==layer,
            "A relative time change altered the CSS palette");
        auto invalidTime=PanelAppearance{};
        prefs.rounding=invalidTime.rounding=static_cast<RelativeRounding>(255);
        require(!prefs.valid() && !invalidTime.valid(),"Invalid relative time operation accepted");
        auto invalidMode=PanelAppearance{};
        invalidMode.appliedMode=static_cast<PanelAppearance::Mode>(PanelAppearance::names.size());
        require(!invalidMode.valid(),"Invalid saved CSS mode accepted");
        selected.merge(other);
        require(selected.rgb[2]==0x102030,"Plugin crossed appearance modes");
        auto invalid=layer;
        invalid.rgb[2]=0xffaabbcc;
        selected.merge(invalid);
        require(!invalid.valid() && selected.rgb[2]==0x102030,"Invalid channel color accepted");
        PanelAppearance baseColors;
        baseColors.hasColors=1;
        baseColors.custom=baseColors.overrides=4;
        baseColors.colors[2]=0x010203;
        const auto result=selected.overlay(baseColors);
        require(result.colors[1]==0x00ff00 && result.colors[2]==0x010203 && !baseColors.colors[1],
            "A worker palette corrupted the base or reserved colors");
        require(!desktop::compilePluginPalette(":root{--bg-primary:var(--missing)}",PanelAppearance::dark).mask &&
            !desktop::compilePluginPalette(std::string(65537,'x'),PanelAppearance::dark).mask &&
            !desktop::compilePluginPalette(".chat_ab1234{background:#445566}",PanelAppearance::dark).mask,
            "Plugin styles must be bounded explicit root tokens");
    }
    {
        auto neutralBase=base;
        // Different surface roles intentionally share a ramp entry in
        // light and midnight modes. A direct semantic color still wins.
        const auto tokens=R"CSS(
            :root {
                --light:40%;
                --neutral-69-hsl:120 100% calc(var(--light) + 10%);
                --neutral-73:#074412; --neutral-66:#112233;
                --neutral-2-hsl:240 100% 50%;
                --neutral-100:#131313; --neutral-86:#993366;
                --background-base-low:#102030;
            }
        )CSS";
        for (const auto& [mode,expectedSidebar]:std::array<std::pair<const wchar_t*,COLORREF>,4>{{
                {L"dark",RGB(0,255,0)}, {L"light",RGB(0,0,255)},
                {L"darker",RGB(153,51,102)}, {L"midnight",RGB(19,19,19)}
            }}) {
            neutralBase.cssMode=mode;
            const auto projected=quick_css::compile(neutralBase,tokens,quick_css::Target::paletteOnly);
            require(projected.theme.colors[1]==expectedSidebar && projected.theme.colors[2]==RGB(16,32,48) &&
                (projected.mappedColors&6u)==6u && !(projected.mappedColors&0xf0u),
                "Neutral design tokens lost their semantic surface or priority");
        }
        const auto& sheetText=css::neutral::stylesheet();
        require(sheetText.size()<4096,"Unbounded built-in theme stylesheet");
        for (const auto& mode:css::neutral::modes) {
            neutralBase.cssMode=mode.id;
            const auto sheetTokens=quick_css::compile(neutralBase,sheetText,quick_css::Target::paletteOnly);
            require(sheetTokens.mappedColors==0xcfu,"Host sheet does not define every neutral surface");
        }
    }
    const auto computed=quick_css::compile(base,sheet);
    const std::array<COLORREF,8> expected={RGB(17,34,51),RGB(34,51,68),RGB(51,68,85),RGB(68,85,102),
        RGB(85,102,119),RGB(10,20,30),RGB(102,119,136),RGB(119,136,153)};
    require(computed.mapped==8 && !computed.translucent && computed.alpha[5]==64 && computed.theme.colors==expected &&
        quick_css::compile(base,sheet,quick_css::Target::paletteOnly).theme.colors==expected,
        "Named style query, inheritance, selector specificity or transparent role");
    const auto off=quick_css::compile(base,std::string(sheet)+":root {--toggle: no; --accent: #123;}");
    require(off.mapped==1 && off.theme.colors[4]==RGB(17,34,51) && off.theme.colors[0]==base.colors[0],
            "Inactive query changed the palette");
    for (const auto& [mode,ink]:std::array<std::pair<const wchar_t*,int>,3>{{{L"light",135},{L"darker",170},{L"midnight",221}}}) {
        auto variant=base;
        variant.cssMode=mode;
        const auto result=quick_css::compile(variant,sheet);
        require(GetRValue(result.theme.colors[6])==ink && GetRValue(result.theme.colors[7])==(ink==135?153:119) &&
                parseTheme(serializeTheme(variant)).cssMode==mode,"Wrong CSS mode or preference persistence");
    }
    const auto priority=quick_css::compile(base,R"CSS(
        :where(.theme-dark) { --accent: #fff; }
        :root { --accent: #abc ! important; --main-color: #010101; }
        html.theme-dark { --accent: #bad; }
        body { --text-default: #123; --text-default: #234; }
        html { --text-default: #bad !important; }
        @media print { :root { --accent: #bad !important; } }
    )CSS");
    require(priority.theme.colors[4]==RGB(170,187,204) && priority.theme.colors[6]==RGB(34,51,68),
            "Specificity, inheritance, source order and importance");
    rejects([&]{auto invalid=base; invalid.cssMode=L"unknown"; serializeTheme(invalid);},"Invalid mode");
    for (const auto* bad : {"@media (prefers-color-scheme: light) { body{ --accent:#bad; }",
            "body{--accent:var(--missing] }",":root{--accent:#abc;} .item[ {color:red}"})
        rejects([&]{quick_css::compile(base,bad);},"Unbalanced CSS components");

    const auto dir=root/L"cascade";
    fs::create_directory(dir);
    Model model(dir);
    base.quickCss=sheet;
    model.save(base);
    const auto parsed=phoenix_theme::ParseThemeCss(read(dir/L".local/native/themes/betterphoenix.theme.css"));
    const std::array stops={parsed.bg_tertiary,parsed.bg_secondary,parsed.bg_primary,parsed.bg_elevated,
                            parsed.accent,parsed.ui_border,parsed.text_normal,parsed.text_muted};
    for (size_t i=0;i<stops.size();++i) {
        float r{},g{},b{};
        phoenix_theme::HslaToRgb(stops[i].color,r,g,b);
        require(stops[i].set && RGB(std::lround(r*255),std::lround(g*255),std::lround(b*255))==expected[i],
                "Saved palette differs at the renderer boundary");
    }
    require(model.load().useQuickCss,"Existing profiles must use Quick CSS");
    auto paused=base;
    paused.useQuickCss=false;
    paused.quickCss=":root{--accent:"; // Incomplete drafts may be stored while paused.
    model.save(paused);
    const auto stored=model.load();
    require(!stored.useQuickCss && stored.quickCss==paused.quickCss &&
            quick_css::compileProfile(stored).theme.colors==paused.colors,"Paused CSS changed the palette or source");
    auto active=stored;
    active.useQuickCss=true;
    rejects([&]{model.save(active);},"Re-enabling invalid CSS must fail");
    require(!model.load().useQuickCss && model.load().quickCss==paused.quickCss,"Failed CSS activation replaced the profile");
    active.quickCss=sheet;
    model.save(active);
    require(model.load().useQuickCss && model.load().quickCss==sheet,"CSS switch did not survive save");
    std::puts("PASS pause Quick CSS preserve invalid drafts failed activation and resume");
    std::puts("PASS native CSS cascade theme modes container inheritance alpha and renderer colors");
}

void testPaletteAlpha(const fs::path& root) {
    namespace engine=phoenix_theme;
    using Role=engine::QuadRole;
    const auto dir=root/L"palette-alpha";
    fs::create_directory(dir);
    Model model(dir);
    auto base=preset(0);
    base.colors[2]=RGB(0,0,0);
    base.panelOpacity=0.40;
    base.quickCss=R"CSS(
        :root {
            --back: 40 80 120;
            --bg-tertiary: transparent;
            --bg-secondary: rgb(var(--back) / 25%);
            --bg-primary: #ffffff80;
            --bg-elevated: color-mix(in srgb, #06090c 30%, transparent);
            --ui-border-color: #0a141e40;
        }
    )CSS";
    const auto solid=quick_css::compile(base,base.quickCss);
    require(solid.mapped==5 && solid.blended==4 && solid.alpha[2]==255 &&
            solid.theme.colors[0]==base.colors[0] && solid.theme.colors[2]==RGB(128,128,128) &&
            solid.alpha[5]==64, "Translucent panels must blend against the original palette without a wallpaper");
    model.save(base);
    const auto saved=dir/L".local/native/themes/betterphoenix.theme.css";
    require(read(saved).find("--bg-primary: #808080;")!=std::string::npos, "Blended solid palette did not reach the renderer");
    const auto image=dir/L"background.png";
    makeImage(image,5,3);
    base.wallpaperAsset=model.importImage(image).assetPath;
    model.save(base);
    const auto original=model.load();
    require(original.colors==base.colors && original.quickCss==base.quickCss, "Saving mutated the original CSS or base palette");
    const auto exported=model.exportTheme(original)/L"themes/betterphoenix.theme.css";
    const auto matchesAlpha=[](float a,float b){return std::abs(a-b)<0.0021f;};
    for (const auto& path:{saved,exported}) {
        const auto sheet=engine::ParseThemeCss(read(path));
        const auto check=[&](Role role,float sourceAlpha, bool wallpaper=true, bool large=true) {
            auto sample=engine::RgbToHsla(0.27f,0.27f,0.27f,sourceAlpha);
            engine::RemapQuadColor(sheet,sample,large,false,wallpaper,false,role);
            return sample.a;
        };
        require(matchesAlpha(check(Role::FullWindowRoot,1),0) && matchesAlpha(check(Role::ServerRail,1),0) &&
                matchesAlpha(check(Role::Sidebar,1),64/255.f) && matchesAlpha(check(Role::MainPane,1),0.4f) &&
                matchesAlpha(check(Role::Default,1),0.30f), "Native role alpha, transparent backdrop or panel cap");
        require(matchesAlpha(check(Role::Sidebar,0.1f),0.1f) && matchesAlpha(check(Role::MainPane,1,false),1) &&
                matchesAlpha(check(Role::Default,1,true,false),1), "Alpha leaked to smaller controls, increased source alpha or erased the fallback");
        auto border=engine::RgbToHsla(0.3f,0.3f,0.3f,1);
        engine::RemapBorderColor(sheet,border);
        require(matchesAlpha(border.a,64/255.f), "Border alpha dropped at the native draw boundary");
        border=engine::RgbToHsla(0.3f,0.3f,0.3f,0.1f);
        engine::RemapBorderColor(sheet,border);
        require(matchesAlpha(border.a,0.1f), "Native border became more opaque");
    }
    base.quickCss=R"CSS(
        :root { --root:#00f; --input:var(--root); --half:50%; --tone:#135; }
        body { --root:#0f0; --page:var(--root); }
        #app-mount .guilds_aBc1-2 { background: var(--input) }
        .guilds_aBc1-2 { background:#fff }
        .theme-light .guilds_aBc1-2 { background:#eee !important }
        .sidebar__7f901 { --root:#fff; --tint:var(--page); background-color:rgb(from var(--tint) r g b / 25%) }
        .sidebar__7f901:hover { background: #ff0 }
        .chat-21aZpq { background:#ff000080; }
        [class^="chatContent_"] { background:hsl(from #00f h s l/calc(var(--half) * 1)) }
        #app-mount .popout_i58_M3 { background-color:#ccc; }
        .popout_i58_M3 { background:var(--tone) !important }
    )CSS";
    base.cssMode=L"dark";
    for (const auto target : {quick_css::Target::desktop,quick_css::Target::paletteOnly,quick_css::Target::linkedPreview}) {
        auto palette=quick_css::compile(base,base.quickCss,target);
        require(palette.mapped==4 && palette.nativeColor(0).hex()=="#0000ff" &&
            palette.nativeColor(1).hex()=="#00ff0040" && palette.nativeColor(2).hex()=="#5500aac0" &&
            palette.nativeColor(3).hex()=="#113355", "CSS module scopes, inheritance or two-layer chat alpha");
    }
    model.save(base);
    require(model.load().quickCss==base.quickCss && model.load().colors==base.colors,
        "Surface projection changed the original stylesheet or editable colors");
    const auto written=read(saved);
    require(written.find("--bg-secondary: #00ff0040;")!=written.npos &&
        written.find("--bg-primary: #5500aac0;")!=written.npos,"Missing projected native role colors");
    const auto projected=engine::ParseThemeCss(written);
    auto sample=engine::RgbToHsla(.28f,.28f,.28f,1);
    engine::RemapQuadColor(projected,sample,true,false,true,false,Role::Sidebar);
    require(matchesAlpha(sample.a,64/255.f),"Projected sidebar opacity missed the native role");
    base.cssMode=L"light";
    require(quick_css::compile(base,base.quickCss).nativeColor(0).hex()=="#eeeeee","Projected mode cascade");
    base.cssMode=L"dark";
    const auto list=quick_css::compile(base,R"CSS(
        [data-list-id="guildsnav"] { background-color:#777 }
        [data-list-id='channels'] { background:rgb(255 255 255 / .5) }
        [data-list-id=chat-messages] { background:none }
        [class*=" popover_"] { background-color:var(--c,#fff) }
    )CSS");
    require(list.mapped==4 && list.nativeColor(0).hex()=="#777777" &&
        list.nativeColor(1).hex()=="#ffffff80" && list.alpha[2]==0 &&
        list.nativeColor(3).hex()=="#ffffff","Discord list and class-prefix selectors");
    const auto slot=quick_css::compile(base,R"CSS(
        :root { --panel-fill:rgb(17 34 51 / 40%); }
        #app-mount .panels__12af34 { background-color:var(--panel-fill) }
        .panels__12af34 { background: red }
        .panels__12af34:hover { background: lime !important }
    )CSS");
    require(!slot.mapped && slot.panelCss.find("--bp-account-surface:#11223366")!=std::string::npos,
        "account panel projection respects specificity and stays separate from sidebar color");
    const auto layout=quick_css::compile(base,R"CSS(
        .visual-refresh .sidebar_Ab12Cx { background:#536 }
        .popout_ab1234 { background:#321 }
        .visual-refresh .popout_1234ab { background:#897 }
        .chat_ab1234 { background:#234 }
        .visual-refresh .chat_ab1234 { background:#345 }
        .platform-win .guilds_Ab12Cx { background:#111 }
        .platform-win .guilds_Ab19Df { background:#222 }
    )CSS");
    require(layout.mapped==3 && layout.nativeColor(1).hex()=="#553366" &&
        layout.nativeColor(2).hex()=="#334455" && layout.nativeColor(3).hex()=="#332211",
        "Layout variants must cascade within each module and preserve the general role across modules");
    const auto different=quick_css::compile(base,R"CSS(
        .panels_Ab12Cx { background:#123; } .panels_Ab19Df { background:#321; }
    )CSS");
    require(!different.mapped && different.panelCss.find("--bp-account-surface:")==std::string::npos,
        "ambiguous account backgrounds keep the inherited panel style");
    const auto named=quick_css::compile(base,R"CSS(
        :root { --sidebar:#def; --bg-primary:#acde; }
        .sidebar_CdYrP7, .chatContent_08v4z5 { background:#777 !important }
        #channels { background:#fff }
    )CSS");
    require(named.mapped==2 && named.nativeColor(1).hex()=="#ddeeff" && named.nativeColor(2).hex()=="#aaccddee",
            "A projected alias replaced explicit palette tokens");
    const auto ambiguous=quick_css::compile(base,R"CSS(
        :root { --accent:#123; }
        .card { background:red } .guilds_xx22yy .icon_p2f3w0 { background: #000 }
        .popover_645c12 { background:#eee } .popout_fbe33c { background:#aaa }
        .chat_preview { background:#111 } .guilds_custom { background:#888 }
        .chat-preview { background:#333 } .plugin .chatContent_q12_sa { background:#eee }
        .chat_abc123:hover { background:#abc } .sidebar { background:#eee }
        .sidebar_af1234::before { background:#ddd }
        [class*="sidebar_"] .link { background:#123 }
        #channels { background:linear-gradient(#0ff,#ff0) }
    )CSS");
    require(ambiguous.mapped==1 && ambiguous.skipped && ambiguous.nativeColor(4).hex()=="#112233",
        "Unrelated, ambiguous or conditional CSS escaped its scope");
    const auto nestedRoles=quick_css::compile(base,R"CSS(
        :is(.theme-dark, .theme-light) #app-mount :is(.chat_12aabc, .sidebar_34ecef) { background:#f00 }
        .chat_12aabc .chatContent_23bcde { background:rgba(0,0,255,0.5) }
        .chatContent_23bcde > .messagesWrapper_c23e12 { background:#00ff0080 }
        .sidebar_34ecef>[class^="sidebarList_"] { background:#00f }
        :where([class^="sidebarList_"]) { background:#aaa }
        #app-mount :is(.guilds_ac54ff,.popout_bcd123) { background:#060 }
        .guilds_ac54ff { background:#fff }
    )CSS");
    require(nestedRoles.mapped==4 && nestedRoles.nativeColor(0).hex()=="#006600" &&
        nestedRoles.nativeColor(1).hex()=="#0000ff" && nestedRoles.nativeColor(2).hex()=="#3f8040" &&
        nestedRoles.nativeColor(3).hex()=="#006600",
        "Nested list surfaces, selector lists or layered alpha failed");
    const auto contexts=quick_css::compile(base,R"CSS(
        :where(.sidebar_34ecef) { background:#eee }
        .sidebar_34ecef { background:#123 }
        :where(.sidebar_34ecef) { background:#fff }
        .chatContent_23bcde .badge_c23e12 { background:#acf }
        .card_34ecef .messagesWrapper_c23e12 { background:#fff }
        .guilds_34ecef .sidebarList_c23e12 { background:#777 }
        .chat_12aabc > .messagesWrapper_c23e12 { background:#eee }
        .chat_12aabc + .messagesWrapper_c23e12 { background:#fff }
        .theme-light .chatContent_23bcde > .messagesWrapper_c23e12 { background:#aaa }
        :is(.guilds_12aabc, .card_unknown:hover) { background:#eee }
    )CSS");
    require(contexts.mapped==1 && contexts.nativeColor(1).hex()=="#112233",
        "Specificity or unrelated descendants escaped the original theme");
    std::puts("PASS native nested chat and sidebar surfaces, selector lists, cascade and scoped exclusions");
    std::puts("PASS native CSS surface selectors role cascade clip nesting inheritance ambiguity and wallpaper export");
    base.quickCss.clear();
    model.save(base);
    const auto cleared=engine::ParseThemeCss(read(saved));
    require(matchesAlpha(cleared.bg_secondary.color.a,1) && matchesAlpha(cleared.ui_border.color.a,1),
            "Clearing CSS retained a stale border or surface opacity");
    std::puts("PASS native CSS alpha surfaces borders slider solid fallback export and reset");
}

void testRadialGradients() {
    using bp::css::gradient;
    const auto measure=[](const std::string& head) {
        const auto g=gradient("Radial-Gradient("+head+"red,blue)");
        require(g && g->radial,"Missing radial gradient");
        return g->radial->geometry(200,100);
    };
    const auto box=measure("");
    require(box.cx==100 && box.cy==50 && std::abs(box.fraction(0,0)-1)<1e-8 &&
        std::abs(box.fraction(200,100)-1)<1e-8 && box.fraction(100,50)==0,
        "Default ellipse must reach the farthest corner");
    const auto circle=measure("circle closest-side at 20% 10%,");
    require(circle.rx==10 && circle.ry==10 && circle.fraction(46,18)==1,
        "Circle must use pixel distance to nearest side");
    const auto ellipse=measure("ellipse farthest-side at 40px bottom,");
    require(ellipse.cx==40 && ellipse.cy==100 && ellipse.rx==160 && ellipse.ry==100,
        "Ellipse side distances are independent");
    const auto flipped=measure("closest-corner circle at top right,");
    require(flipped.cx==200 && flipped.cy==0 && flipped.fraction(199,0)>1,
        "Reversed position or zero-radius circle");
    const auto explicitSize=measure("25% 40px ellipse at -5% center,");
    require(explicitSize.cx==-10 && explicitSize.cy==50 && explicitSize.rx==50 &&
        explicitSize.ry==40 && explicitSize.fraction(20,82)==1,"Mixed ellipse lengths");
    const auto radius=measure("5px at left,");
    require(radius.cx==0 && radius.cy==50 && radius.rx==5 && radius.ry==5,"Implicit circle");
    const auto thin=measure("ellipse 0 4px,");
    require(thin.fraction(100,0)<.001 && thin.fraction(101,50)>1,"Degenerate ellipse");
    for (const auto* bad:{"circle 10%","ellipse 20px","-2px","circle 5px 8px","ellipse 2% -5%",
        "20% ellipse 20%","circle ellipse","closest-corner farthest-side","circle at","at left right",
        "at top 10%","at center top right","at 1e200% 0","at 3 4","at 10deg","at calc(10px) center",
        "far-side","at left at right","at 50px 20px extra","1em","25%","5px closest-corner"}) {
        require(!gradient(std::string("radial-gradient(")+bad+",red,blue)"),"Invalid radial geometry accepted");
    }
    const auto rules=quick_css::compile(preset(1),R"CSS(
        :root { --ink:#423020; --origin:circle at top left; }
        body { background:radial-gradient(var(--origin),var(--ink),transparent); }
        .panel { background-image:radial-gradient(ellipse at center,var(--ink),blue); }
    )CSS");
    require(rules.hasImage() && rules.gradient.find("circle at top left")!=std::string::npos &&
        rules.gradient.find("#423020")!=std::string::npos && !rules.wallpaper &&
        rules.panelCss.find("radial-gradient(ellipse at center,var(--ink),blue)")!=std::string::npos,
        "Local gradient and scoped panel variables");
    const std::string layered="body{background-image:radial-gradient(red,blue),url(a.png)}";
    rejects([&]{ quick_css::compile(preset(1),layered); },"Layered gradient accepted on its own");
    const auto mixed=quick_css::compile(preset(1),":root{--accent:#123}"+layered);
    require(mixed.mapped && !mixed.hasImage(),"Multiple layers must not silently select one image");
    std::puts("PASS radial gradient geometry, radii, extent, positions, CSS variables and invalid inputs");
}

void testGradients() {
    testRadialGradients();
    using bp::css::gradient;
    const auto g=gradient("linear-gradient(to right, #000 -50%, rgb(255 0 0), #fff 150%)");
    require(g && g->count==3 && g->stops[1].at==.5 && g->sample(.5).hex()=="#ff0000" &&
        g->sample(0).hex()=="#800000" && g->sample(1).hex()=="#ff8080" &&
        g->vector(200,50)==std::array<double,2>{200,0},"Horizontal CSS gradient or stop fixup");
    const auto corner=gradient("LINEAR-GRADIENT(to Top RIGHT, red, blue)");
    require(corner && corner->corner && corner->vector(80,40)==std::array<double,2>{32,-64},
        "Corner gradient on a non-square box");
    const auto vertical=gradient("linear-gradient(#fe0011 0% 30%, #ff0 20%, transparent)");
    require(vertical && vertical->count==4 && vertical->stops[2].at==.3 &&
        vertical->sample(.299).hex()=="#fe0011" && vertical->sample(.3).hex()=="#ffff00" &&
        vertical->sample(.65).hex()=="#ffff0080" && vertical->vector(80,40)==std::array<double,2>{0,40},
        "Premultiplied alpha, reversed or paired stop positions");
    for (const auto direction : {"90deg","100grad","0.25turn","1.5707963267948966rad","-270deg"}) {
        const auto fill=gradient(std::string("linear-gradient(")+direction+", hsl(0,100%,50%), color-mix(in srgb, blue, blue))");
        require(fill && std::abs(fill->x-1)<.0001 && std::abs(fill->y)<.0001 &&
            fill->sample(.5).hex()=="#800080","CSS angle or nested color arguments");
    }
    for (const auto bad : {"linear-gradient(to left right,red,blue)","linear-gradient(1,red,blue)",
        "linear-gradient(30%,red,blue)","linear-gradient(red)","linear-gradient(red 10% 20%)",
        "linear-gradient(red, blue,)","linear-gradient(red,blue),url(a)","linear-gradient(0,red,blue 12px)",
        "linear-gradient(red 0% 1% 2%,blue)","linear-gradient(url(x),blue)","linear-gradient(red,0%,blue)",
        "linear-gradient(red, blue 1e999%)","linear-gradient(rgb(0 0 0)25%,blue)","linear-gradient(red,rgb(0,0,0)",
        "linear-gradient(red,red,red,red,red,red,red,red,red,red,red,red,red,red,red,blue,red)"}) {
        require(!gradient(bad),"Invalid gradient accepted");
    }
    const Theme base=preset(1);
    auto wallpaper=quick_css::compile(base,R"CSS(
        :root { --ink:#004080; --background-image:linear-gradient(to bottom, var(--ink), blue) }
        body { background:linear-gradient(to right, var(--ink), transparent); }
    )CSS");
    require(wallpaper.hasImage() && wallpaper.gradient.find("to right")!=std::string::npos &&
        wallpaper.gradient.find("#004080")!=std::string::npos && !wallpaper.wallpaper &&
        wallpaper.localImage.empty() && wallpaper.theme.wallpaperAsset.empty(),
        "Resolved body gradient must override the variable and require explicit import");
    wallpaper=quick_css::compile(base,":root{--background-image:linear-gradient(red, blue)}");
    require(wallpaper.hasImage() && !wallpaper.gradient.empty(),"Variable gradient is missing");
    wallpaper=quick_css::compile(base,R"CSS(
        :root{--accent:#123} body{background-image:linear-gradient(red,blue),url(b.png)}
        .card{background-image:linear-gradient(yellow,green)}
    )CSS");
    require(!wallpaper.hasImage(),"Promoted a layered or panel background to wallpaper");
    const auto shared=R"CSS(
        :root { --a: 32, 42, 52; --b: #6496c8; --angle: 0.25turn;
                --fill:linear-gradient(var(--angle),rgb(var(--a)),var(--b)) }
        #app-mount .lookFilled-Xy123a.colorBrand-w56D4X { background: var(--fill); }
        .colorBrand_a45bb6.lookFilled_c0f0a0:hover { background: red; }
        .test { background-image:linear-gradient(to left,var(--b),blue 80%); }
    )CSS";
    using theme_report::inspect;
    using theme_report::Destination;
    auto edited=base;
    edited.quickCss=shared;
    {
        using namespace panel_inspection;
        auto inspected=base;
        inspected.quickCss=R"CSS(:root { container-name: p; --mode:on; }
.before, :is(.test,.other) {
   color: #234;
   background-color: #123;
}
@container p style(--mode: off) { .disabled { opacity:.7; } }
@container p style(--mode: on) { .chosen { color:#f53; } }
.panel { height:33px;
  & > button { color:#777; }
  width:60px;
})CSS";
        auto view=inspect(inspected);
        const auto compiled=quick_css::compileProfile(inspected,quick_css::Target::linkedPreview);
        require(view.selectorCount==6 && view.selectors.size()==6 && view.sheet==revision(compiled.panelCss) &&
            view.selectors[0].line==3 && view.selectors[0].detail.find(L"color, background-color")!=std::wstring::npos &&
            view.selectors[1].name==L":is(.test,.other)" && view.selectors[2].name==L".chosen" && view.selectors[2].line==7 &&
            view.selectors[4].name==L".panel > button" && view.selectors[4].line==9 && view.selectors[5].line==10 &&
            view.selectors[4].destination==Destination::css,
            "Report source order, nested rule or condition changed");
        Snapshot result{};
        result.state=Snapshot::ready;
        result.size=view.selectorCount;
        result.sheet=view.sheet;
        result.matches[2]=1;
        result.matches[4]=3;
        Mailbox inbox{};
        require(inbox.request(11) && !inbox.request(12),"Concurrent inspection replaced a pending request");
        inbox.respond([&]{return result;});
        Snapshot reply{};
        require(!inbox.take(12,reply) && inbox.take(11,reply) && !inbox.take(11,reply),"Stale or repeated reply");
        Query request;
        request.sheet=view.sheet;
        request.size=view.selectorCount;
        request.matches.resize(request.size);
        require(request.include(reply) && request.include(reply) && request.panels==2 && request.matches[4]==6,
            "Counts from simultaneous panels should add");
        ++reply.sheet;
        require(!request.include(reply),"Stale stylesheet accepted");
        reply=result;
        reply.matches[5]=2049;
        require(!request.include(reply) && request.matches[4]==6 && request.panels==2,"Malformed reply corrupted earlier counts");
        reply=result;
        reply.size=maxPanelSelectors+1;
        require(!request.include(reply),"Invalid result size");
        const auto row=view.panelRow;
        view.finish(request);
        require(view.rows[row+1].line==7 && view.rows[row+1].value==L"2 matches" &&
            view.rows[row+2].line==9 && view.rows[row+2].value==L"6 matches" &&
            view.rows[row+3].value==L"No match" && view.rows[row+3].line==3,
            "Matches should keep their original lines and distinguish zero from unavailable");
        auto offline=inspect(inspected);
        offline.finish({});
        require(offline.rows[row+1].value==L"No open panel","Missing worker reported zero matches");
        inspected.quickCss.clear();
        for (unsigned n=0;n<maxPanelSelectors;++n)
            inspected.quickCss+=".item-"+std::to_string(n)+"{color:#abc;}\n";
        auto many=inspect(inspected);
        require(many.selectors.size()==maxPanelSelectors,"Full selector budget was truncated");
        request.sheet=many.sheet;
        request.size=many.selectorCount;
        request.matches.assign(request.size,0);
        request.matches.back()=1;
        const auto previous=many.rows.size();
        many.finish(request);
        require(many.rows.size()==previous+48 && many.rows[many.panelRow+1].line==maxPanelSelectors &&
            many.rows[many.panelRow+1].value==L"1 match","A late match should remain visible in a long sheet");
        std::puts("PASS live selector report source lines groups conditions bounds stale replies and large sheets");
    }
    const auto gradientReport=inspect(edited);
    const auto& accent=gradientReport.rows.at(4);
    require(gradientReport.initial==4 && accent.destination==Destination::css &&
            accent.value==L"#42607e  ·  midpoint" && accent.line==4 && !accent.sheet &&
            accent.detail.find(L"lookFilled-Xy123a")!=std::wstring::npos &&
            accent.detail.find(L"background")!=std::wstring::npos &&
            gradientReport.rows.at(0).destination==Destination::appearance,
            "Report lost the gradient approximation, selector, source or default palette");
    edited.quickCss.clear();
    for (int i=0;i<60;++i) edited.quickCss+=".example:unsupported {color:red;}\r\n";
    edited.quickCss+=":root { --accent: #145; }";
    const auto skipped=inspect(edited);
    require(std::count_if(skipped.rows.begin(),skipped.rows.end(),[](const auto& row){return row.name==L"Skipped";})
            ==quick_css::Trace::issueLimit,"Skipped details should be bounded independently of mapped styles");
    require(skipped.rows.back().destination==Destination::css,"Skipped selector has no editor destination");
    require(skipped.rows.back().line==quick_css::Trace::issueLimit,"Skipped selector points at the wrong line");
    require(skipped.summary.find(L"60 skipped")!=std::wstring::npos,
            "Report should count skipped details separately from the total");
    edited.quickCss="/* 雪 */\r\n:root {\r\n  --accent: #abc;";
    const auto broken=inspect(edited);
    require(broken.rows.size()==1 && broken.rows.front().name==L"CSS error" &&
            broken.rows.front().destination==Destination::css && broken.rows.front().line==2,
            "An unfinished block should point to the source without claiming usable colors");
    edited.quickCss="/* one */\r\n/* two */\r\n:root [)";
    const auto malformed=inspect(edited);
    require(malformed.rows.at(0).destination==Destination::css && malformed.rows[0].line==3,
            "A broken first selector should still open the right line");
    edited.quickCss=":root {\r\n  --accent: not-a-color;\r\n}";
    const auto invalid=inspect(edited);
    require(invalid.rows.at(0).destination==Destination::css && invalid.rows[0].line==2,
            "Invalid resolved color should point to its declaration");
    const std::wstring sample=L"/* 雪 */\r\nsecond\rthird\fend";
    const auto [start,end]=theme_report::selection(sample,3);
    require(sample.substr(start,end-start)==L"third" && theme_report::selection(sample,4).second==sample.size(),
            "Editor offsets must match CSS CRLF, CR and form feed line breaks");
    for (const auto target : {quick_css::Target::desktop,quick_css::Target::paletteOnly,quick_css::Target::linkedPreview}) {
        const auto result=quick_css::compile(base,shared,target);
        require(result.mapped==1 && result.sampledAccent && result.nativeColor(4).hex()=="#42607e",
            "Projected button gradient did not preserve custom property or direction");
        if (target!=quick_css::Target::paletteOnly) {
            require(result.panelCss.find("--control-primary-background-default:linear-gradient(")!=std::string::npos &&
                result.panelCss.find("background-image:linear-gradient(to left,var(--b),blue 80%)")!=std::string::npos,
                "Lost gradient in shared panel style");
        }
    }
    const auto explicitAccent=quick_css::compile(base,std::string(shared)+":root{--accent:rebeccapurple}");
    require(!explicitAccent.sampledAccent && explicitAccent.nativeColor(4).hex()=="#663399",
        "Button projection replaced an explicit accent");
    const auto both=quick_css::compile(base,std::string(shared)+R"CSS(
        .colorBrand_a45bb6.lookFilled_c0f0a0 { background:#123 }
    )CSS");
    require(!both.sampledAccent && !both.mapped,"Conflicting button rules became a global accent");
    const auto isolated=quick_css::compile(base,R"CSS(
        :root { --text-normal:#123; }
        .lookFilled-style.colorBrand-aa0123 { background:red }
        .lookFilled_abc123 { background:red }
        .plugin .lookFilled_abc123.colorBrand_abc123 { background:red }
        .colorBrand_a45bb6.lookFilled_c0f0a0 { background:linear-gradient(white, transparent) }
        .plugin {color:linear-gradient(red,blue);background-color:linear-gradient(red,blue);background-image:url(x);}
    )CSS");
    require(isolated.mapped==1 && !isolated.sampledAccent && isolated.panelCss.find("url(")==std::string::npos &&
        isolated.panelCss.find("linear-gradient(red,blue)")==std::string::npos,"Invalid, translucent or unrelated accent");
    std::puts("PASS native linear gradients stops alpha direction scope precedence and shorthand");
}

void testQuickCss(const fs::path& root) {
    const auto dir = root / L"quick-css";
    fs::create_directory(dir);
    Model model(dir);
    Theme base = preset(1);
    for (const auto* v:{"center","top","30%","-6px","right center","bottom left","12px 30%","-8px bottom",
        "bottom 2px right 20%","left 1rem top 15%"}) {
        const std::string style=std::string("object-fit:cover;object-position:")+v+";";
        const auto images=quick_css::compile(base,".profile img{"+style+"}");
        require(!images.skipped && images.panelCss.find(style)!=std::string::npos,
            "Missing image sizing or position from Quick CSS");
    }
    for (const auto* v:{"top 4px","1px left","right left","left 5px top","center 30% center 0","1e10px"})
        rejects([&]{ quick_css::compile(base,".profile img{object-position:"+std::string(v)+"}"); },
            "Invalid object position reached the worker");
    const auto panels=quick_css::compile(base,R"CSS(
        .controls { display:flex; flex-wrap:wrap; justify-content:space-between; gap:6px 10px; }
        .action { flex:1 1 0; align-self:flex-end; min-width:56px; padding-inline:4px 6px }
        .gallery { display:grid; grid-template-columns:repeat(3, minmax(0, 1fr)); row-gap:10px }
    )CSS");
    require(!panels.skipped && !panels.mapped && panels.panelSelectors==3 &&
        panels.panelCss.find("flex:1 1 0;")!=std::string::npos &&
        panels.panelCss.find("grid-template-columns:repeat(3, minmax(0, 1fr));")!=std::string::npos,
        "Valid panel layout declarations were dropped");
    const auto tiles=quick_css::compile(base,
        ".art{background-image:url(\"data:image/png;base64,AA==\");background-size:40px auto;"
        "background-position:bottom right;background-repeat:repeat-x}"
        ".icons{background-size:cover;background-repeat:no-repeat repeat;background-position:50% 25%}");
    require(!tiles.skipped && tiles.panelSelectors==2 &&
        tiles.panelCss.find("url(\"data:image/png;base64,AA==\")")!=std::string::npos &&
        tiles.panelCss.find("background-size:40px auto;")!=std::string::npos &&
        tiles.panelCss.find("background-repeat:no-repeat repeat;")!=std::string::npos,
        "Embedded background size, position and repeat did not reach the panel");
    for (const auto* src:{"url(file:///image.png)","url(blob:null/test)","url(https://example.org/test.png)",
            "url(data:image/svg+xml;base64,AA==)","url(data:image/png;base64,??==)","url(data:image/png;base64,AA==)x"})
        require(quick_css::panel::value("background-image",src).empty(),"Invalid inline panel image");
    const auto decorated=quick_css::compile(base,
        ".tile{background:#012 url(data:image/png;base64,AA==) left 2px bottom/cover no-repeat}"
        ".gradient{background:linear-gradient(to right, #012, #fed) center/10px auto repeat-y currentColor}"
        ".position{background-position:center bottom 10%;background-size:var(--fit,cover);--fit:contain}"
        ".substitute{--img:url(data:image/png;base64,AA==);background:var(--img) right center/cover no-repeat}");
    require(!decorated.skipped && decorated.panelSelectors==4 &&
        decorated.panelCss.find("left 2px bottom/cover")!=std::string::npos &&
        decorated.panelCss.find("center/10px auto repeat-y currentColor")!=std::string::npos &&
        decorated.panelCss.find("background-size:var(--fit,cover)")!=std::string::npos,
        "One-layer background shorthand or edge positions failed native compilation");
    for (const auto* src:{"url(https://example.org/img.png) center/cover","url(data:image/svg+xml;base64,AA==) center",
            "right center left/cover","center/contain 25px","red #123","repeat-x repeat-y","left/cover/auto",
            "var(--a,url(https://example.org/img.png)) top center/cover","center/","right bottom 4px/auto -20px"})
        require(quick_css::panel::value("background",src).empty(),"Invalid CSS background shorthand");
    require(quick_css::panel::value("object-position","top right 10%").empty(),
        "Background edge grammar should not expand object-position");
    const auto reordered=quick_css::compile(base,
        ".things{display:flex;flex-direction:row-reverse;cursor:default}.item{order:-2;cursor:pointer}"
        ".column{flex-direction:column-reverse;box-sizing:border-box}.end{order:+10;box-sizing:content-box}");
    require(!reordered.skipped && reordered.panelSelectors==4 &&
        reordered.panelCss.find("flex-direction:row-reverse;cursor:default;")!=std::string::npos &&
        reordered.panelCss.find("order:-2;cursor:pointer;")!=std::string::npos &&
        reordered.panelCss.find("order:+10;box-sizing:content-box;")!=std::string::npos,
        "Flex direction, pointer intent and display order reach native controls");
    for (const auto* tracks:{"1fr 1fr","repeat(2, 1fr min-content)","repeat(auto-fit,minmax(12rem, 1fr))",
        "repeat(auto-fill, minmax(64px,1fr))","150px repeat(4,1fr) max-content","auto"})
        require(quick_css::panel::panelGrid(tracks),"Supported grid track was dropped");
    for (const auto* bad:{"repeat(33,1fr)","repeat(0,1fr)","repeat(17, 1fr 1fr)","repeat(,1fr)",
        "repeat(4,repeat(2,1fr))","repeat(auto-fit,minmax(0,1fr))","minmax(0,auto)","url(bogus)","1fr / 1fr"})
        require(!quick_css::panel::panelGrid(bad),"Unsupported or unbounded track list accepted");
    for (const auto* part:{"flex:1 2 3 4","flex-shrink:-1","flex-grow:1001","gap:1px 2px 3px","display:unsafe",
        "align-items:space-between","order:1.5","order:32768","order:auto","order:+-2",
        "background-size:cover auto","background-size:-12px","background-position:right upside",
        "background-repeat:repeat-x repeat-y","background-repeat:space","background-size:1px 2px 3px",
        "cursor:url(custom.cur)","box-sizing:padding-box","flex-direction:sideways","flex-wrap:wrap-reverse","padding-block:-2px","grid-template-columns:repeat(90, 1fr)"})
        rejects([&]{ quick_css::compile(base,".tile{"+std::string(part)+"}"); },
            "Malformed layout declaration reached a panel");
    std::puts("PASS Quick CSS flex alignment grid tracks and invalid layout containment");
    const auto lengths=quick_css::compile(base,R"CSS(
        :root { --space:clamp(4px, 1vw, 16px); --ratio:2; }
        .tile { width:calc(100% - var(--space) * var(--ratio)); max-height:80vh;
            margin:-2px calc(.5 * var(--space, 10px)); padding-inline:min(2vw, 4px) 2px;
            top:calc((2rem + 3vmin) / 2); gap:max(1em, 2vmax) 0; }
    )CSS");
    require(!lengths.skipped && lengths.panelCss.find("--space:clamp(4px, 1vw, 16px);")!=std::string::npos &&
        lengths.panelCss.find("--ratio:2;")!=std::string::npos &&
        lengths.panelCss.find("width:calc(100% - var(--space) * var(--ratio));")!=std::string::npos &&
        lengths.panelCss.find("gap:max(1em, 2vmax) 0;")!=std::string::npos,
        "Responsive lengths did not reach panel layout");
    for (const char* token:{"0","min(18rem, calc(100% - 1vw))","max(1px, .5vh, 1.2vmin)","var(--z, 12px)",
            "calc(2 * 3rem + 5%)","clamp(2em, 12vw, 10rem)","calc(100% / (2 + 2))","calc(100% / clamp(2, 1, 0))"})
        require(!quick_css::panel::value("width",token).empty(),"Valid length rejected");
    for (const char* token:{"3","min(2px, 1)","calc(0)","max(1,2px)","min(10%,)","min(1px 2px)",
            "clamp(1px, 2px)","clamp(1px,2px,3px,4px)","calc(4px+2px)","calc(2px -1px)",
            "calc(2px / (2 - 2))","calc(8px / 0)","calc(1px / 1em)","calc(1vw * 1vh)",
            "calc(1px + 2)","calc(12px,2px)","calc(var(foo) + 1px)","var(--x, url(bad))",
            "calc(var(--x) + url(test))","var(--x, calc(1px * 2em))","calc(1px);color:red",
            "calc(2px)junk","NaNpx","1e301vw","5000vh","calc((((((((((1px))))))))))",
            "min(1px,2px,3px,4px,5px,6px,7px,8px,9px)"})
        require(quick_css::panel::value("width",token).empty(),"Invalid size reached layout");
    std::puts("PASS responsive panel units, variables, length arithmetic and rejected expressions");
    const auto responsive=quick_css::compile(base,R"CSS(
        .controls{height:22px}
        @media only screen and (max-width: 60rem) {
            .controls{height:32px}
            :root {--accent: #123456!important}
            @media (prefers-reduced-motion: reduce) { .controls{height:35px} }
        }
        .controls{
            color:#aaa;
            @media (orientation: portrait) { color:#bbb }
            color:#ccc;
        }
    )CSS");
    const auto& responsiveCss=responsive.panelCss;
    require(!responsive.mapped && !responsive.skipped && responsive.theme.colors==base.colors &&
        responsive.panelSelectors==7 && !responsive.panelLimited &&
        responsiveCss==".controls{height:22px;}\n"
            "@media only screen and (max-width: 60rem){.controls{height:32px;}}\n"
            "@media only screen and (max-width: 60rem){:root{--accent:#123456!important;}}\n"
            "@media only screen and (max-width: 60rem){@media (prefers-reduced-motion: reduce){.controls{height:35px;}}}\n"
            ".controls{color:#aaaaaa;}\n"
            "@media (orientation: portrait){.controls{color:#bbbbbb;}}\n"
            ".controls{color:#cccccc;}\n","Responsive panel CSS order and static palette");
    const auto scoped=quick_css::compile(base,R"CSS(
        @media (width < 800px) {
            body { background-image: url("never.jpg"); }
            [aria-current=page]{ outline:2px solid #fff; }
        }
        @media (unrecognized: custom) { .controls{height:80px} }
        @media (max-width: 30vw) { .controls{height:70px} }
        .controls{height:40px}
    )CSS");
    require(!scoped.wallpaper && !scoped.currentLink && scoped.skipped>=3 &&
        scoped.panelCss.find("never.jpg")==std::string::npos && scoped.panelCss.find("80px")==std::string::npos &&
        scoped.panelCss.find("70px")==std::string::npos && scoped.panelCss.find(".controls{height:40px;}")!=std::string::npos,
        "Unsupported media escaped into a panel or desktop property");
    for (const auto* query:{"(min-height: 25em)", "(width>=480px) and (height < 960px)",
        "screen and (prefers-reduced-motion)", "(orientation: portrait), (max-width:40rem)"})
        require(!css_media::panelCondition(query).empty() && css_media::parse(query)==css_media::Scheme::unsupported,
            "Panel conditions cannot authorize theme downloads");
    for (const auto* query:{"(min-height: 20)", "(min-width>0)", "not (width: -15px)", "(width:3em){}",
        "(width:3px),", "(orientation:horizontal)", "(width: calc(30px))", "(width:100px) and "})
        require(css_media::panelCondition(query).empty(),"Unsafe or invalid panel condition");
    std::puts("PASS responsive Quick CSS nested rules, source order and desktop isolation");
    {
        const auto role=quick_css::compile(base,R"CSS(
            :root { --field:#e58afd; }
            [role = "textbox"], [aria-current=page]:focus { border-bottom:2px solid var(--field); }
            [role='textbox']:hover { border:1px solid #354652; }
            [role=textbox]:focus { outline:3px solid #f87; }
            [role=textbox]:hover:focus { border-bottom:5px solid #a10; }
            [role=textbox] { border-left:none!important; }
        )CSS");
        require(role.textField && role.currentLink && !role.skipped && role.hasEdges() &&
            !role.mapped && role.theme.colors==base.colors,"Text field CSS leaked into theme colors");
        const auto edges=role.edges();
        require(edges.active() && edges.fields.tracksHover() && edges.fields.tracksFocus() &&
            !edges.page.tracksHover() && edges.page.tracksFocus(),"Field and link states must be independent");
        require(!edges.page.resolve().active() && edges.page.resolve(false,true).edges[2].width==2 &&
            edges.fields.resolve().edges[2]==navigation::Stroke{2,RGB(229,138,253)} &&
            edges.fields.resolve(true).edges[2].width==1 && !edges.fields.resolve(true).edges[3].width &&
            edges.fields.resolve(true,true).edges[2].width==5 &&
            edges.fields.resolve(true,true).width==3,"State, variable, shorthand or side precedence");
        const auto reset=quick_css::compile(base,"[role=textbox]:focus {outline:2px solid #fff;}"
            "[role=textbox] {outline:0!important;}");
        require(!reset.currentLink && reset.hasEdges() && !reset.edges().active(),
            "Important reset left a text field observer running");
        for (auto selector:{"a[role=textbox]","[role*=textbox]","[role='textbox'] > p",
                "[role=textbox].extra","[role=textbox]:focus-visible","[role=textbox] :hover",
                "[role=textbox]:focus:focus","[role=searchbox]","[aria-current=textbox]"}) {
            const auto code=std::string(":root{--accent:#eee;}")+selector+"{outline:2px solid #fff;}";
            require(!quick_css::compile(base,code).hasEdges(),"Unverified text field scope broadened");
        }
        const auto isolated=quick_css::compile(base,":root{--accent-color:#eee;}"
            "[role=textbox]{border:2px solid #f90;}",quick_css::Target::pluginPalette);
        require(!isolated.hasEdges() && isolated.mapped==1,"A private plugin stylesheet affected Phoenix fields");
        std::puts("PASS native textbox role, dynamic states, cascade and private style isolation");
    }
    const auto link=quick_css::compile(base,R"CSS(
        a[aria-current="page"] {outline: 2px solid var(--marker)}
        [aria-current = 'page'] {outline: 1px solid #ffffff;}
        :root {--marker:rgb(40 207 134);}
        @media (prefers-color-scheme: light) {a[aria-current=page]{outline:none;}}
    )CSS");
    require(link.currentLink && link.currentLink->resolve().width==2 && link.currentLink->resolve().color==RGB(40,207,134) &&
        !link.mapped && !link.skipped && link.theme.colors==base.colors,"Navigation link specificity and variable");
    const auto cleared=quick_css::compile(base,"a[aria-current=page]{outline:2px solid #fff;}[aria-current=page]{outline:none!important;}");
    require(cleared.currentLink && !cleared.currentLink->resolve().width,"Important link reset");
    for (auto bad:{"[aria-current=page]:hovering","[aria-current=page]:focus-visible","[aria-current=page]:hover:hover",
                   "[aria-current=page] :hover","[aria-current=page]:focus-within","[aria-current*=page]","a[aria-current=page].other",
                   ".row a[aria-current=page]","[aria-current=true]","[aria-current=page],:unknown"}) {
        const auto css=std::string(":root{--accent:#eee;}")+bad+"{outline:2px solid #fff;}";
        require(!quick_css::compile(base,css).currentLink,"Unsupported current-page scope broadened");
    }
    for (auto value:{"7px solid #fff","2px dashed #fff","1px solid #fff8","2pxsolid #fff","red"})
        require(!navigation::parse(value),"Unsupported native outline");
    {
        navigation::ReadSchedule reads;
        require(reads.due(1000,true,false) && !reads.due(1024,false,false) &&
            !reads.due(1125,false,false) && reads.due(1250,false,false) &&
            reads.due(1251,true,false) && !reads.due(1600,false,true) &&
            reads.due(1620,false,false,false) && reads.due(1745,false,false,false),
            "Pointer movement triggered provider work or delayed focus and fallback");
        navigation::HoverSchedule hover;
        require(hover.interval(1)==125,"Hover timer activated before entry");
        hover.observe(true,{110,220},2000);
        require(hover.interval(2001)==24,"Hover entry");
        hover.observe(true,{110,220},2249);
        require(hover.interval(2250)==125,"Stationary pointer retained a fast timer");
        hover.observe(true,{111,220},2251);
        require(hover.interval(2252)==24,"Hover motion");
        hover.observe(false,{111,220},2253);
        require(hover.interval(2254)==125,"Fast timer after pointer exit");
        navigation::LinkBounds frame;
        RECT view{20,30,220,230},control{40,70,180,112};
        require(frame.observe(view,control,10) && !frame.observe(view,control,100),"Unchanged redraw");
        OffsetRect(&view,-300,500);
        OffsetRect(&control,-300,500);
        require(!frame.observe(view,control,220),"Offset-only notification");
        ++control.right;
        require(frame.observe(view,control,250) && frame.observe(view,control,800) &&
            frame.clear() && !frame.clear(),"Resize, stale control or repeated removal");
        std::puts("PASS native geometry cache, idle pointer, movement, immediate focus and observer fallback");
    }
    require(navigation::currentPage(L"level=1;current=page;") && !navigation::currentPage(L"notcurrent=page") &&
        !navigation::currentPage(L"current=page2") && !navigation::currentPage(L"current=page;current=false") &&
        navigation::contained({-300,0,500,800},{-250,20,10,60}) &&
        !navigation::contained({0,0,500,800},{-1,20,10,60}) &&
        !navigation::contained({0,0,500,800},{5,5,5,6}),"Navigation state or viewport guard");
    std::puts("PASS current-page outline scope priority variables reset and viewport");
    {
        const auto states=quick_css::compile(base,R"CSS(
            :root { --mark: #417fec; }
            [aria-current=page]:hover {outline: 2px solid var(--mark); border-left: none;}
            a[aria-current="page"] {outline: 1px solid #234; border-left: 2px solid #abc;}
            [aria-current='page']:focus {border-bottom: 3px solid #dec;}
            [aria-current=page]:focus:hover {outline: none;}
            [aria-current=page]:hover:focus {border-top: 4px solid #eee;}
            a[aria-current=page] {border-left: 1px solid #112 !important;}
        )CSS");
        require(states.currentLink && states.currentLink->active() && states.currentLink->tracksHover() &&
            states.currentLink->tracksFocus(),"Current link did not retain its dynamic states");
        const auto& sheet=*states.currentLink;
        require(sheet.resolve().width==1 && sheet.resolve(true).width==2 &&
            sheet.resolve(true).color==RGB(65,127,236) && sheet.resolve(false,true).width==1 &&
            !sheet.resolve(true,true).width && !sheet.resolve().edges[2].width &&
            sheet.resolve(false,true).edges[2].width==3 && !sheet.resolve(true).edges[0].width &&
            sheet.resolve(true,true).edges[0].width==4,"Current link state specificity or isolation");
        for (const auto& state:sheet.states)
            require(state.edges[3]==navigation::Stroke{1,RGB(17,17,34)},"Important border lost in a link state");
        const auto conditional=quick_css::compile(base,"[aria-current=page]:hover{border-left:3px solid #def;}");
        require(conditional.currentLink && !conditional.currentLink->resolve().active() &&
            conditional.currentLink->resolve(true).active() && !conditional.currentLink->tracksFocus() &&
            conditional.currentLink->active(),"Hover-only rule painted the idle state");
        const auto list=quick_css::compile(base,R"CSS(
            [aria-current=page],a[aria-current=page]:focus {outline: 4px solid #342;}
            a[aria-current=page] {outline: 1px solid #abc;}
        )CSS");
        require(list.currentLink && list.currentLink->resolve().width==1 &&
            list.currentLink->resolve(false,true).width==4 && !list.currentLink->tracksHover(),
            "Selector list assigned focus specificity to an unfocused link");
        const auto fixed=quick_css::compile(base,R"CSS(
            [aria-current=page]:focus {outline: 5px solid #eee;}
            a[aria-current=page]{outline: none !important;}
        )CSS");
        require(fixed.currentLink && !fixed.currentLink->active() && !fixed.currentLink->tracksFocus() &&
            !fixed.currentLink->tracksHover(),"Reset left a focus-only observer running");
        const std::string marker="a[aria-current=page]:hover{outline:2px solid #eee;}";
        rejects([&]{quick_css::compile(base,marker,quick_css::Target::pluginPalette);},
            "Private stylesheet with only unsupported native outline");
        const auto privateRule=quick_css::compile(base,marker+":root{--accent-color:#93c;}",quick_css::Target::pluginPalette);
        require(!privateRule.currentLink && privateRule.mapped==1 && privateRule.theme.colors[4]==RGB(153,51,204),
            "Private palette edited navigation or lost its own accent");
        std::puts("PASS current-page hover and keyboard focus specificity, grouped selectors, resets and isolation");
    }
    {
        const auto sides=quick_css::compile(base,R"CSS(
            :root { --edge: #3b87fe; }
            a[aria-current=page] { border-left: 3px solid var(--edge); border-top: 1px solid #234; }
            [aria-current=page] { border: 2px solid #abc; border-top: none !important; }
            a[aria-current=page] { border-bottom: 0; outline: none; }
        )CSS");
        require(sides.currentLink && sides.currentLink->active() && !sides.currentLink->resolve().width &&
            !sides.currentLink->resolve().edges[0].width && sides.currentLink->resolve().edges[1]==navigation::Stroke{2,RGB(170,187,204)} &&
            !sides.currentLink->resolve().edges[2].width && sides.currentLink->resolve().edges[3]==navigation::Stroke{3,RGB(59,135,254)} &&
            sides.theme.colors==base.colors && !sides.mapped,"Independent native border shorthand or specificity");
        const auto reset=quick_css::compile(base,R"CSS(
            a[aria-current=page] { border-right: 4px solid #465; }
            [aria-current=page] { border:none !important; }
        )CSS");
        require(reset.currentLink && !reset.currentLink->active(),"Border reset left a native layer");
        const auto invalidEdge=quick_css::compile(base,
            ":root{--accent:#345;}[aria-current=page]{border-left:2px solid #234; border-right:12px dashed #555;}");
        require(invalidEdge.currentLink && invalidEdge.currentLink->resolve().edges[3].width==2 &&
            !invalidEdge.currentLink->resolve().edges[1].width && invalidEdge.skipped,"Invalid side widened the supported border");
        for (const auto* selector:{"a[aria-current=false]","a[aria-current=page]:hover:active",".list a[aria-current=page]",
                "[aria-current=page]::before","[aria-current=page],:unknown"}) {
            const auto css=std::string(":root{--accent:#abc;}")+selector+"{border:2px solid #234;}";
            require(!quick_css::compile(base,css).currentLink,"Native border escaped the verified role");
        }
        std::puts("PASS selected link border shorthand sides priority variable reset and role guards");
    }

    {
        std::mutex mutex;
        std::condition_variable wake;
        bool stopping=false;
        unsigned attempts=0;
        require(uia::startReader(mutex,wake,stopping,[&]{ return ++attempts==3; }) &&
                attempts==3,"Transient automation startup did not recover");
        // Shutdown may arrive during a failed COM call before the worker
        // starts waiting. The callback must run without the observer lock.
        require(!uia::startReader(mutex,wake,stopping,[&]{
            std::lock_guard guard(mutex);
            stopping=true;
            wake.notify_one();
            return false;
        }),"Automation reader ignored shutdown");
        require(!uia::startReader(mutex,wake,stopping,[&]{ ++attempts; return true; }) &&
            attempts==3,"Closed automation reader started a new connection");
        std::puts("PASS automation startup retries transient errors and stops on shutdown");
    }
    base.quickCss = R"(/* @name Sample */
        :root { --primary: #abc; --background-primary: var(--primary); --accent: rgb(20, 80, 240); }
        .irrelevant { --background-primary: #fff; }
        @media print { .irrelevant { color: #fff; } }
        :root { --text-normal: var(--absent, #ffeedd); }
    )";
    const auto result = quick_css::compile(base, base.quickCss);
    require(result.mapped == 3 && result.skipped == 1, "CSS should report partial coverage");
    require(result.theme.colors[2] == RGB(170,187,204) && result.theme.colors[4] == RGB(20,80,240) &&
            result.theme.colors[6] == RGB(255,238,221) && result.theme.colors[1] == base.colors[1], "CSS variable resolution and inheritance");
    require(result.panelSelectors==3 && result.panelCss.find(".irrelevant{--background-primary:#ffffff;}")!=std::string::npos &&
            result.panelCss.find("print")==std::string::npos, "Scoped variables must not leak into the global palette");
    const auto plugin=quick_css::compile(base,R"CSS(
        .item > button:hover, #panel [aria-label="pause"] { color: var(--absent,var(--ink,rgb(12,34,56))) !important; }
        .badge { background: #abcd; height: 48px; background-image: url(https://example.invalid); }
        .other:unsupported { color: #ff0000; }
    )CSS");
    require(!plugin.mapped && plugin.theme.colors==base.colors && plugin.panelSelectors==3 && plugin.skipped==2 &&
        plugin.panelCss.find("var(--absent,var(--ink,#0c2238))!important")!=std::string::npos &&
        plugin.panelCss.find("#aabbccdd")!=std::string::npos && plugin.panelCss.find("https")==std::string::npos &&
        plugin.panelCss.find(".other")==std::string::npos,"Plugin CSS targets, nested fallback or diagnostics");
    const auto selectors=quick_css::compile(base,R"CSS(
        .x:not(.y){color:#eee;}
        :where(button,[role=button]):is([class^="btn_"],[class$=-control]):not([disabled],.locked)
          > [aria-label *= "Open, menu" i][data-index][lang|=en][class~=icon] {height:22px;}
        button:disabled {color:#123;}
        .toolbar > :first-child + button~:last-child {height:20px;}
        :is(.row + .row, .solo:only-child) {height:21px;}
        .pane:has(> .item:checked, + .peer, ~ .list .row) {height:31px;}
        .wrapper_UcGqzv:not([data-read-only=true]):has(input:focus,textarea:focus) {height:32px;}
        .base_pog62O:has(> :is(.notice_Q02kKo, .notice_6g5Jai)) {height:33px;}
        .bad:has() {height:993px;}
        .bad:has(.ok, ) {height:992px;}
        .bad:not(:has(> + .x)) {height:991px;}
        .bad:has(.ok, :where(:has(.again))) {height:990px;}
        .bad:has(~) {height:989px;}
        .bad + ~ .row {height:995px;}
        .bad:not(.row ~ ) {height:994px;}
        .bad:not(.item, :unsupported) {height:999px;}
        .bad:is(.item, ) {height:998px;}
        .bad[role != button] {height:997px;}
        .bad:where(.a > > .b) {height:996px;}
    )CSS");
    require(selectors.panelSelectors==8 && selectors.skipped==11 &&
            selectors.panelCss.find(".pane:has(> .item:checked, + .peer, ~ .list .row)")!=selectors.panelCss.npos &&
            selectors.panelCss.find(":has(input:focus,textarea:focus)")!=selectors.panelCss.npos &&
            selectors.panelCss.find(":has(> :is(.notice_Q02kKo, .notice_6g5Jai))")!=selectors.panelCss.npos &&
            selectors.panelCss.find(":first-child + button~:last-child")!=selectors.panelCss.npos &&
            selectors.panelCss.find(".solo:only-child")!=selectors.panelCss.npos &&
            selectors.panelCss.find(".bad")==selectors.panelCss.npos &&
            selectors.panelCss.find("Open, menu")!=selectors.panelCss.npos &&
            selectors.panelCss.find(".x:not(.y)")!=selectors.panelCss.npos &&
            selectors.theme.colors==base.colors,"Panel selector lists, attributes and unsupported branches");
    const auto positions=quick_css::compile(base,R"CSS(
        .list:has(> div:not(.skip):nth-of-type(2)) {height:21px;}
        .row:nth-child(2n + 1):nth-last-child(-n+4) {height:22px;}
        :nth-last-of-type(ODD), :first-of-type, :last-of-type, :only-of-type {height:23px;}
        .wrong:not(:nth-child()) {height:99px;}
        .wrong:nth-child(2 n) {height:99px;}
        .wrong:nth-of-type(n +) {height:99px;}
        .wrong:nth-child(2n of .active) {height:99px;}
        .wrong:nth-last-child(1000000) {height:99px;}
    )CSS");
    require(positions.panelSelectors==6 && positions.skipped==5 &&
            positions.panelCss.find("2n + 1")!=positions.panelCss.npos &&
            positions.panelCss.find(".wrong")==positions.panelCss.npos,"Element position formulas");
    const auto nestedPanels=quick_css::compile(base,R"CSS(
        .card {
            height:10px;
            & {height:11px;}
            height:12px;
            > .row { &:has(> button:nth-of-type(2)) {background:#0f0;} }
            &:hover, &:focus { color:#aaa; }
            &:unsupported, & .innocent {color:red;}
            @unknown {.global {color:#fff;}}
        }
        .toolbar, #options { button {padding:2px;} }
        .widget { :root { --accent:#ffffff; } }
    )CSS");
    const auto& folded=nestedPanels.panelCss;
    require(folded.find(".card{height:10px;}\n.card{height:11px;}\n.card{height:12px;}")!=folded.npos &&
            folded.find(".card > .row:has(> button:nth-of-type(2))")!=folded.npos &&
            folded.find(".card:hover,.card:focus")!=folded.npos &&
            folded.find(":is(.toolbar,#options) button")!=folded.npos &&
            folded.find("innocent")==folded.npos && folded.find(".global")==folded.npos &&
            nestedPanels.theme.colors==base.colors,"Nested selector scope, specificity and declaration order");
    const auto channels=R"CSS(
        :root {
            --channels: 20 80 240;
            --hue: .5turn;
            --sat: 100%; --light: 50%;
            --seed: var(--hue) var(--sat) var(--light);
            --green: 0, 255, 0;
            --accent: hsl(var(--seed) / 100%);
            --chat-bg: rgb(var(--channels));
            --sidebar-bg: rgba(var(--green), var(--alpha, 1));
            --text-muted: var(--missing, rgb(var(--absent, 12 34 56)));
        }
        .icon { color:hsl(var(--hue) 100% 50% / 25%); }
    )CSS";
    const auto resolved=quick_css::compile(base,channels);
    const auto palette=quick_css::compile(base,channels,quick_css::Target::paletteOnly);
    require(resolved.theme.colors==palette.theme.colors && resolved.mapped==4 &&
            resolved.theme.colors[1]==RGB(0,255,0) && resolved.theme.colors[2]==RGB(20,80,240) &&
            resolved.theme.colors[4]==RGB(0,255,255) && resolved.theme.colors[7]==RGB(12,34,56),
            "Computed RGB/HSL channels disagree between desktop and command line");
    require(resolved.panelSelectors==2 && !resolved.skipped &&
            resolved.panelCss.find("--channels:20 80 240;")!=std::string::npos &&
            resolved.panelCss.find("--seed:var(--hue) var(--sat) var(--light);")!=std::string::npos &&
            resolved.panelCss.find("color:hsl(var(--hue) 100% 50% / 25%);")!=std::string::npos,
            "Panel channel references missing");
    const auto modern=R"CSS(
        :root {
            --tone: 75% 25% -145deg;
            --main-color: oklch(var(--tone));
            --chat-bg: OKLAB(60% -25% 25%);
            --text-normal: oklch(.64 .32 40);
        }
        .item { color:oklab(.5 0 0 / 50%); background:oklch(var(--tone) / var(--fade,.5)); }
    )CSS";
    const auto perceptual=quick_css::compile(base,modern);
    require(perceptual.theme.colors==quick_css::compile(base,modern,quick_css::Target::paletteOnly).theme.colors &&
            perceptual.mapped==3 && perceptual.theme.colors[4]==RGB(88,190,213) &&
            perceptual.theme.colors[2]==RGB(89,146,51) && perceptual.theme.colors[6]==RGB(246,65,0) &&
            perceptual.panelCss.find("color:#63636380;")!=std::string::npos &&
            perceptual.panelCss.find("background:oklch(var(--tone) / var(--fade,.5));")!=std::string::npos,
            "OKLab, OKLCH gamut mapping and panel alpha");
    require(quick_css::compile(base,":root{--accent:#123;--main-color:#456}").theme.colors[4]==RGB(17,34,51),
            "A generic main color displaced the explicit accent");
    const auto custom=quick_css::compile(base,":root{--main-color:18 52 86}.card{color:rgb(var(--main-color))}");
    require(!custom.mapped && !custom.skipped && custom.panelSelectors==2 && custom.theme.colors==base.colors,
            "A plugin channel list was mistaken for a palette color");
    for (const auto* hue : {"180","-.5turn","200grad","3.141592653589793rad","540deg"})
        require(quick_css::panel::color(std::string("oklch(.5 .1 ")+hue+")")=="#007565","OKLCH hue units");
    require(quick_css::panel::color("oklch(.5 -.1 60)")=="#636363" &&
            quick_css::panel::color("oklch(110% .2 120)")=="#ffffff" &&
            quick_css::panel::color("oklab(-1 .2 .3)")=="#000000","Lightness and chroma bounds");
    std::puts("PASS native OKLab OKLCH sRGB gamut hue alpha variables and accent priority");
    for (const auto* bad : {"oklch(.5, .1, 60)", "oklch(.25 50deg 220)", "oklab(.7 .1 10turn)",
                            "oklch(1 .1 20%)", "oklab(1e309 0 0)", "oklch(.75 1e100 60)",
                            "oklab(75% 0 0 / 99.99%)", "oklch(.75 .1)", "oklch(.75 .1 nan)",
                            "rgb(1 2 3 4)", "rgb(0,1,2,1,5)", "rgb(0 1 2)junk", "hsl(120% 100% 50%)",
                            "rgb(1 2 3 / .9999)", "rgba(0,,0,1)", "rgb(- 1 2 3)", "rgb(1turn 0 0)",
                            "rgb(var(--missing) 0 0)", "rgb(var(--accent) 0 0)"}) {
        rejects([&]{quick_css::compile(base,std::string(":root{--accent:")+bad+"}");},"Invalid channel expression");
    }
    for (const auto* bad : {"oklch(var(--x, url(bad)))", "rgb(var(--x, url(bad)))", "hsl(var(--x) 1% 2%);background-image:url(bad)",
                            "rgb(var(--x,1);height:10px)", "var(--x,expression(1))"}) {
        require(quick_css::panel::value("color",bad).empty(),"Unsafe channel token");
    }
    const auto aliases=R"CSS(
        :root { --broken:var(--missing); --accent:var(--broken,#123456);
                --a:var(--b,#abc); --b:var(--a,#def); --text-normal:var(--a,#fedcba);
                --missing-in-root:var(--unavailable); }
        body { --unavailable:#111; --local:#234;
               --sidebar:var(--missing-in-root,var(--local)); }
    )CSS";
    for (auto mode:{quick_css::Target::desktop,quick_css::Target::paletteOnly}) {
        const auto aliasTheme=quick_css::compile(base,aliases,mode);
        require(aliasTheme.theme.colors[4]==RGB(18,52,86) && aliasTheme.theme.colors[6]==RGB(254,220,186) &&
                aliasTheme.theme.colors[1]==RGB(34,51,68),"Missing and cyclic aliases with consumer fallbacks");
    }
    for (auto bad:{":root{--accent:var(--accent,#123)}",":root{--wrong:12px;--accent:var(--wrong,#123)}"})
        rejects([&]{quick_css::compile(base,bad);},"Fallback inside cycle or wrong value type");
    for (const auto* css : {"rgb(var(--from-palette))", "hsl(var(--from, 200 64% 51%) / 85%)",
                            "HSL(FROM var(--original) h s CALC(l + 10))"})
        require(quick_css::panel::value("color",css)==css,"Channel aliases or case-insensitive relative functions");
    std::puts("PASS native RGB HSL channel variables palette panel fallback alpha and invalid syntax");
    for (auto [expression,expected]:std::initializer_list<std::pair<const char*,const char*>>{
            {"AliceBlue","#f0f8ff"}, {"darkseagreen","#8fbc8f"}, {"YELLOWGREEN","#9acd32"},
            {"slategrey","#708090"}, {"gray","#808080"}, {"lime","#00ff00"},
            {"hsl(from rebeccapurple h s l / 50%)","#66339980"},
            {"hsl(from #1e3b4a80 h s l)","#1e3b4a80"},
            {"rgb(from #123 b g r / 50%)","#33221180"},
            {"hsl(from #f00 calc(h + 180) s l)","#00ffff"},
            {"HSL(from rgb(0,255,0,.4) h calc(0.5 * s) l/alpha)","#40bf4066"},
            {"hsl(from hsl(from #000 h calc(1 * s) l/alpha) h s l/calc(100% * 0.4))","#00000066"},
            {"rgb(from color-mix(in srgb,#00f 50%,transparent) r g b / calc(alpha / 2))","#0000ff40"},
            {"rgb(from #001133 calc(b + 3 * (8 - 2)) calc(g * 2) r)","#452200"},
            {"rgb(calc(5 * 4) calc((1 + 2) * 10) 50% / calc(60% - 10%))","#141e8080"},
            {"hsl(calc(0.5turn + 60deg) 100% 50%)","#0000ff"}}) {
        const auto color=bp::css::parse(expression);
        require(color && color->hex()==expected,expression);
    }
    for (const auto* bad:{"hsl(from #abc h s)","hsl(from #fff r g b)","rgb(from #111 r,g,b)",
             "rgb(from #fff r g b / alpha / 2)","rgb(from #111 red g b)","rgb(from unknowncolor r g b)",
             "rgb(from #111 calc(r + 20%) g b)","hsl(from #111 calc(h + 30deg) s l)",
             "rgb(from #111 calc(2 / 0) g b)","hsl(from #111 h calc(2% * 3%) l)",
             "rgb(from #123 calc(r+1) g b)","rgb(from #123 calc(1e308 * 10) g b)",
             "rgb(from #123 calc((((((((((r)))))))))) g b)"})
        require(!bp::css::parse(bad),bad);
    for (const auto* bad:{"rgb(from var(--A,url(test)) r g b)","hsl(from var(--A) h s calc(l + var(--B, url(x))))",
                          "rgb(from var(--ink) r g b); background:url(bad)","hsl(from var(--A) h calc(bad) l)"})
        require(quick_css::panel::value("color",bad).empty(),"Invalid relative color variable");
    const auto relativeSource=R"CSS(
        :root { --Swatch:#00f; --sat:.5; --alpha:80%;
            --accent:hsl(from var(--Swatch) calc(h + 120) s l);
            --border-subtle:rgb(from var(--Swatch) r g b / calc(var(--alpha) * 0.5)); }
        .test { color:hsl(from var(--Swatch,#abc) h calc(var(--sat,1) * s) l / alpha); }
    )CSS";
    const auto relative=quick_css::compile(base,relativeSource);
    require(relative.nativeColor(4).hex()=="#ff0000" && relative.nativeColor(5).hex()=="#0000ff66" &&
        relative.panelCss.find("color:hsl(from var(--Swatch,#abc) h calc(var(--sat,1) * s) l / alpha);")!=std::string::npos,
        "Relative channels with dynamic case-sensitive custom properties");
    std::puts("PASS native relative RGB HSL arithmetic inherited alpha dimensions and invalid formulas");
    const auto tinted=R"CSS(
        :root { --sourceA: #f00; --accent: color-mix(in srgb, var(--sourceA), #00f); }
        .foo { background:color-mix(in oklab, var(--sourceA, var(--backup)) 40%, transparent); }
        .bar { color:color-mix(in srgb, rgb(255,0,0) 14%, transparent); }
    )CSS";
    const auto mixed=quick_css::compile(base,tinted);
    require(mixed.mapped==1 && mixed.theme.colors[4]==RGB(128,0,128) &&
            mixed.theme.colors==quick_css::compile(base,tinted,quick_css::Target::paletteOnly).theme.colors &&
            mixed.panelCss.find("background:color-mix(in oklab, var(--sourceA, var(--backup)) 40%, transparent);")!=std::string::npos &&
            mixed.panelCss.find("color:#ff000024;")!=std::string::npos,"Mixed palette and unresolved panel colors");
    for (const auto& [expression,expected]:std::initializer_list<std::pair<const char*,const char*>>{
        {"in srgb-linear,#000,#fff","#bcbcbc"}, {"in oklab,#f00,#00f","#8c53a2"},
        {"#f00,#00f","#8c53a2"}, {"in oklch,#000,#fff","#636363"},
        {"in hsl,#f00,#00f","#ff00ff"}, {"in hsl,#1db954,transparent 90%","#1db9541a"},
        {"in srgb,rgba(255,0,0,.5),#00f","#5500aabf"}, {"in srgb,#000 30%,#fff 30%","#80808099"},
        {"in srgb,80% #f00,80% #00f","#800080"}, {"in srgb,transparent,transparent","#00000000"},
        {"in srgb,#333,color-mix(in srgb,#abc,#fff)","#84888c"}})
        require(quick_css::panel::color(std::string("color-mix(")+expression+")")==expected,expression);
    rejects([&]{ quick_css::compile(base,":root{--accent:color-mix(in srgb,#123 99.99%,transparent)}"); },
            "Rounded alpha accepted as an opaque palette override");
    for (const auto* bad:{"in srgb,#fff 0%,#ccc 0%", "in bad,#fff,#123", "in srgb,#fff -2%,#ccc",
                         "in srgb,#fff 101%,#ccc", "in srgb,#fff,#ccc,#111", "in srgb,#fff,#ccc 1px",
                         "in srgb,var(--a),url(bad)", "in oklab,var(--a,var(--b,url(bad))),#abc",
                         "in hsl,var(--a),#fff);height:22px;foo:rgb(0 0 0"})
        require(quick_css::panel::value("color",std::string("color-mix(")+bad+")").empty(),"Invalid color mix");
    std::string deep="#fff";
    for (int i=0;i<13;++i) deep="color-mix(in srgb,#123,"+deep+")";
    require(!bp::css::parse(deep),"Excessive mix depth");
    std::puts("PASS shared color-mix nested variables weights alpha hue and syntax");
    const auto motion=quick_css::compile(base,R"CSS(
        .card { opacity: 35%; transition: opacity .2s ease-out, height 400ms linear -40ms; }
        .card:hover { opacity: 1; text-decoration: underline; }
        img:hover { filter: brightness(1.25); transition-property: filter; transition-duration: 150ms; }
    )CSS");
    require(motion.panelSelectors==3 && !motion.skipped && motion.theme.colors==base.colors &&
            motion.panelCss.find("brightness(1.25)")!=std::string::npos &&
            motion.panelCss.find("height 400ms linear -40ms")!=std::string::npos &&
            motion.panelCss.find("text-decoration:underline")!=std::string::npos,"Plugin transition compilation");
    const auto inkMotion=quick_css::compile(base,R"CSS(
        .toggle { transform:translateX(-3px); transition:100ms transform ease-in-out, background .2s ease; }
        .toggle.on { transform:translate(50%, 1em); }
        .tile { transition-property:color, background-color, fill, stroke; transition-duration:.2s; }
        .tile:hover { transform:translateY(0); }
    )CSS");
    require(inkMotion.panelSelectors==4 && !inkMotion.skipped && inkMotion.theme.colors==base.colors &&
        inkMotion.panelCss.find("translateX(-3px)")!=std::string::npos &&
        inkMotion.panelCss.find("translate(50%, 1em)")!=std::string::npos &&
        inkMotion.panelCss.find("transition-property:color, background-color, fill, stroke")!=std::string::npos,
        "Color and position transitions");
    for (auto bad : {"opacity:2", "transition:height 11s", "transition-duration:-1ms", "filter:url(bad)",
                     "transition:color color 1s", "transition:stroke 11s", "transition:width .2s",
                     "transform:translateX(2px,4px)", "transform:translate(+-,0)", "transform:translate(,0)",
                     "transform:translate(12px,)", "transform:translate(12px,0,0)", "transform:translateX(2e2px)",
                     "transform:translateY(4097px)", "transform:rotate(15deg)", "transform:translateX(url(x))", "transition:height .5s,", "filter:brightness(900%)",
                     "transition-timing-function:invalid", "transition-property:opacity,whatever"}) {
        rejects([&]{quick_css::compile(base,std::string(".card{")+bad+"}");},"Invalid panel effect");
    }
    const auto groups=quick_css::compile(base,R"CSS(
        .label { color:#111; }
        @container app style(--x: yes) {
            body { --select: var(--enabled); }
            .label { color:#222; }
            :root { --brand-500:#baa; }
        }
        @container area style(--select: on) {
            .label { color:#333; position:absolute; z-index:2; top:6px; left:1rem; line-height:22px; }
            #app-mount .bar_KeY9_a { visibility:hidden; pointer-events:none; }
            body { --brand-500:#bad; }
        }
        .label { color:#444; }
        @container app style(--select: on) { .root-leak { color:red } }
        @container other style(--select: on) { .wrong { color:red } }
        @container area style(--select: off) { .inactive { color:red } }
        :root { container-name:app; --enabled:on; --x:yes; }
        body { container-name:area; }
    )CSS");
    const auto& ordered=groups.panelCss;
    require(ordered.find("#111111")<ordered.find("#222222") &&
            ordered.find("#222222")<ordered.find("#333333") &&
            ordered.find("#333333")<ordered.find("#444444") &&
            ordered.find("#444444")!=ordered.npos &&
            ordered.find("#app-mount .bar_KeY9_a{visibility:hidden;pointer-events:none;}")!=ordered.npos &&
            ordered.find("position:absolute;z-index:2;top:6px;left:1rem;line-height:22px;")!=ordered.npos &&
            ordered.find("root-leak")==ordered.npos && ordered.find("wrong")==ordered.npos &&
            ordered.find("inactive")==ordered.npos && groups.theme.colors==base.colors,
            "Container rules must retain order and style descendants only");
    const auto shadow=quick_css::compile(base,R"CSS(
        :root { container-name:p; --mode:on; }
        body { container-name:p; --mode:off; }
        @container p style(--mode: on) { .on { color:red; } }
        @container p style(--mode: off) { .off { color:blue; } }
    )CSS");
    require(shadow.panelCss==".off{color:#0000ff;}\n","Nearest named container wins");
    const auto inheritedSwitch=quick_css::compile(base,R"CSS(
        :root{--gate:var(--mode);--mode:on;}
        body{container-name:p; --mode:off;}
        @container p style(--gate: on) { .chosen { top:4px; } }
    )CSS");
    require(inheritedSwitch.panelCss.find(".chosen{top:4px;}")!=std::string::npos,
            "A body variable must not change an inherited query token");
    for (const auto* overflow:{"hidden","clip","visible","scroll","auto","overlay","hidden scroll","clip auto"}) {
        const auto rule=std::string(".frame{overflow:")+overflow+";}";
        require(quick_css::compile(base,rule).panelCss.find(rule)!=std::string::npos,
            "Rectangular overflow survives Quick CSS compilation");
    }
    const auto lists=quick_css::compile(base,R"CSS(
        .list { overflow-x:hidden; overflow-y:Auto; overscroll-behavior:auto contain;
                overscroll-behavior-y:none; scrollbar-width:thin;
                scrollbar-color:rgb(16, 32, 48) var(--track,white); }
    )CSS");
    require(!lists.skipped && lists.panelCss==
        ".list{overflow-x:hidden;overflow-y:auto;overscroll-behavior:auto contain;"
        "overscroll-behavior-y:none;scrollbar-width:thin;scrollbar-color:#102030 var(--track,#ffffff);}\n",
        "List axes, chaining and both normalized scrollbar colors survive Quick CSS compilation");
    const auto bars=quick_css::compile(base,R"CSS(
        ::-webkit-scrollbar{width:8px}
        .settings ::-webkit-scrollbar-track,section::-webkit-scrollbar-track-piece{background-color:#010203}
        .list::-webkit-scrollbar-thumb:vertical{border:2px solid transparent;background-clip:padding-box}
        #pane::-webkit-scrollbar:horizontal{height:0}
        ::-webkit-scrollbar-corner{display:none}
    )CSS");
    require(!bars.skipped && bars.panelSelectors==6 &&
            bars.panelCss.find(".settings ::-webkit-scrollbar-track,section::-webkit-scrollbar-track-piece{")!=std::string::npos &&
            bars.panelCss.find(".list::-webkit-scrollbar-thumb:vertical{")!=std::string::npos &&
            bars.panelCss.find("background-clip:padding-box;")!=std::string::npos &&
            bars.panelCss.find("#pane::-webkit-scrollbar:horizontal{")!=std::string::npos,
            "Scrollbar targets, axis filters and transparent border clipping survive compilation");
    for (auto bad : {"::-webkit-scrollbar-thumb:active","::-webkit-scrollbar-thumb div","::-webkit-scrollbar-unknown",
                     ".x::-webkit-scrollbar:horizontal:vertical","::before::-webkit-scrollbar"})
        rejects([&]{quick_css::compile(base,std::string(bad)+"{color:#123}");},"Unsupported scrollbar selector");
    for (auto bad: {"background-clip:text","overflow:auto hidden scroll","overflow-x:hidden auto","overflow-y:jump","overflow:collapse",
                   "overscroll-behavior:contain bogus","overscroll-behavior-y:auto none","scrollbar-width:2px",
                   "scrollbar-color:red","scrollbar-color:red blue white","scrollbar-color:url(bad) blue",
                   "position:fixed","left:25fr","top:expression(foo)","pointer-events:all","visibility:auto",
                   "line-height:-3px","z-index:65535","z-index:0.5","z-index:4em"})
        rejects([&]{quick_css::compile(base,std::string(".item{")+bad+"}");},"Invalid positioning");
    const auto placeholders=quick_css::compile(base,R"CSS(
        :root{--font:'UI Local'}
        ::-webkit-input-placeholder,body,button,input,select,textarea{font-family:var(--font,"Default"),sans-serif}
        body,button,input,select,textarea,::-moz-placeholder{font-weight:bold}
        button,::placeholder{color:#ffeedd}
        .form input::placeholder{font-style:italic}
    )CSS");
    require(!placeholders.panelLimited && !placeholders.skipped && placeholders.panelSelectors==16 &&
            placeholders.panelCss.find("::-webkit-input-placeholder,body,button,input,select,textarea{font-family:")!=std::string::npos &&
            placeholders.panelCss.find("textarea,::-moz-placeholder{font-weight:bold;")!=std::string::npos &&
            placeholders.panelCss.find("button,::placeholder{color:#ffeedd;")!=std::string::npos &&
            placeholders.panelCss.find(".form input::placeholder{font-style:italic;")!=std::string::npos,
            "Forward text controls and placeholders in grouped theme selectors");
    for (auto bad : {"input::placeholder div","input::placeholder::placeholder","button,::unknown-placeholder",
                     "input::placeholder:active","::before::placeholder"})
        rejects([&]{quick_css::compile(base,std::string(bad)+"{color:#123}");},"Unsupported placeholder selector");
    for (auto bad:{"button::after .inner","::after::before",":before:active","button:after:empty"})
        rejects([&]{quick_css::compile(base,std::string(bad)+"{color:#123}");},"Non-terminal generated selector");
    for (auto content:{"url(https://example.invalid/a.png)","attr(value)","attr(src)","counter(n)",
                       "'first' url(image.png)","attr(data-)","attr(title color)"})
        require(quick_css::panel::value("content",content).empty(),"Unsupported generated content was forwarded");
    require(quick_css::panel::value("content","'A' attr(aria-label) \"!\"")=="'A' attr(aria-label) \"!\"" &&
        quick_css::panel::value("content","var(--counter,'?')")=="var(--counter,'?')",
        "Label attribute or variable fallback failed to compile");
    const auto wrapRules=quick_css::compile(base,R"CSS(
        button{white-space:nowrap;text-wrap:wrap}
        .title{text-wrap-mode:nowrap!important}
    )CSS");
    require(!wrapRules.skipped && wrapRules.panelSelectors==2 &&
            wrapRules.panelCss.find("white-space:nowrap;text-wrap:wrap;")!=std::string::npos &&
            wrapRules.panelCss.find("text-wrap-mode:nowrap!important;")!=std::string::npos,
            "Preserve inherited text wrapping order for native labels");
    for (auto bad : {"white-space:invalid","text-wrap:auto","text-wrap-mode:break-word"})
        rejects([&]{quick_css::compile(base,std::string("button{")+bad+"}");},"Invalid wrap mode");
    const auto icons=quick_css::compile(base,R"CSS(
        svg{fill:none;stroke:currentColor;stroke-width:4;stroke-linecap:round;stroke-linejoin:bevel}
        svg path{fill:var(--ink,#abcdef) !important;fill-rule:evenodd;fill-opacity:50%;stroke-opacity:0.4}
        svg line{stroke:rgb(var(--gradient-primary));stroke-width:var(--weight,2px)}
        .label{text-align:right;text-transform:uppercase}
    )CSS");
    require(!icons.panelLimited && !icons.skipped && icons.panelSelectors==4 &&
        icons.panelCss.find("fill:none;stroke:currentcolor;stroke-width:4;")!=std::string::npos &&
        icons.panelCss.find("stroke-linecap:round;stroke-linejoin:bevel;")!=std::string::npos &&
        icons.panelCss.find("fill:var(--ink,#abcdef)!important;fill-rule:evenodd;")!=std::string::npos &&
        icons.panelCss.find("fill-opacity:50%;stroke-opacity:0.4;")!=std::string::npos &&
        icons.panelCss.find("stroke:rgb(var(--gradient-primary));stroke-width:var(--weight,2px);")!=std::string::npos &&
        icons.panelCss.find("text-align:right;text-transform:uppercase;")!=std::string::npos,
        "Solid SVG paint, inherited stroke metrics and label style");
    for (auto bad : {"fill:url(#local)","stroke:url(https://example.invalid/icon)","stroke-width:-1",
        "stroke-width:129px","stroke-width:var(--weight,999)","stroke-width:50%",
        "stroke:var(--ink,url(#bad))","stroke-linecap:miter","stroke-linejoin:square",
        "fill-opacity:101%","stroke-opacity:2","fill-rule:other","text-align:unknown","text-transform:url(bad)"})
        rejects([&]{quick_css::compile(base,std::string("svg{")+bad+"}");},"Invalid SVG paint or label value");
    const auto typography=quick_css::compile(base,R"CSS(
        :root{--font-primary:'UI Local',Arial, sans-serif;--font-code:var(--fixed, Consolas)}
        .item{font-family:var(--font-primary, var(--other, "Local Font")),system-ui;
            font-style:italic;font-weight:bold}
        .item code{font-family:Segoe UI, 'Example, Family', monospace;font-style:normal;font-weight:normal}
        .item em{font-style:oblique}
    )CSS");
    require(typography.fonts.primary=="'UI Local',Arial, sans-serif" && typography.fonts.code=="Consolas" &&
            typography.fonts.display.empty(),"Global settings fonts and fallback");
    const auto scopedFont=quick_css::compile(base,R"CSS(
        :root{--choice:'Arial';--font-primary:var(--choice);--font-display:Georgia}
        body{--choice:'Tahoma';--font-display:var(--choice)}
        .other{--font-primary:Consolas}
    )CSS");
    require(scopedFont.fonts.primary=="'Arial'" && scopedFont.fonts.display=="'Tahoma'" &&
            scopedFont.fonts.code.empty(),"Settings compute inherited font before body overrides");
    const auto expandedFont=quick_css::compile(base,R"CSS(
        :root{--font-primary:'Arial';--family:'Segoe UI';font-family:var(--family)}
        body{font-family:var(--missing,'Courier New'),monospace!important;font-family:serif}
        h1{font-family:Verdana}
    )CSS");
    require(expandedFont.fonts.primary=="'Courier New',monospace" && expandedFont.fonts.display.empty(),
            "Body font-family and important priority");
    require(quick_css::compile(base,".local{--font-primary:Tahoma;font-family:serif}").fonts.primary.empty(),
            "Plugin-local fonts do not affect the settings UI");
    require(!typography.panelLimited && !typography.skipped && typography.panelSelectors==4 &&
            typography.panelCss.find("--font-primary:'UI Local',Arial, sans-serif;")!=std::string::npos &&
            typography.panelCss.find("--font-code:var(--fixed, Consolas);")!=std::string::npos &&
            typography.panelCss.find("font-family:var(--font-primary, var(--other, \"Local Font\")),system-ui;")!=std::string::npos &&
            typography.panelCss.find("font-family:Segoe UI, 'Example, Family', monospace;")!=std::string::npos &&
            typography.panelCss.find("font-style:italic;")!=std::string::npos &&
            typography.panelCss.find("font-weight:bold;")!=std::string::npos &&
            typography.panelCss.find("font-style:oblique;")!=std::string::npos &&
            typography.panelCss.find("font-weight:normal;")!=std::string::npos,"Native font stacks and inherited styles");
    for (auto bad : {"font-family:var(one, Arial)","font-family:var(--, Arial)","font-family:var(--x,)",
                     "font-family:Segoe UI,","font-family:9pt Arial","font-family:foo,,bar",
                     "font-family:url(test.woff2)","font-family:'C:/fonts/bad.ttf'","font-family:'a' other",
                     "font-family:a,b,c,d,e,f,g,h,i,j,k,l,m","font-family:Arial, local('test')",
                     "font-style:slanted","font-weight:1050"})
        rejects([&]{quick_css::compile(base,std::string(".item{")+bad+"}");},"Invalid native font style");
    const auto shadows=quick_css::compile(base,R"CSS(
        :root{--halo:0 0 0 .25em currentColor;--tint:rgba(4,5,6,.25)}
        .item{box-shadow:var(--halo), inset 0 -1px var(--ink, rgb(1, 2, 3)), #234 +1px 2px 4px -1px}
        .item:hover{box-shadow:inset 0 0 0 100vmax var(--tint)!important}
        .item:active{box-shadow:none}
    )CSS");
    require(!shadows.panelLimited && !shadows.skipped && shadows.panelSelectors==4 &&
            shadows.panelCss.find("--halo:0 0 0 .25em currentColor;")!=std::string::npos &&
            shadows.panelCss.find("box-shadow:var(--halo), inset 0 -1px var(--ink, rgb(1, 2, 3))")!=std::string::npos &&
            shadows.panelCss.find("100vmax var(--tint)!important;")!=std::string::npos &&
            shadows.panelCss.find("box-shadow:none;")!=std::string::npos,"Layered box shadow declarations");
    for (auto bad : {"red","inset","none, 0 0","0 0,","1px","0 0 5%","0 0 -1px red","0 #fff 1px",
                     "0 0 129px","0 0 1px 1px 1px","0 0 red blue","0 0 inset inset","0 0 url(x)",
                     "var(not-a-variable)","0 0 var(--a, url(x))","0 1px,0 1px,0 1px,0 1px,0 1px",
                     "0 0 1px -4097px","0 0 rgb(1, 2, 3","0 0.1px, ,2px 3px","0 0 0 2px evil()"})
        rejects([&]{quick_css::compile(base,std::string(".item{box-shadow:")+bad+"}");},"Invalid panel shadow");
    std::puts("PASS Quick CSS shadow lists, nested colors, viewport units and invalid declarations");
    const auto glyphs=quick_css::compile(base,R"CSS(
        :root{--glow:0 0 3px rgba(0,0,0,.7);--strength:.4}
        .row{text-shadow:var(--glow), 0 1px 1px rgb(0, 0, 0, var(--strength))}
        .name{text-shadow:-1px 0 black, 0 1px black, 1px 0 black, 0 -1px black!important}
        .name:hover{text-shadow:currentColor 1em .2rem}
        .name:active{text-shadow:none}
    )CSS");
    require(!glyphs.panelLimited && !glyphs.skipped && glyphs.panelSelectors==5 &&
            glyphs.panelCss.find("text-shadow:var(--glow), 0 1px 1px rgb(0, 0, 0, var(--strength))")!=std::string::npos &&
            glyphs.panelCss.find("0 -1px black!important;")!=std::string::npos &&
            glyphs.panelCss.find("text-shadow:none;")!=std::string::npos,"Text shadow declarations");
    for (auto bad : {"1px","inset 0 0 black","0 0 0 inset","1px 2px 0 0","0 0 -1px","0 0 33px",
                     "0 0 red green","0 0 10%","1px 1px url(x)","var(--missing, inset 1px 1px)",
                     "1px 0,1px 0,1px 0,1px 0,1px 0","0 0 1px blue, none"})
        rejects([&]{quick_css::compile(base,std::string(".item{text-shadow:")+bad+"}");},"Invalid text shadow");
    std::puts("PASS Quick CSS text shadows, variables, lists, reset and invalid declarations");
    const auto track=quick_css::compile(base,R"CSS(
        :root{--tracking:.06em}
        .label{letter-spacing:var(--tracking);text-overflow:ellipsis}
        .label:hover{letter-spacing:-.2px;text-overflow:clip}
        .label:active{letter-spacing:normal}
    )CSS");
    require(!track.panelLimited && !track.skipped &&
        track.panelCss.find("letter-spacing:var(--tracking)")!=std::string::npos &&
        track.panelCss.find("letter-spacing:-.2px")!=std::string::npos &&
        track.panelCss.find("text-overflow:clip")!=std::string::npos,"Panel tracking, variables and clipping");
    for (auto bad : {"letter-spacing:1px 2px","letter-spacing:12%","letter-spacing:url(foo)",
                     "text-overflow:fade","text-overflow:ellipsis clip"})
        rejects([&]{quick_css::compile(base,std::string(".item{")+bad+"}");},"Invalid letter spacing or overflow");
    const auto logicalBox=quick_css::compile(base,R"CSS(
        .entry{direction:rtl;position:absolute;inset:1px auto 3px 4px;inset-block:auto 0;
            inset-inline:calc(10% + 1px) 2px;inset-inline-end:-.5em;inset-block-start:0;
            border-inline:solid thin currentcolor;border-block-start:2px solid #ff7700;
            border-inline-color:#eee #fff;border-block-end-width:3px;
            border-start-end-radius:8px 3px;min-inline-size:24px;block-size:2rem}
    )CSS");
    require(!logicalBox.panelLimited && !logicalBox.skipped &&
        logicalBox.panelCss.find("inset:1px auto 3px 4px")!=std::string::npos &&
        logicalBox.panelCss.find("border-inline-color:#eee #fff")!=std::string::npos &&
        logicalBox.panelCss.find("border-start-end-radius:8px 3px")!=std::string::npos,
        "Logical insets, borders, sizing and corners");
    for (auto bad : {"inset:1px auto 3px 4px 5px","inset-inline:0 1px 2px","inset:autofoo",
            "inset-block-start:0 0","inset-right:7px","inset-block:calc(auto + 3px)",
            "border-inline-start-width:1px 2px","border-block-color:red blue green",
            "border-inline-end-style:solid solid","border-inline-not-start:none","border-start-left-radius:2px",
            "max-inline-size:auto","block-size:url(test)","direction:vertical-lr"})
        rejects([&]{quick_css::compile(base,std::string(".entry{")+bad+"}");},"Invalid logical box");
    const auto rings=quick_css::compile(base,R"CSS(
        :root{--ring:2px solid var(--ink, rgb(40 50 60 / 75%))}
        .field{outline:var(--ring);outline-color:currentColor!important;outline-offset:-1.5px}
        .field:hover{outline-width:thin;outline-style:solid}
        .field:active{outline:none}
    )CSS");
    require(!rings.panelLimited && !rings.skipped && rings.panelSelectors==4 &&
        rings.panelCss.find("outline:var(--ring)")!=std::string::npos &&
        rings.panelCss.find("outline-color:currentColor!important")!=std::string::npos &&
        rings.panelCss.find("outline-offset:-1.5px")!=std::string::npos &&
        rings.panelCss.find("outline:none;")!=std::string::npos,"Outline shorthand, variables and reset");
    for (auto bad : {"outline:solid solid","outline-width:thin medium","outline:solid -2px","outline-top:solid",
                     "outline-style:hidden","outline-color:red transparent","outline-color:url(foo)",
                     "outline-offset:2px 4px","outline-offset:50%","outline-style:3px","outline-color:var(--x,invalid)"})
        rejects([&]{quick_css::compile(base,std::string(".item{")+bad+"}");},"Invalid panel outline");
    const auto borders=quick_css::compile(base,R"CSS(
        :root{--edge:2px solid var(--ink, rgb(40 50 60 / 75%))}
        .item{border:var(--edge);border-color:currentColor transparent #abc rgba(1, 2, 3, .5);
            border-right:thick solid; border-left-color:#123!important;
            border-style:solid hidden none; border-bottom-width:0}
        .item:hover{border:none}
    )CSS");
    require(!borders.panelLimited && !borders.skipped && borders.panelSelectors==3 &&
            borders.panelCss.find("--edge:2px solid var(--ink")!=std::string::npos &&
            borders.panelCss.find("border-left-color:#123!important")!=std::string::npos &&
            borders.panelCss.find("border-color:currentColor transparent #abc rgba(")!=std::string::npos,
            "Border shorthand, functional colors, per-side cascade and hover rule");
    const auto artwork=quick_css::compile(base,R"CSS(
        :root{--tone:saturate(.5) hue-rotate(.5turn);--strength:60%}
        img{filter:var(--tone) grayscale(var(--strength,75%)) invert(.4) opacity(.5)}
        canvas{filter:sepia() contrast(calc(1 + .2)) brightness(125%);transition:filter .2s}
    )CSS");
    require(!artwork.skipped && !artwork.panelLimited && artwork.panelSelectors==3 &&
        artwork.panelCss.find("--tone:saturate(.5) hue-rotate(.5turn);")!=std::string::npos &&
        artwork.panelCss.find("filter:var(--tone) grayscale(var(--strength,75%))")!=std::string::npos,
        "Shared CSS image effects lost a list, variable or unit");
    for (auto bad:{"sepia() url(external)","blur(3px)","saturate(-2)","invert(20deg)","contrast(9)",
                  "var(--tone,url(external))","hue-rotate(50%)","brightness(var(--x,))",
                  "sepia() invert() invert() invert() invert() invert() invert() invert() invert()"})
        rejects([&]{quick_css::compile(base,std::string("img{filter:")+bad+"}");},"Invalid filter list");
    const auto textFlow=quick_css::compile(base,R"CSS(
        .row{margin-inline-start:-2px;margin-inline-end:1em;padding-inline-start:7px;padding-inline-end:var(--space);
             padding-block-start:2px;padding-block-end:3px;margin-block-start:1%;margin-block-end:4px;
             line-height:1.4;text-transform:capitalize;text-align:end}
        .row em{line-height:normal;text-align:start}
    )CSS");
    require(!textFlow.panelLimited && !textFlow.skipped && textFlow.panelSelectors==2 &&
        textFlow.panelCss.find("line-height:1.4;")!=std::string::npos &&
        textFlow.panelCss.find("padding-inline-end:var(--space);")!=std::string::npos &&
        textFlow.panelCss.find("text-transform:capitalize;")!=std::string::npos,
        "Logical longhands, inherited number, capitalization and horizontal flow");
    for (auto bad:{"line-height:-1","line-height:18","line-height:1.2.4","margin-inline-start:1px 2px",
                  "padding-block-end:-2px","padding-inline-top:3px","text-transform:title","text-align:auto"})
        rejects([&]{quick_css::compile(base,std::string(".item{")+bad+"}");},"Invalid logical spacing or line box");
    const auto corners=quick_css::compile(base,R"CSS(
        :root{--corners: 6px 2px 0 4px / 12px 3px}
        .item{border-radius:var(--corners);border-top-left-radius:5% 17px!important;
            border-bottom-right-radius:calc(20px / 2);border-top-right-radius:0}
    )CSS");
    require(!corners.panelLimited && !corners.skipped && corners.panelSelectors==2 &&
        corners.panelCss.find("border-radius:var(--corners)")!=std::string::npos &&
        corners.panelCss.find("border-top-left-radius:5% 17px!important")!=std::string::npos &&
        corners.panelCss.find("border-bottom-right-radius:calc(20px / 2)")!=std::string::npos,
        "CSS corner shorthand and per-axis lengths");
    for (auto bad : {"border-radius:1px 2px 3px 4px 5px","border-radius:12px /","border-radius:/ 4px",
                     "border-radius:2px / 4px / 6px","border-radius:1px -1px","border-top-right-radius:2px 8px 4px",
                     "border-top-left-radius:4px / 2px","border-bottom-left-radius:url(foo)","border-radius:var(radius)",
                     "border:2px 1px solid","border:none solid","border:solid red blue","border:solid -1px",
                     "border-right:solid 12%","border-width:solid","border-left-width:1px 3px",
                     "border-style:dotted","border-color:red green blue red blue","border-color:url(foo)",
                     "border-top-color:#000 solid","border-top:var(--broken, 1px broken)",
                     "border-color:var(color)","border-typo:solid","border-radius:solid","border-image:solid"}) {
        rejects([&]{quick_css::compile(base,std::string(".item{")+bad+"}");},"Invalid panel border");
    }
    std::string many;
    for (unsigned i=0;i<maxPanelSelectors;++i)
        many+=".unrelated-"+std::to_string(i)+" button{color:#123;opacity:.9;}";
    const auto full=quick_css::compile(base,many);
    require(!full.panelLimited && full.panelSelectors==maxPanelSelectors &&
            full.panelCss.size()>32768 && full.panelCss.find(".unrelated-1023 button")!=std::string::npos,
            "Full plugin sheet must keep the last selector");
    many+="button{color:#456;}";
    rejects([&]{quick_css::compile(base,many);},"Plugin selector budget");
    const auto limited=quick_css::compile(base,":root{--foreground:rgba(0,0,0,.05);--tone:#abc}"+many+":root{--accent:var(--tone)}");
    require(limited.panelLimited && limited.panelSelectors==2 && limited.panelCss.find("button")==std::string::npos &&
            limited.theme.colors[4]==RGB(170,187,204) && limited.theme.colors[6]==base.colors[6],
            "Large theme must preserve the root cascade without sending partial plugin selectors");
    {
        const auto keptExtensions=quick_css::compile(base,
            ":root{--tone:#abc;} .bd-action,button{color:var(--tone)}"
            "button:not(.vc-private),[title='.vc-fake']{color:red;}" + many +
            "@media (min-width:500px){.theme-dark #vc-panel:hover{padding:3px}}"
            ":root{--accent:#456}.bp-card{color:#eee}");
        require(keptExtensions.panelLimited && keptExtensions.extensionSelectors==3 && keptExtensions.panelSelectors==5 &&
            keptExtensions.panelCss.find("button")==std::string::npos && keptExtensions.panelCss.find("fake")==std::string::npos &&
            keptExtensions.panelCss.find(".bd-action{color:var(--tone);}")<keptExtensions.panelCss.find("#vc-panel:hover") &&
            keptExtensions.panelCss.find("@media")<keptExtensions.panelCss.find(".theme-dark #vc-panel:hover") &&
            keptExtensions.panelCss.find(".theme-dark #vc-panel:hover")<keptExtensions.panelCss.find("--accent:") &&
            keptExtensions.panelCss.find("--accent:")<keptExtensions.panelCss.find(".bp-card{color:#eeeeee;}") &&
            keptExtensions.panelCss.find(".bp-card{color:#eeeeee;}")!=std::string::npos,
            "Complete extension rules keep order, ancestry and media without extra selector arms");
        const auto attributes=quick_css::compile(base,many+R"CSS(
            [id^=bd-window-] button,[class ~= "vc-widget"],[class*=" bp-slot"]{padding:4px}
            [title="vc-widget"],[class*="vc-"],:not([class^=bd-]){margin:9px}
        )CSS");
        require(attributes.extensionSelectors==3 && attributes.panelCss.find("margin:")==std::string::npos &&
            attributes.panelCss.find("[id^=bd-window-] button")!=std::string::npos,
            "Add-on attributes need direct ID or class token boundaries");
        const auto standaloneExtension=quick_css::compile(base,many+".vc-ui{padding:3px;}");
        require(standaloneExtension.extensionSelectors==1 && standaloneExtension.panelSelectors==1 && standaloneExtension.panelCss==".vc-ui{padding:3px;}\n",
            "An add-on rule after the limit can stand on its own");
        // Large optional images must not force the native fallback to drop
        // earlier controls or report an artwork property that was omitted.
        const auto raster="url(data:image/png;base64,"+std::string(4096,'A')+")";
        require(quick_css::panel::value("--large",raster).empty() &&
            quick_css::panel::value("background-image",raster)==raster,
            "Large images must not displace the inherited variable budget");
        std::string pictures=":root{--tone:#aaa}"+many+".vc-widget{color:#abc}.vc-extra{background-size:cover}";
        for (unsigned i=0;i<10;++i)
            pictures+="button{color:#abc;background-image:url(\"data:image/png;base64,"+std::string(10240,'A')+
                "\");background-size:cover;background-repeat:no-repeat;padding:6px}";
        quick_css::Trace fitTrace;
        const auto withoutImages=quick_css::compile(base,pictures,quick_css::Target::importedTheme,false,&fitTrace);
        require(withoutImages.panelLimited && withoutImages.decorationsOmitted &&
            withoutImages.extensionSelectors==1 && withoutImages.controlSelectors==11 &&
            withoutImages.panelCss.find(".vc-widget{color:#aabbcc;}")!=std::string::npos &&
            withoutImages.panelCss.find("button{color:#aabbcc;padding:6px;}")!=std::string::npos &&
            withoutImages.panelCss.find("background-image")==std::string::npos &&
            fitTrace.panels.size()==withoutImages.panelSelectors &&
            fitTrace.panels.back().item.property=="color, padding",
            "Artwork fallback should preserve complete controls and accurate inspection rows");
        const auto smallTiles=quick_css::compile(base,many+
            ".vc-widget{color:#abc;background-size:cover}button{background-repeat:no-repeat}",
            quick_css::Target::importedTheme);
        require(smallTiles.panelLimited && !smallTiles.decorationsOmitted && smallTiles.extensionSelectors==1 &&
            smallTiles.controlSelectors==2 && smallTiles.panelCss.find("background-size:cover;")!=std::string::npos,
            "Retain panel backgrounds when they fit in a limited theme");
        const auto ordinary=quick_css::compile(base,":root{--tone:#aaa;}"+many+R"CSS(
            .theme-dark input:focus, .client-X .native, .vc-widget, [role="switch"]:checked {color:#246}
            [aria-label="id.test"]::before {content:"Editor"}
            [class^=client],:not(.client-X), #private, button:has(.client-X) {padding:18px}
            @media (min-width:400px){textarea::placeholder{color:#789}}
        )CSS",quick_css::Target::importedTheme);
        require(ordinary.panelLimited && ordinary.controlSelectors==5 && ordinary.extensionSelectors==1 &&
            ordinary.panelSelectors==7 && ordinary.panelCss.find(".client-X")==std::string::npos &&
            ordinary.panelCss.find("padding:18px")==std::string::npos &&
            ordinary.panelCss.find(".theme-dark input:focus,.vc-widget,[role=\"switch\"]:checked")!=std::string::npos &&
            ordinary.panelCss.find("textarea::placeholder")!=std::string::npos &&
            ordinary.panelCss.find("[aria-label=\"id.test\"]::before")!=std::string::npos,
            "Control fallback must keep the full selector, media and pseudo-element without unrelated app hooks");
        const auto native=quick_css::compile(base,":root{--tone:#123;}"+many+R"CSS(
            .theme-light input, .button_abc123:hover, .vc-toolbar, .unknown_abc123, .menu_10abcd {color:#f90}
            [class^="item__"]:focus, [class*=slider_] .barFill_aa103b {background:#777}
            .client-X .input_abc123,.item_123456:has(.unrelated_abc123),:not(#private) .header_abcdef,
            [class^=buttonBar_],.slider_abc12,.button_abcdef0,[class=menu_] {padding:13px}
            @media (min-width:500px) { .menu_abcdef > [class*="selected_"]::after {content:"ok"} }
            :root{--tone:#def;}
        )CSS",quick_css::Target::importedTheme);
        require(native.panelLimited && native.controlSelectors==7 && native.extensionSelectors==1 &&
            native.panelSelectors==10 && native.panelCss.find("padding:13px")==std::string::npos &&
            native.panelCss.find("unknown_")==std::string::npos &&
            native.panelCss.find(".theme-light input,.button_abc123:hover,.vc-toolbar,.menu_10abcd")!=std::string::npos &&
            native.panelCss.find("[class^=\"item__\"]:focus")!=std::string::npos &&
            native.panelCss.find(".menu_abcdef > [class*=\"selected_\"]::after")!=std::string::npos &&
            native.panelCss.find(".barFill_aa103b")<native.panelCss.find("--tone:#ddeeff"),
            "Large themes retain matching native component roles, complete context, groups and source order");
        const auto hosted=quick_css::compile(base,":root{--tone:#fff;}"+many+R"CSS(
            .platform-win.visual-refresh #app-mount .lookFilled_abc123.colorBrand_abc123,
            .theme-amoled [class^="option_"],.tabBar_abc123 .item_abcdef,
            .content_abc123 > [class*="searchBar_"]{color:var(--tone)}
            .platform-osx .lookFilled_abc123,#other .option_abc123,
            .colorBrand_abc123:not(.unknown_abc123){margin:91px}
        )CSS",quick_css::Target::importedTheme);
        require(hosted.panelLimited && hosted.controlSelectors==5 &&
            hosted.panelCss.find("button{color:#445566;")!=std::string::npos &&
            hosted.panelCss.find(".platform-win.visual-refresh #app-mount .lookFilled_abc123.colorBrand_abc123")!=std::string::npos &&
            hosted.panelCss.find("margin:91px")==std::string::npos,
            "Only supported platform selectors and full native control chains survive the theme budget");
        std::string projected=":root{--accent:#123;}.vc-original{color:red}button{padding:4px}";
        for (unsigned i=0;i<maxPanelSelectors;++i)
            projected+=".button_abc123[tabindex='"+std::to_string(i)+"']{opacity:.7}";
        const auto fullRoles=quick_css::compile(base,projected,quick_css::Target::importedTheme);
        require(fullRoles.panelLimited && fullRoles.controlSelectors==1 && fullRoles.extensionSelectors==1 &&
            fullRoles.panelSelectors==3 && fullRoles.panelCss.find("tabindex")==std::string::npos &&
            fullRoles.panelCss.find("button{padding:4px")!=std::string::npos &&
            fullRoles.panelCss.find(".vc-original")!=std::string::npos,
            "Over-budget native roles cannot displace existing generic controls and add-on styles");
        std::string variants=":root{--tone:#123;}.bd-original{color:red}button{padding:4px}.button_abc123{opacity:.5}";
        for (unsigned i=0;i<maxPanelSelectors;++i)
            variants+=".lookFilled_abc123[tabindex='"+std::to_string(i)+"']{opacity:.7}";
        const auto fullVariants=quick_css::compile(base,variants,quick_css::Target::importedTheme);
        require(fullVariants.panelLimited && fullVariants.controlSelectors==2 && fullVariants.extensionSelectors==1 &&
            fullVariants.panelSelectors==4 && fullVariants.panelCss.find("tabindex")==std::string::npos &&
            fullVariants.panelCss.find(".button_abc123{opacity:.5")!=std::string::npos &&
            fullVariants.panelCss.find(".bd-original")!=std::string::npos,
            "Optional visual variants cannot evict core component rules");
        std::string saturated=":root{--accent:#123;}.bd-original{color:red}";
        for (unsigned i=0;i<maxPanelSelectors;++i) saturated+="button[tabindex='"+std::to_string(i)+"']{opacity:.7}";
        const auto safe=quick_css::compile(base,saturated,quick_css::Target::importedTheme);
        require(safe.panelLimited && !safe.controlSelectors && safe.extensionSelectors==1 &&
            safe.panelSelectors==2 && safe.panelCss.find("tabindex")==std::string::npos &&
            safe.panelCss.find(".bd-original")!=std::string::npos,
            "Oversize control rules must leave the entire add-on fallback in place");
        std::string excess;
        for (unsigned i=0;i<maxPanelSelectors;++i) excess+=".bd-extension-"+std::to_string(i)+"{opacity:.5}";
        const auto overExtensions=quick_css::compile(base,":root{--accent:#123}"+excess);
        require(overExtensions.panelLimited && !overExtensions.extensionSelectors && overExtensions.panelSelectors==1 &&
            overExtensions.panelCss==":root{--accent:#112233;}\n","Never truncate an extension sheet to fit");
    }
    {
        const auto source=root/L"Decoration budget.theme.css";
        const std::string first=".first{color:#345;}\n";
        const std::string badge="@media (min-width:360px){.item:empty::before{content:'';width:8px;height:8px;}}\n";
        const std::string middle=":root{container-name:p;--set:on;--tint:#abc;}"
            "@container p style(--set:on){.second{opacity:.5;}}";
        const std::string last=".last{padding:6px;}\n";
        auto theme=preset(0);
        theme.quickCss=".own::after{content:'ok';}\n";
        const auto apply=[&](const std::string& text) {
            write(source,text);
            theme.layers={{theme_library::imported(theme_source::read(source)),true}};
            return quick_css::compileProfile(theme);
        };
        const auto compact=apply(".a,.a,:is(.a,.b),.b, :is(.a,.b) {color:red;} .a{color:blue;}");
        require(compact.panelSelectors==5 && compact.panelCss.find(".a,:is(.a,.b),.b{color:#ff0000;}\n.a{color:#0000ff;}")!=std::string::npos,
            "Repeated theme arms consumed a slot, split a function, or collapsed separate cascade rules");
        const auto fit=apply(first+badge+middle+last);
        const auto& all=fit.panelCss;
        require(!fit.panelLimited && !fit.decorationsOmitted && fit.panelSelectors==6 &&
            all.find(".first")<all.find("@media (min-width:360px)") &&
            all.find(".item:empty::before")<all.find(":root") && all.find(":root")<all.find(".second") &&
            all.find(".second")<all.find(".last") && all.find(".last")<all.find(".own::after"),
            "Decorations and container styles changed order");
        std::string fullDecorated=first+badge;
        for (unsigned n=0;n<maxPanelSelectors-5;++n) fullDecorated+=".extra"+std::to_string(n)+"{padding:2px;}";
        const auto clipped=apply(fullDecorated+middle+last);
        require(!clipped.panelLimited && clipped.decorationsOmitted && clipped.panelSelectors==maxPanelSelectors &&
            clipped.panelCss.find(".item:empty")==std::string::npos &&
            clipped.panelCss.find(".first")<clipped.panelCss.find(".second") &&
            clipped.panelCss.find(".last")<clipped.panelCss.find(".own::after") &&
            clipped.panelCss.find(".own::after")!=std::string::npos,"One decoration displaced ordinary styles");
        const auto view=theme_report::inspect(theme);
        require(view.selectorCount==maxPanelSelectors && view.selectors.size()==maxPanelSelectors &&
            view.selectors[0].name==L".first" && view.selectors[1].name==L".extra0" &&
            view.selectors.back().name==L".own::after" && view.sheet==panel_inspection::revision(clipped.panelCss),
            "Decoration omission shifted live inspection positions");
        const auto fullBars=apply("::-webkit-scrollbar-thumb{background:red}"+fullDecorated+middle+last);
        require(fullBars.decorationsOmitted && fullBars.panelCss==clipped.panelCss &&
            fullBars.panelSelectors==clipped.panelSelectors,
            "Scrollbar decoration displaced existing styles or personal CSS");
        const auto nearLimit=fullDecorated.substr(0,fullDecorated.rfind(".extra"));
        const auto rounded=apply(nearLimit+".round{border-radius:2px 8px;}"+middle+last);
        require(!rounded.panelLimited && rounded.decorationsOmitted && rounded.panelSelectors==maxPanelSelectors &&
            rounded.panelCss.find(".round")==std::string::npos &&
            rounded.panelCss.find(".item:empty")!=std::string::npos && rounded.panelCss.find(".own::after")!=std::string::npos,
            "An optional corner rule displaced generated content or Quick CSS");
        const auto inspected=theme_report::inspect(theme);
        require(inspected.selectorCount==maxPanelSelectors && inspected.selectors.size()==maxPanelSelectors &&
            inspected.selectors[1].name==L".item:empty::before" && inspected.selectors.back().name==L".own::after" &&
            inspected.sheet==panel_inspection::revision(rounded.panelCss),"Incorrect inspector order after trimming corners");
        const auto nested=apply(".tile{border-radius:5px 10px;& .child{padding:1px;}color:#fff;}");
        require(!nested.decorationsOmitted && nested.panelSelectors==4 &&
            nested.panelCss.find("border-radius:")<nested.panelCss.find(".tile .child") &&
            nested.panelCss.find(".tile .child")<nested.panelCss.find("color:#fff"),"Mixed rule order changed");
        // The full cascade is one byte over, but all the declarations
        // still fit when the optional final semicolons are omitted.
        const auto ordinary=apply(first+last);
        const std::string prefix=".stamp:after{content:'",suffix="';}\n";
        constexpr unsigned blocks=224;
        const size_t available=maxPanelCssBytes+1-ordinary.panelCss.size()-blocks*(prefix.size()+suffix.size());
        std::string packedSource=first;
        for (unsigned n=0;n<blocks;++n)
            packedSource+=prefix+std::string(available/blocks+(n<available%blocks),'x')+suffix;
        const auto packed=apply(packedSource+last);
        require(!packed.panelLimited && !packed.decorationsOmitted &&
            packed.panelSelectors==ordinary.panelSelectors+blocks && packed.panelCss.size()==maxPanelCssBytes+1-blocks &&
            packed.panelCss.starts_with(".first{") && packed.panelCss.ends_with(ordinary.panelCss.substr(ordinary.panelCss.find(".last{"))),
            "A removable declaration terminator displaced an entire imported style group");
        std::string large=first;
        for (unsigned n=0;n<250;++n) large+=".stamp:after{content:'"+std::string(410,'x')+"';}";
        const auto bytes=apply(large+last);
        require(bytes.decorationsOmitted && !bytes.panelLimited && bytes.panelSelectors==3 &&
            bytes.panelCss.find(".stamp")==std::string::npos && bytes.panelCss.find(".own::after")!=std::string::npos,
            "A byte overflow partially applied decorations or dropped Quick CSS");
        std::cout << "PASS imported decoration priority, media order, counters and byte limit\n";
    }

    {
        const auto source=root/L"Large original.theme.css";
        const std::string original=".bd-first, .unrelated {color:#345;}\n:root{--tone:#abc;}\n"+many+
            "\n@media (min-width:400px){ .vc-thing:hover {opacity:.8;} }\n";
        write(source,original);
        auto theme=preset(0);
        theme.layers={{theme_library::imported(theme_source::read(source)),true}};
        theme.quickCss=".my-widget, input::placeholder{color:#123;}\n"
            ":root{--tone:#678;}\n"
            "@media (min-width:420px){button{color:var(--tone)}}\n"
            ".bd-personal{padding:5px;}";
        const auto kept=quick_css::compileProfile(theme);
        require(kept.panelLimited && kept.extensionSelectors==2 && kept.quickSelectors==4 &&
            kept.controlSelectors==1 && kept.panelSelectors==9 && kept.panelCss.find(".unrelated")==std::string::npos &&
            kept.panelCss.find(".bd-first")<kept.panelCss.find("--tone:#aabbcc") &&
            kept.panelCss.find("--tone:#aabbcc")<kept.panelCss.find(".vc-thing:hover") &&
            kept.panelCss.find(".vc-thing:hover")<kept.panelCss.find(".my-widget") &&
            kept.panelCss.find(".my-widget")<kept.panelCss.find("--tone:#667788") &&
            kept.panelCss.find("--tone:#667788")<kept.panelCss.find("button{color:var(--tone)") &&
            kept.panelCss.find("button{color:var(--tone)")<kept.panelCss.find(".bd-personal") &&
            kept.panelCss.find(".bd-personal")==kept.panelCss.rfind(".bd-personal") &&
            read(source)==original,"Large theme must preserve all supported personal rules, once and in order");
        const auto view=theme_report::inspect(theme);
        require(view.selectorCount==9 && view.selectors.size()==9 &&
            view.sheet==panel_inspection::revision(kept.panelCss) &&
            view.selectors[0].name==L".bd-first" && view.selectors[1].name==L":root" &&
            view.selectors[2].name==L"button" && view.selectors[3].name==L".vc-thing:hover" &&
            view.selectors[4].name==L".my-widget" && view.selectors[5].name==L"input::placeholder" &&
            view.selectors[6].name==L":root" && view.selectors[7].name==L"button" &&
            view.selectors[8].name==L".bd-personal" && view.selectors[8].line==4 &&
            view.selectors[8].destination==theme_report::Destination::css,
            "A dropped selector shifted the worker's inspection counters");
        theme.quickCss=":root{container-name: p; --mode:on;}\n"
            "@container p style(--mode: off) { .off {padding:6px} }"
            "@container p style(--mode: on) { .on {padding:6px} }";
        const auto conditional=quick_css::compileProfile(theme);
        require(conditional.panelLimited && conditional.quickSelectors==1 &&
            conditional.panelCss.find(".on{")!=std::string::npos && conditional.panelCss.find(".off{")==std::string::npos,
            "Inactive conditions leaked into the personal fallback");
        theme.useQuickCss=false;
        const auto disabled=quick_css::compileProfile(theme);
        require(!disabled.quickSelectors && disabled.extensionSelectors==2 &&
            disabled.panelCss.find(".on{")==std::string::npos,"Disabled personal rules survived fallback");
        theme.useQuickCss=true;
        theme.quickCss=many+".vc-late{padding:4px;}";
        const auto oversized=quick_css::compileProfile(theme);
        require(!oversized.quickSelectors && oversized.extensionSelectors==3 &&
            oversized.panelCss.find(".unrelated")==std::string::npos &&
            oversized.panelCss.find(".vc-late")!=std::string::npos,"Oversize personal rules lost extension fallback");

        std::string extra=":root{--tone:#111;}";
        for (unsigned i=0;i<maxPanelSelectors-1;++i) extra+=".bd-extension-"+std::to_string(i)+"{opacity:.5}";
        const auto crowded=root/L"Full add-on stylesheet.theme.css";
        write(crowded,extra);
        theme.layers={{theme_library::imported(theme_source::read(crowded)),true}};
        theme.quickCss=".one,.two{color:red}";
        const auto personal=quick_css::compileProfile(theme);
        require(personal.panelLimited && personal.quickSelectors==2 && !personal.extensionSelectors &&
            personal.panelSelectors==3 && personal.panelCss.find(".bd-extension")==std::string::npos &&
            personal.panelCss.find(".one,.two")!=std::string::npos,
            "An imported sheet crowded out a small personal rule");
    }
    std::string heavy;
    for (int i=0;i<270;++i) heavy+="."+std::string(350,'x')+"{color:red;opacity:1;}";
    const auto overflow=quick_css::compile(base,heavy+":root{--accent:#123;}");
    require(overflow.panelLimited && overflow.panelSelectors==1 && overflow.panelCss==":root{--accent:#112233;}\n",
            "Excess bytes must drop all element rules and keep the complete root");
    model.save(base);
    const auto cssPath = dir / L".local/native/themes/betterphoenix.theme.css";
    const auto saved = read(cssPath);
    const auto restored = model.load();
    require(restored.colors == base.colors && restored.quickCss == base.quickCss, "Quick CSS should preserve the source and base palette");
    require(saved.find("--bg-primary: #aabbcc") != std::string::npos, "Quick CSS must reach the renderer contract");
    for (const auto* bad : {":root{--accent:#123", "}", ":root{--accent:var(--accent);}", "@import url('https://example.invalid');",
                            ":root{--foreground:var(--not-here);--accent:#abc}", ":root{--accent:#1234;}", ":root{--accent:rgba(1,2,3,0.5);}", ".foo{color:;}", ".foo{color:bogus;}", ".foo{color:#123", ".x:not(.y,:unsupported){color:#eee;}"}) {
        base.quickCss = bad;
        rejects([&]{ model.save(base); }, "Unsupported CSS");
        require(read(cssPath) == saved && model.load().quickCss == restored.quickCss, "Invalid CSS must preserve the last good revision");
    }
    base.quickCss.clear();
    model.save(base);
    require(model.load().quickCss.empty() && read(cssPath) != saved, "Removing CSS should restore the base theme");
}

void testThemeSharing(const fs::path& root) {
    const auto dir = root / L"Reading while switching themes";
    fs::create_directories(dir);
    Model model(dir);
    auto theme = model.load();
    const auto source = dir / L"layer.theme.css";
    write(source, ".custom{color:#28cf86}");
    theme.layers = {{theme_library::imported(theme_source::read(source)), false}};
    theme.quickCss = ":root{--accent:#123456}";
    model.save(theme);
    const auto local = dir / L".local";
    const auto file = local / L"themes.json";
    const auto denyRename = [&] {
        HANDLE reader = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        require(reader != INVALID_HANDLE_VALUE, "Open a theme reader without rename sharing");
        return reader;
    };
    // An external viewer or an older manager can hold a short read. The
    // publication should finish once the handle closes, without user action.
    auto reader = denyRename();
    std::jthread release([reader] { Sleep(24); CloseHandle(reader); });
    theme.quickCss = ":root{--accent:#456789}";
    theme.name = L"Saved after sharing";
    theme.layers[0].enabled = true;
    model.save(theme);
    release.join();
    require(model.load().name == theme.name && model.load().quickCss == theme.quickCss,
            "Save did not outlast a brief locked reader");

    // With a persistent reader, every earlier file must roll back. No
    // temporary sibling or new renderer revision may escape the transaction.
    const std::vector<fs::path> files{local / L"quick.css", file, local / L"theme.json",
        local / L"native/config.json", local / L"native/themes/betterphoenix.theme.css"};
    std::vector<std::string> before;
    for (const auto& path : files) before.push_back(read(path));
    reader = denyRename();
    theme.quickCss = ":root{--accent:#abcdef}";
    theme.name = L"Unsaved";
    theme.layers[0].enabled = false;
    std::string detail;
    try { model.save(theme); }
    catch (const std::exception& error) { detail = error.what(); }
    CloseHandle(reader);
    require(detail.find("themes.json") != std::string::npos && detail.find("in use") != std::string::npos,
            "A locked save must identify the file in use. Got " + detail);
    for (size_t i = 0; i < files.size(); ++i)
        require(read(files[i]) == before[i], "A failed save left a partial theme revision");
    for (const auto& item : fs::recursive_directory_iterator(local))
        require(item.path().extension() != L".tmp", "Leaked temporary theme file");
    model.save(theme);
    require(model.load().name == theme.name, "Save could not recover after the file was released");
    // A name-only save must leave the locked, unchanged library in place.
    reader = denyRename();
    theme.name = L"Name only";
    try { model.save(theme); }
    catch (...) { CloseHandle(reader); throw; }
    CloseHandle(reader);
    require(model.load().name == theme.name, "Unchanged library prevented an unrelated save");
    std::puts("PASS concurrent theme reader, bounded retry, unchanged files, rollback and recovery");
}

void testStartLink(const fs::path& root) {
    using Link=bp::setup::StartLink;
    const auto menu=root/L"Test programs";
    const auto one=root/L"Application A"/L"betterphoenix.exe";
    const auto two=root/L"Application B"/L"betterphoenix.exe";
    const auto file=menu/L"Discord with BetterPhoenix.lnk";
    fs::create_directory(menu);
    write(one,"non-executable fixture");
    write(two,"other copy");
    Link owner(menu,one),other(menu,two);
    require(Link::portable(one,root).status()==Link::Status::unavailable,"Unpackaged workspace shortcut");
    require(owner.status()==Link::Status::absent && !fs::exists(file),"Shortcut must be opt-in");
    require(owner.install() && fs::is_regular_file(file),"Create an actual Windows shortcut");
    const auto bytes=read(file);
    require(owner.status()==Link::Status::installed && owner.install() && read(file)==bytes,
        "Repair leaves an existing owned shortcut untouched");
    require(other.status()==Link::Status::unavailable && !other.install() && !other.remove() && read(file)==bytes,
        "One installation cannot replace or uninstall another copy");
    {
        Microsoft::WRL::ComPtr<IShellLinkW> shell;
        Microsoft::WRL::ComPtr<IPersistFile> saved;
        wchar_t path[MAX_PATH]{},arguments[256]{};
        require(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&shell))) &&
            SUCCEEDED(shell.As(&saved)) && SUCCEEDED(saved->Load(file.c_str(),STGM_READ)) &&
            shell->GetPath(path,MAX_PATH,nullptr,SLGP_RAWPATH)==S_OK && fs::equivalent(one,path) &&
            SUCCEEDED(shell->GetArguments(arguments,256)) && !*arguments,"Windows can read the regular launch target");
        require(SUCCEEDED(shell->SetArguments(L"--setup")) && SUCCEEDED(saved->Save(file.c_str(),TRUE)),
            "Edit the fixture shortcut");
    }
    require(!owner.install() && !owner.remove() && fs::exists(file),"Keep a user-edited shortcut");
    write(file,"user file");
    require(!owner.install() && !owner.remove() && read(file)=="user file","Leave unrelated files alone");
    write(file,bytes);
    require(owner.remove() && !fs::exists(file) && owner.remove() && read(one)=="non-executable fixture",
        "Uninstall removes only the matching shortcut");
    std::puts("PASS opt-in Start menu link, normal launch, repair, collision, user edits and removal");
}

void testSettingsPalette() {
    using namespace bp::settings;
    bp::PanelAppearance theme{};
    require(palette(theme)==Palette{},"Default native settings colors");
    theme.hasColors=1;
    theme.colors={0x0c0a18,0x13121b,0x161522,0x262334,0x7cffea,0x78698c,0xfaffff,0xd9d7ed};
    require(palette(theme)==Palette{},"No custom colors means no palette change");
    theme.custom=255;
    const auto picked=palette(theme);
    require(picked.background==RGB(22,21,34) && picked.card==RGB(38,35,52) &&
            picked.accent==RGB(124,255,234) && picked.text==RGB(250,255,255),"Theme RGB channel order");
    theme.alpha[2]=0;
    require(palette(theme).background==Palette{}.background,"Transparent panels need an opaque fallback");
    theme.alpha[2]=255;
    theme.colors[2]=0xf8fafb;
    auto light=palette(theme);
    require(light.background==RGB(248,250,251) && contrast(light.background,light.text)>=4.5,
        "Light themes keep a readable text color");
    // A mixture of light, dark, matching and translucent input roles.
    unsigned seed=317;
    for (int i=0;i<160;++i) {
        for (size_t slot=0;slot<theme.colors.size();++slot) {
            seed=1664525u*seed+1013904223u;
            theme.colors[slot]=seed>>8;
            theme.alpha[slot]=static_cast<unsigned char>(slot<4 && i%2 ? seed : 255);
        }
        if (i%3==0) theme.colors[6]=theme.colors[4]=theme.colors[2];
        const auto p=palette(theme);
        bool readable=contrast(p.onAccent,p.accent)>=4.5 && contrast(p.onAccent,p.primaryPressed)>=4.5;
        for (auto bg:{p.background,p.card,p.control,p.selected,p.nav,p.pressed,p.sidebar,p.well})
            for (auto fg:{p.text,p.muted,p.accent,p.secondary,p.success,p.error})
                readable=readable && contrast(bg,fg)>=4.5;
        require(readable,"Low-contrast palette recovery");
    }
    theme.custom=0;
    require(palette(theme)==Palette{},"Removing a theme restores the settings colors");
    std::puts("PASS native settings colors, light and dark, contrast fallback, alpha and reset");
}

void testPersonalColors(const fs::path& root) {
    const auto dir=root/L"Personal colors", file=root/L"Source colors.theme.css";
    const std::string original=":root{--bg-primary:#ffffff80;--text-normal:#facade!important;}\n"
        ".sidebar__7f901{background-color:#345678;}\n"
        ".colorBrand_a45bb6.lookFilled_c0f0a0{background:linear-gradient(#ff0000,#0000ff);}";
    write(file,original);
    fs::create_directories(dir);
    Model model(dir);
    auto theme=preset(0);
    const auto defaults=theme.colors;
    require(serializeTheme(theme).find("colorOverrides")==std::string::npos &&
        !parseTheme(serializeTheme(theme)).overrideMask(),"Empty color preferences changed legacy profiles");
    theme.layers={{theme_library::imported(theme_source::read(file)),true}};
    theme.quickCss=":root{--border-subtle:#12345655;--text-muted:#123456;}\n";
    const auto css=quick_css::compileProfile(theme);
    require(css.mapped==6 && css.activeCssColors()==6 && css.blended==1 && css.sampledAccent &&
        css.colorSheets[1]==1 && css.colorSheets[2]==1 && css.colorSheets[4]==1 && css.colorSheets[6]==1 &&
        !css.colorSheets[5] && !css.colorSheets[7] && css.alpha[5]==0x55,
        "Wrong source for library surfaces, projected gradient or Quick CSS");
    theme.colorOverrides[2]=RGB(0x21,0x43,0x65);
    theme.colorOverrides[4]=RGB(0,0,0);
    theme.colorOverrides[5]=RGB(0x16,0x33,0x55);
    require(theme.overrideMask()==0x34,"Black must be a valid personal color");
    {
        Theme trial=theme;
        trial.cssMode=L"darker";
        trial.quickCss=".theme-dark{--text-muted:#567;} .theme-light{--text-muted:#abc;}"
                       ".theme-darker{--text-muted:#111;} .theme-midnight{--text-muted:#222;}";
        const auto saved=serializeTheme(trial);
        const auto modes=theme_report::compareModes(trial);
        require(modes.comparing && modes.initial==2 && modes.rows.size()==4 &&
                modes.rows[2].name.find(L"Current")!=std::wstring::npos &&
                modes.rows[2].detail.find(L"(custom)")!=std::wstring::npos,
                "Missing mode or personal colors in theme comparison");
        const std::array<COLORREF,4> muted={RGB(85,102,119),RGB(170,187,204),RGB(17,17,17),RGB(34,34,34)};
        for (unsigned i=0;i<4;++i) {
            auto copy=trial;
            copy.cssMode=theme_report::modes[i];
            const auto compiled=quick_css::compileProfile(copy);
            require(modes.rows[i].destination==theme_report::Destination::mode && modes.palettes[i] &&
                    (*modes.palettes[i])[7]==muted[i] && (*modes.palettes[i])[4]==RGB(0,0,0) &&
                    *modes.palettes[i]==compiled.theme.colors,
                    "Mode comparison diverged from Save");
        }
        require(serializeTheme(trial)==saved,"Comparison mutated the working profile");
        trial.quickCss=".theme-midnight{--tone:1px;}:root{--text-muted:var(--tone,#123456);}";
        const auto mixed=theme_report::compareModes(trial);
        require(mixed.palettes[0] && mixed.palettes[1] && mixed.palettes[2] && !mixed.palettes[3] &&
                !*mixed.rows[3].action(),"Invalid mode disabled other choices or exposed an invalid action");
        trial.quickCss="https://example.com/theme.css";
        const auto unapproved=theme_report::compareModes(trial);
        for (const auto& row:unapproved.rows)
            require(!*row.action() && row.detail.find(L"Review")!=std::wstring::npos,
                    "Mode comparison accepted a link without approval");
        trial.useQuickCss=false;
        const auto off=theme_report::compareModes(trial);
        require(off.palettes[3] && *off.palettes[3]==quick_css::compileProfile(trial).theme.colors,
                "Disabled Quick CSS changed a preview");
    }
    const auto pinned=quick_css::compileProfile(theme);
    require(pinned.activeCssColors()==3 && pinned.mapped==6 && pinned.nativeColor(2).hex()=="#214365" &&
        !pinned.blended && !pinned.sampledAccent && pinned.alpha[5]==255 &&
        pinned.nativeColor(4).hex()=="#000000" && pinned.theme.colors[6]==css.theme.colors[6] &&
        theme.colors==defaults && pinned.panelCss.find("--control-primary-background-default:linear-gradient(")==std::string::npos,
        "A personal color failed to replace the intended role");
    const auto report=theme_report::inspect(theme);
    require(report.rows.at(4).destination==theme_report::Destination::appearance &&
        report.rows.at(4).value==L"#000000" && report.rows.at(4).source==L"Custom" &&
        report.rows.at(5).detail.find(L"Restore colors")!=std::wstring::npos &&
        report.rows.at(7).destination==theme_report::Destination::css,
        "The color report attributed a custom choice to a stylesheet");
    model.save(theme);
    auto reopened=model.load();
    const auto saved=dir/L".local/native/themes/betterphoenix.theme.css";
    const auto exported=model.exportTheme(reopened);
    require(reopened.colors==defaults && reopened.colorOverrides==theme.colorOverrides &&
        reopened.quickCss==theme.quickCss && reopened.layers.at(0).source->original==original && read(file)==original &&
        read(saved).find("--bg-primary: #214365;")!=std::string::npos &&
        read(exported/L"themes/betterphoenix.theme.css").find("--bg-primary: #214365;")!=std::string::npos,
        "Saved profile, CSS sources and resolved export disagree");
    reopened.colorOverrides[5].reset();
    require(quick_css::compileProfile(reopened).alpha[5]==0x55 && reopened.overrideMask()==0x14,
        "Restoring one border failed to preserve its alpha or changed another slot");
    reopened.layers.front().enabled=false;
    const auto standalone=quick_css::compileProfile(reopened);
    require(standalone.nativeColor(4).hex()=="#000000" && standalone.activeCssColors()==2,
        "A library toggle discarded a personal color");
    reopened.layers.front().enabled=true;
    reopened.colorOverrides={};
    model.save(reopened);
    const auto restored=quick_css::compileProfile(model.load());
    require(restored.theme.colors==css.theme.colors && restored.alpha==css.alpha && restored.panelCss==css.panelCss &&
        restored.sampledAccent && restored.blended==css.blended && read(file)==original,
        "Restore did not recover the original gradient, panel colors or source");
    for (const auto value:{"null","[]","{\"accent\":true}","{\"accent\":\"#xyzxyz\"}","{\"extra\":\"#123456\"}"}) {
        auto invalid=serializeTheme(reopened);
        invalid.insert(1,"\"colorOverrides\":"+std::string(value)+",");
        rejects([&]{parseTheme(invalid);},"Invalid saved color choice");
    }
    reopened.colorOverrides[2]=0xff000000;
    rejects([&]{model.save(reopened);},"Invalid personal color flags");
    require(!model.load().overrideMask(),"A rejected save changed the profile");
    std::puts("PASS personal colors theme sources CSS gradient alpha single restore save export and invalid values");
}

void testImportedTokens(const fs::path& root) {
    auto model=preset(0);
    const auto animations=quick_css::compile(model,R"CSS(
        @keyframes Fade { from, 100% {opacity:.25} 50% {opacity:1;transform:translateY(3px)}
            120% {opacity:.6} 75% {background-image:url(https://example.org/never.png);--accent:#bad} }
        .indicator {animation: Fade 900ms ease-in-out -200ms infinite; animation-direction:alternate}
        @media (prefers-reduced-motion: reduce) { .indicator {animation: none;} }
    )CSS");
    require(animations.panelCss.find("@keyframes Fade{")!=std::string::npos &&
            animations.panelCss.find("transform:translateY(3px);")!=std::string::npos &&
            animations.panelCss.find("animation:Fade 900ms ease-in-out -200ms infinite;")!=std::string::npos &&
            animations.panelCss.find("120%")==std::string::npos && animations.panelCss.find("https:")==std::string::npos &&
            animations.panelCss.find("--accent:#bad")==std::string::npos && animations.skipped,
            "Compiled keyframes should retain bounded paint declarations only");
    require(quick_css::panel::value("animation","url(https://example.org)").empty() &&
            quick_css::panel::value("animation","x 1s;opacity:0").empty(),"Unsafe animation value");
    rejects([&]{quick_css::compile(model,"@keyframes Bad{to{opacity:0}");},"Unclosed keyframes");
    const auto scope=R"CSS(
        :root:root { --background-secondary-alt: #123; }
        :root { --background-secondary-alt: #fff; --modal-background:#456; --text-brand:#024; }
        .visual-refresh .theme-dark:not(.custom-user-profile-theme) {
            --interactive-normal:#789; --channels-default:#abc; --text-brand:#def;
        }
        html.platform-win.visual-refresh.theme-dark { --border-faint:#369; }
        .theme-light { --text-brand:#237; }
        .visual-refresh .theme-amoled:not(.custom-user-profile-theme) { --text-brand:#345; }
        .theme-dark:not(.unknown) { --chat-background:#f00; }
        .visual-refresh .theme-dark .channel { --chat-background:#0f0; }
        .theme-dark:hover { --chat-background:#00f; }
    )CSS";
    auto imported=[&](const wchar_t* mode) {
        auto base=preset(0);
        base.cssMode=mode;
        return quick_css::compile(base,scope,quick_css::Target::importedTheme);
    };
    {
        using quick_css::syntax::rootMatch;
        constexpr auto midnight=".theme-midnight";
        require(rootMatch(".theme-dark.theme-darker",".theme-darker")==201 &&
                rootMatch(".theme-dark.theme-midnight",midnight)==201 &&
                rootMatch(".visual-refresh .theme-dark.theme-midnight",midnight)==301 &&
                rootMatch(".theme-dark[class~='theme-midnight']",midnight)==201 &&
                rootMatch("[class~='theme-dark']",midnight)==101 &&
                rootMatch(".theme-amoled",midnight)==101 &&
                rootMatch(".theme-darker:not(.custom-theme-background)",".theme-darker")==201 &&
                !rootMatch(".theme-darker:not(.theme-dark)",".theme-darker") &&
                !rootMatch(".theme-dark:not(.theme-darker,.theme-midnight)",midnight) &&
                !rootMatch(".theme-dark:not(.unknown-profile)",midnight) &&
                !rootMatch(".theme-dark.theme-midnight",".theme-light") &&
                !rootMatch(".theme-dark .theme-midnight",midnight),
                "Incorrect scheme, mode or layout matching on the document");
        auto darkMode=preset(0);
        darkMode.cssMode=L"midnight";
        const auto combined=quick_css::compile(darkMode,R"CSS(
            .theme-dark { --accent-color:#123; --text-normal:#cde; }
            .theme-dark.theme-midnight { --accent-color:#456; }
            .theme-dark { --accent-color:#789; }
            .theme-dark:not(.theme-midnight) { --text-normal:#d00; }
            .theme-light { --text-normal:#eef; }
            .theme-dark.theme-midnight .chatContent_23bcde { background-color:#234; }
        )CSS");
        require(combined.nativeColor(4).hex()=="#445566" && combined.nativeColor(6).hex()=="#ccddee" &&
                combined.nativeColor(2).hex()=="#223344","Dark scheme inheritance, specific mode or surface projection");
    }
    const auto dark=imported(L"dark");
    require(dark.nativeColor(1).hex()=="#112233" && dark.nativeColor(3).hex()=="#445566" &&
            dark.nativeColor(4).hex()=="#ddeeff" && dark.nativeColor(5).hex()=="#336699" &&
            dark.nativeColor(6).hex()=="#778899" && dark.nativeColor(7).hex()=="#aabbcc",
            "Community classes, specificity and alternative token families");
    require(!(dark.mappedColors & (1u<<2)) && imported(L"midnight").nativeColor(4).hex()=="#334455" &&
            !(imported(L"light").mappedColors & (1u<<6)), "Profile and theme scopes must stay isolated");
    const auto explicitColor=quick_css::compile(model,
        ":root{--text-brand:#111;--brand-500:#222;--border-strong:#aaa;--border-normal:#333}",
        quick_css::Target::importedTheme);
    require(explicitColor.nativeColor(4).hex()=="#222222" && explicitColor.nativeColor(5).hex()=="#333333",
            "Explicit role lost precedence to a fallback");
    require(!quick_css::compile(model,":root{--text-brand:#123;--channels-default:#456;}").mappedColors,
            "Imported role fallbacks must not reinterpret personal variables");
    const auto importedCss=[&](const std::string& css) {
        return quick_css::compile(model,css,quick_css::Target::importedTheme);
    };
    const auto global=importedCss(R"CSS(
        * { --custom-bg:#102030; --custom-secondary-bg:#213141; --custom-text:#dedede;
            --custom-secondary-text:#bfbfbf; --divider:#334455; }
        body { --divider:#667788; }
        *[class*="theme-"] { --accent-h:120; --accent-s:100%; --accent-l:50%; }
        *.theme-dark { --background-floating:#123456; }
        *[class~='theme-light'] { --accent:#000; }
        .theme-dark * { --accent:#111; }
        *.theme-dark:hover { --accent:#222; }
        *[class*=theme] { --accent:#333; }
        *[class*=theme-] .button { --text-normal:#444; }
    )CSS");
    require(global.nativeColor(1).hex()=="#213141" && global.nativeColor(2).hex()=="#102030" &&
        global.nativeColor(3).hex()=="#123456" && global.nativeColor(4).hex()=="#00ff00" &&
        global.nativeColor(5).hex()=="#667788" && global.nativeColor(6).hex()=="#dedede" &&
        global.nativeColor(7).hex()=="#bfbfbf","Universal custom properties and precise theme selectors");
    require(importedCss("*[class~=theme-dark]{--brand-experiment-500:#629;}").nativeColor(4).hex()=="#662299" &&
        importedCss("*:root{--accent-hsl:240 100% 50%;}").nativeColor(4).hex()=="#0000ff",
        "Whole theme classes, imported brand role and HSL tuple");
    const auto hue=importedCss(R"CSS(*.theme-dark {
        --river-background-primary:#123; --river-background-secondary:#234;
        --river-accent-hue:var(--h); --river-accent-saturation:100%; --river-accent-lightness:50%; --h:60;
    })CSS");
    require(hue.nativeColor(4).hex()=="#ffff00","Namespaced HSL components lost their scope");
    require(!(importedCss(":root{--divider:#123;--accent-hue:0;--accent-s:100%;--accent-lightness:50%}").mappedColors&(1u<<4)) &&
        !(quick_css::compile(model,":root{--divider:#123;--custom-bg:#123;--accent-h:0;--accent-s:100%;--accent-l:50%}").mappedColors&0x14),
        "Mixed spellings or personal properties must not form inferred roles");
    auto separate=model;
    const auto huePath=root/L"warm.theme.css",restPath=root/L"cool.theme.css";
    write(huePath,":root{--divider:#123;--accent-hue:120;--accent-saturation:100%}");
    write(restPath,":root{--accent-lightness:50%}");
    separate.layers={{theme_library::imported(theme_source::read(huePath)),true},
                     {theme_library::imported(theme_source::read(restPath)),true}};
    require(!(quick_css::compileProfile(separate).mappedColors&(1u<<4)),"Cannot combine channels from separate files");
    separate.quickCss=":root { --accent:#bd6; }";
    require(quick_css::compileProfile(separate).nativeColor(4).hex()=="#bbdd66","Explicit personal accent wins");
    std::puts("PASS universal properties, theme classes, HSL channels, source boundaries and Quick CSS precedence");
    const auto family=importedCss(R"CSS(:root{
        --ocean-background-primary:#123;--ocean-background-secondary:#234;
        --ocean-background-tertiary:#345;--ocean-background-floating:#456;
        --ocean-accent-color:#567;--ocean-text-normal:#678;--ocean-text-muted:#789;
        --background-secondary:#def;--text-normal:#fed;
    })CSS");
    require(family.nativeColor(0).hex()=="#334455" && family.nativeColor(1).hex()=="#ddeeff" &&
            family.nativeColor(2).hex()=="#112233" && family.nativeColor(3).hex()=="#445566" &&
            family.nativeColor(4).hex()=="#556677" && family.nativeColor(6).hex()=="#ffeedd" &&
            family.nativeColor(7).hex()=="#778899","Namespaced role inference or explicit precedence");
    require(importedCss(":root{--accentcolor:17,34,51;}").nativeColor(4).hex()=="#112233" &&
            importedCss(":root{--mainColor:#123;--accent:#456}").nativeColor(4).hex()=="#445566",
            "Imported accent spelling, channel tuple or canonical precedence");
    for (auto fragment:{":root{--item-background-primary:#fff;--divider:#123}",
            ":root{--dark-background-primary:#000;--dark-accent-color:#fff;--divider:#123}",
            ":root{--a-background-primary:#123;--a-accent-color:#abc;--b-background-primary:#456;--b-accent-color:#def;--divider:#123}"})
        require(!(importedCss(fragment).mappedColors & ((1u<<2)|(1u<<4))),
            "A partial, conditional or ambiguous namespace escaped its theme");
    const auto alternate=importedCss(":root{--art:url('https://images.example/art.png');--app-bg:var(--art)}");
    require(alternate.wallpaper && alternate.wallpaper->url()=="https://images.example/art.png" &&
            alternate.theme.wallpaperAsset.empty() && alternate.panelCss.find("https:")==std::string::npos,
            "Imported wallpaper alias must remain a reviewable offer");
    require(importedCss(":root{--backgroundImage:url('./art/sky.jpg')}").localImage=="art/sky.jpg" &&
            importedCss(":root{--bg-image:url(a.png);--background-image:url(b.png)}").localImage=="b.png",
            "Local image alias or explicit background priority");
    for (auto fragment:{":root{--chat:#123;--app-bg:url(a.png);--bg-image:url(b.png);--accent:#345}",
            ":root{--wallpaper:url(file:///bad.png);--accent:#345}",
            ":root{--main-background:url('../outside.png');--accent:#345}",
            ":root{--app-background:url(ok.png);--background-image:none;--accent:#345}",
            ":root{--home-button-image:url(icon.png);--accent:#345}",
            ".card{--theme-background-image:url(icon.png)} :root{--accent:#345}"})
        require(!importedCss(fragment).hasImage(),"An ambiguous or unsafe fallback escaped its scope");
    const auto personal=quick_css::compile(model,
        ":root{--a-background-primary:#123;--a-accent-color:#abc;--app-bg:url(art.png);--mainColor:#fff;--text-primary:#bbb}");
    require(!personal.hasImage() && personal.mappedColors==(1u<<6),
            "Theme-only wallpaper or color inference changed personal CSS");
    std::puts("PASS imported wallpaper aliases, grouped palette, explicit roles and isolation");
    const std::string canvasCss=R"CSS(
        :root{--art:url('https://images.example/sky.png');--scene:var(--art);--accent:#678}
        body{background:transparent;--pos:25% bottom}
        body:has(#app-mount)::before,body:has(#app-mount)::after{content:""}
        body:has(#app-mount)::before{background:var(--scene) var(--pos)/contain no-repeat;
            filter:blur(2px)}
        .avatar__aabbcc{background-image:url(face.png);filter:blur(8px)}
    )CSS";
    const auto appImage=importedCss(canvasCss);
    require(appImage.wallpaper && appImage.wallpaper->url()=="https://images.example/sky.png" &&
            appImage.imageFrame.x==.25 && appImage.imageFrame.y==1 && appImage.imageFrame.fit &&
            appImage.filters==wallpaper::Filters{{wallpaper::Effect::blur,2}} &&
            appImage.theme.wallpaperAsset.empty() && appImage.panelCss.find("images.example")==std::string::npos,
            "A reviewable generated app background lost its framing, filter or isolation");
    require(importedCss(canvasCss+"body{background:url(own.png)}").localImage=="own.png" &&
            !quick_css::compile(model,canvasCss).hasImage(),"A theme overrode direct or personal CSS");
    for (auto selector:{"#app-mount:before",".appMount_gEkNtR::before","body .bg__960e4::before,.card::after",
                       "body::after",".app_QbT-Jy",".theme-dark #app-mount .bg__960e4"}) {
        const auto role=importedCss(std::string(":root{--asset:url(scene.jpg)} body{background:none}")+
            selector+"{content:'';background:var(--asset) center/cover no-repeat fixed}");
        require(role.localImage=="scene.jpg" && !role.imageFrame.fit, std::string("Missing imported app background ")+selector);
    }
    for (auto other:{"body:has(#app-mount)::before{display:none}", "body:has(#app-mount):before{content:none}",
            "body:has(#app-mount)::before{background:none!important}",
            ".bg__960e4{background:url(ambiguous.png)}"})
        require(!importedCss(canvasCss+other).hasImage(),"A hidden or ambiguous app background survived");
    for (auto rule:{".card .bg__960e4{background:url(icon.png)}",".app-preview{background:url(icon.png)}",
            ".theme-light .app_QbT-Jy{background:url(wrong-mode.png)}",
            ".bg__960e4{visibility:hidden;background:url(icon.png)}",
            "#app-mount{display:none}#app-mount::after{content:'';background:url(hidden.png)}",
            "body::after{background:url(no-content.png)}","body::after{content:'text';background:url(label.png)}",
            ".bg__960e4{background-image:url(a.png),url(b.png)}",
            ".bg__960e4{background:url('../outside.png')}","#app-mount{background:url('file:///outside.jpg')}",
            ".app_QbT-Jy{background:url('http://images.example/art.jpg')}"})
        require(!importedCss(std::string(":root{--accent:#123}")+rule).hasImage(),
                "An unrelated, hidden, layered or unsafe app background became a wallpaper");
    {
        const auto canvasPath=root/L"Generated.theme.css";
        write(canvasPath,canvasCss);
        auto profile=model;
        profile.layers={{theme_library::imported(theme_source::read(canvasPath)),true}};
        const auto live=quick_css::compileProfile(profile);
        require(live.wallpaper && live.wallpaper->url()==appImage.wallpaper->url(),
                "Installed app background differed from the theme preview");
        profile.quickCss="body{background:none}";
        require(!quick_css::compileProfile(profile).hasImage(),"A personal reset did not hide an imported app background");
        profile.quickCss=":root{--background-image:url(own.png)}";
        require(quick_css::compileProfile(profile).localImage=="own.png","Personal image lost priority");
    }
    std::puts("PASS imported app backgrounds, generated layers, framing, visible content and isolation");
    // A typo in one imported selector list must discard the entire rule.
    // Keep strict errors in the editable Quick CSS layer and for incomplete blocks.
    const std::string malformed=":root{--bg-primary:#456}\r\n}\r\n"
        ":root,[class*=entry_\"]\r\n,:root{--accent:#f00;--background-image:url(hidden.png)}\r\n"
        ":root{--text-normal:#9ab}";
    const auto broken=root/L"Recover.theme.css";
    write(broken,malformed);
    Theme recoveredModel{};
    const auto saved=theme_library::imported(theme_source::read(broken));
    recoveredModel.layers={{saved,true}};
    const auto recoveredPreview=importedCss(malformed);
    const auto recoveredInstalled=quick_css::compileProfile(recoveredModel);
    for (const auto* result:{&recoveredPreview,&recoveredInstalled}) {
        require(!result->hasImage() && result->skipped>=2 && !(result->mappedColors & (1u<<4)) &&
                result->nativeColor(2).hex()=="#445566" && result->nativeColor(6).hex()=="#99aabb",
                "Invalid selector contributed a style or blocked later rules");
    }
    require(saved->original==malformed,"Recovering a CSS rule changed the original");
    recoveredModel.quickCss=malformed;
    rejects([&]{quick_css::compileProfile(recoveredModel);},"Quick CSS must still reject extra braces");
    rejects([&]{importedCss(":root{--accent:#999}\n[class*=bad_\"]\n{x:y;");},
            "An incomplete block escaped validation");
    const auto escaped=importedCss("[class*=\"line\\\r\nbreak\"]{color:red}:root{--accent:#123}");
    require(escaped.nativeColor(4).hex()=="#112233","Escaped line continuation dropped valid styles");
    for (const std::string invalid:{"!important","color:",":red","color: !important"}) {
        const auto css=":root{--accent:#ace;"+invalid+";--bg-primary:#bea;"+invalid+"}:root{--text-normal:#def}";
        const auto part=importedCss(css);
        require(part.skipped>=2 && part.nativeColor(4).hex()=="#aaccee" &&
                part.nativeColor(2).hex()=="#bbeeaa" && part.nativeColor(6).hex()=="#ddeeff",
                "An invalid declaration escaped its boundary or hid neighboring rules");
        rejects([&]{quick_css::compile(preset(0),css);},"Accepted an invalid declaration in Quick CSS");
    }
    rejects([&]{importedCss(":root{color:;!important;");},"Unclosed declaration block recovered at EOF");
    const std::string extraClose=":root{--accent:#123;--accent:rgb(4,5,6));--bg-primary:#abc]}"
        "@supports (display:grid){.unused{color:red);}}:root{--text-normal:#fed}";
    const auto bounded=importedCss(extraClose);
    require(bounded.skipped>=2 && bounded.nativeColor(4).hex()=="#112233" && !(bounded.mappedColors&(1u<<2)) &&
            bounded.nativeColor(6).hex()=="#ffeedd","Surplus delimiters leaked a declaration or damaged later CSS");
    rejects([&]{quick_css::compile(preset(0),extraClose);},"Extra closing delimiter in Quick CSS");
    rejects([&]{importedCss(":root{--accent:rgb(0,0,0];}");},"Unbalanced component in imported CSS");
    std::puts("PASS malformed imported selector isolation, source retention and strict Quick CSS");
    const auto path=root/L"Switches.theme.css";
    const std::string input=R"CSS(
        :root {
            --switch: ; --background: url("https://images.example/sky.png");
            --text-normal:var(--provided-by-host); --text-default:#ddd;
            --accent:37, 172, 232; --divider:#123;
            --text-muted:rgba(1,2,3,.2); --text-secondary:#abc;
            --bg-primary:var(--switch, #456);
        }
        .sample{color:rgb(var(--accent));}
    )CSS";
    write(path,input);
    const auto entry=theme_library::imported(theme_source::read(path));
    const auto preview=quick_css::compile(model,entry->css(),quick_css::Target::importedTheme);
    model.layers={{entry,true}};
    const auto installed=quick_css::compileProfile(model);
    for (const auto* r:{&preview,&installed}) {
        require(r->wallpaper && r->wallpaper->url()=="https://images.example/sky.png" &&
                r->panelCss.find("images.example")==std::string::npos,"Background alias lost image isolation");
        require(r->nativeColor(4).hex()=="#25ace8" && r->nativeColor(5).hex()=="#112233" &&
                r->nativeColor(6).hex()=="#dddddd" && r->nativeColor(7).hex()=="#aabbcc",
                "Imported channel lists or fallback roles were lost");
        require(r->skipped && !(r->mappedColors & (1u<<2)) &&
                r->panelCss.find("--switch: ;")!=std::string::npos,
                "Empty custom properties must suppress var() fallback and survive serialization");
    }
    require(entry->original==input && installed.colorSheets[4]==1,"Installed source and role ownership");
    model.quickCss=":root{--accent:#643;}";
    const auto override=quick_css::compileProfile(model);
    require(!override.colorSheets[4] && override.nativeColor(4).hex()=="#664433","Quick CSS precedence");
    model.quickCss=":root{--accent:var(--missing)}";
    rejects([&]{quick_css::compileProfile(model);},"An imported theme relaxed the editor");
    rejects([&]{quick_css::compile(model,":root{--accent:5,10,20",quick_css::Target::importedTheme);},
            "Incomplete imported stylesheet");
    for (const std::string head:{"",", :root",":root,,body",":root, /* empty */"}) {
        const auto css=head+"{--accent:#345;.nested{color:red}}:root{--bg-primary:#bcd}";
        const auto recovered=quick_css::compile(model,css,quick_css::Target::importedTheme);
        require(recovered.skipped && !(recovered.mappedColors & (1u<<4)) &&
                recovered.nativeColor(2).hex()=="#bbccdd","An invalid selector affected its neighbors");
        rejects([&]{quick_css::compile(model,css);},"Empty selector accepted in Quick CSS");
    }
    const auto quoted=quick_css::compile(model,"[data-x=',,'],:root{--accent:#123}",
                                         quick_css::Target::importedTheme);
    require(quoted.nativeColor(4).hex()=="#112233","A quoted comma was read as an empty selector");
    const auto ignored=quick_css::compile(model,":root{--accent:1,2,3,4;--bg-primary:#bcd;--background:url(file://local/a.jpg)}",
                                          quick_css::Target::importedTheme);
    require(!ignored.hasImage() && !(ignored.mappedColors & (1u<<4)) && ignored.nativeColor(2).hex()=="#bbccdd",
            "Bad channels or unapproved resource became native output");
}

// Run on one pinned entry without downloading anything. Only the test
// harness supplies files, keyed by verified digests. URLs in a CSS file
// are never mapped to arbitrary local filenames.
void inspectRepositoryStyles(const fs::path& file) {
    const auto theme=theme_library::imported(theme_source::read(file));
    const auto copies=store::repositoryFor(*theme);
    require(!copies.empty(),"This entry has no verified repository styles");
    theme_library::Review review(theme,copies);
    std::set<std::string> fetched;
    const auto confirmed=review.pending;
    const auto updated=review.load(confirmed,[&](const linked_css::Link& target,size_t limit) {
        for (const auto& [url,copy]:copies) {
            if (copy.target.url()!=target.url()) continue;
            const auto input=file.parent_path()/(copy.sha256+L".css");
            require(copy.bytes<=limit && fs::file_size(input)==copy.bytes,"Repository CSS size changed");
            require(fetched.insert(url).second,"Duplicate repository download");
            return read(input);
        }
        throw linked_css::MissingSheet("No fixture for an unrelated stylesheet");
    });
    require(fetched.size()==copies.size() && updated->original==theme->original && !theme->snapshot,
        "Did not load every verified import or changed the original theme");
    const auto result=quick_css::compile(preset(0),updated->css(),quick_css::Target::importedTheme);
    require(result.mappedColors || result.controlSelectors || result.extensionSelectors ||
        (result.panelSelectors && !result.panelLimited),"Repository CSS did not translate");
    std::cout << "{\"sheets\":" << fetched.size() << ",\"colors\":" << result.mapped
              << ",\"selectors\":" << result.panelSelectors << ",\"limited\":" << result.panelLimited
              << ",\"extraSites\":" << review.pending.size() << ",\"skipped\":" << review.missing.size() << "}\n";
}

void testRepositoryStyles() {
    const auto theme=std::make_shared<theme_library::Source>();
    theme->fileName=L"Example.theme.css";
    theme->original="@import 'https://theme.example.org/base.css';:root{--accent:var(--ink)}";
    theme->snapshot=":root{--accent:red}";
    const std::string base="@import './second.css';@import 'https://extra.example.org/more.css';:root{--ink:#134}";
    const auto target=linked_css::link("https://raw.githubusercontent.com/Owner/Repo/revision/css/base.css");
    require(target.has_value(),"Repository theme URL");
    const auto digest=assetDigest({reinterpret_cast<const BYTE*>(base.data()),base.size()});
    const linked_css::Repository copies={{"https://theme.example.org/base.css",{*target,base.size(),digest}}};
    const linked_css::Hosts github{"raw.githubusercontent.com"},listed{"theme.example.org"};
    require(store::repositoryFor(*theme).empty(),"A filename does not select repository styles");
    require(theme_library::Review(theme).pending==listed,"Original link review changed");
    theme_library::Review first(theme,copies);
    require(first.pending==github && first.approved.empty(),"Show the repository host before a request");
    std::vector<std::string> visits;
    const auto fetch=[&](const linked_css::Link& link,size_t) {
        visits.push_back(link.url());
        if (link.url()==target->url()) return base;
        if (link.host=="raw.githubusercontent.com" && link.path=="/Owner/Repo/revision/css/second.css")
            return std::string(":root{--second:1}");
        if (link.host=="extra.example.org") return std::string(":root{--extra:2}");
        throw std::runtime_error("Unexpected destination");
    };
    rejects([&]{first.load(listed,fetch);},"Consent for the old site cannot authorize its replacement");
    require(visits.empty(),"Contacted a site before confirmation");
    auto partial=first.load(github,fetch);
    require(visits.size()==2 && first.pending==linked_css::Hosts{"extra.example.org"} &&
        partial->original==theme->original && partial->css().find("--second:1")!=std::string::npos &&
        partial->css().find("--extra:2")==std::string::npos,"Resolve relative CSS and pause at an additional site");
    const auto updated=first.load({"extra.example.org"},fetch);
    require(visits.size()==3 && first.pending.empty() && updated->original==theme->original &&
        updated->css().find("--extra:2")!=std::string::npos && theme->css()==":root{--accent:red}",
        "Reuse verified files and leave the saved theme intact");
    for (const auto& wrong:{base+"x",std::string(base.size(),'x')}) {
        theme_library::Review failed(theme,copies);
        rejects([&]{failed.load(github,[&](const auto&,size_t){return wrong;});},"Changed repository CSS");
        require(failed.responses.empty(),"Invalid CSS entered the review cache");
    }
    rejects([&]{
        theme_library::Review failed(theme,copies);
        failed.load(github,[](const auto&,size_t)->std::string {throw linked_css::MissingSheet("Gone");});
    },"A missing verified copy cannot replace a saved theme");
}

void testThemeLibrary(const fs::path& root) {
    {
        // Exercise a source larger than the live editor and its separate
        // profile round trip. A linked copy must respect the same limit.
        const auto largeFolder=root/L"Large themes";
        require(fs::create_directory(largeFolder),"Create large-theme profile");
        const auto entry=largeFolder/L"Local.theme.css";
        std::string big="/*"+std::string(theme_source::maxEditorBytes,' ')+"*/:root{--accent:#abcdef}";
        write(entry,big);
        auto source=theme_library::imported(theme_source::read(entry));
        require(source->original==big && source->css()==big,"Large theme bytes preserved");
        rejects([&]{theme_source::editorText(big);},"Keep large files out of Quick CSS");
        auto data=preset(0);
        data.layers.push_back({source,true});
        Model large(largeFolder);
        large.save(data);
        const auto saved=large.load();
        require(saved.layers.size()==1 && saved.layers[0].source->css()==big &&
            quick_css::compileProfile(saved).nativeColor(4).hex()=="#abcdef","Large library theme survived restart");
        data.quickCss=big;
        data.useQuickCss=false;
        rejects([&]{large.save(data);},"Paused Quick CSS must still fit on restart");
        const auto remote=theme_library::remote("https://styles.example.org/large.css");
        const auto linked=theme_library::refresh(*remote,{"styles.example.org"},
            [&](const linked_css::Link&,size_t limit) {
                require(limit>=big.size(),"Linked theme limited to size of Quick CSS");
                return big;
            });
        require(linked->original==big && linked->snapshot && linked->snapshot->find(big)!=std::string::npos,
            "Large linked theme retained the verified bytes");
    }
    testSettingsPalette();
    testPersonalColors(root);
    const auto folder=root/L"Library source 雪",dir=root/L"Library profile";
    const auto first=folder/L"First.theme.css",second=folder/L"Second.css";
    const std::string original="\xef\xbb\xbf/**\r\n * @name Rain 雪\r\n * @version 2.9\r\n * @author Example\r\n */\n"
        "@import 'base.css';\r\n@import 'https://styles.example.org/colors.css';\n"
        ":root{--background-primary:var(--tone);--accent:#123456;--text-normal:#eee!important;}\r\n"
        ".common{color:#13579b;}";
    const std::string other=":root{--tone:#345678;--accent:#abcdef;--text-normal:#aaa;}.common{color:#2468ac;}";
    write(folder/L"base.css",":root{--tone:#654321;}");
    write(first,original); write(second,other);
    fs::create_directories(dir);
    Model model(dir);
    auto theme=preset(0);
    theme.quickCss=":root{--accent:#ff1200;--text-normal:#bbb;}\r\n.common{color:#445566;}";
    const auto a=theme_library::imported(theme_source::read(first));
    const auto b=theme_library::imported(theme_source::read(second));
    require(a->title()==L"Rain 雪" && a->field("@author")==L"Example" && a->field("@version")==L"2.9" &&
            b->title()==L"Second.css" && a->original==original && a->css()!=original && b->original==other,
            "Library lost metadata or the exact original entry");
    const linked_css::Hosts hosts{"styles.example.org"};
    require(linked_css::origins(a->local(),a->imports)==hosts,"Library lost eligible imports");
    auto cached=std::make_shared<theme_library::Source>(*a);
    cached->snapshot=linked_css::expand(a->local(),hosts,[](const auto&,size_t){return ":root{--tone:#fedcab;}";},a->imports).css;
    theme.layers={{cached,true},{b,true}};
    {
        using theme_report::inspect;
        using theme_report::Destination;
        auto active=inspect(theme);
        require(active.rows.at(4).sheet==0 && active.rows[4].line==1 && active.rows[4].value==L"#ff1200" &&
                active.rows[4].destination==Destination::css && active.rows[6].sheet==1 &&
                active.rows[6].source.find(L"combined CSS")!=std::wstring::npos &&
                active.rows[6].detail.find(L"--text-normal")!=std::wstring::npos &&
                active.rows[6].value==L"#eeeeee" && active.rows[6].destination==Destination::theme,
                "Report lost Quick CSS, combined source or !important precedence");
        auto reordered=theme;
        reordered.quickCss.clear();
        active=inspect(reordered);
        require(active.rows.at(4).sheet==2 && active.rows[4].line==1 &&
                active.rows[4].source.find(L"Second.css")!=std::wstring::npos &&
                active.rows[4].value==L"#abcdef","Report did not follow the last enabled theme");
        std::swap(reordered.layers[0],reordered.layers[1]);
        active=inspect(reordered);
        require(active.rows.at(4).sheet==2 && active.rows[4].value==L"#123456",
                "Report kept stale sheet order");
        reordered.layers[1].enabled=false;
        active=inspect(reordered);
        require(active.rows.at(4).sheet==1 && active.rows[4].value==L"#abcdef" &&
                active.rows[6].value==L"#aaaaaa","Disabled source remained active in the report");
    }
    auto result=quick_css::compileProfile(theme);
    require(result.nativeColor(2).hex()=="#345678" && result.nativeColor(4).hex()=="#ff1200" &&
            result.nativeColor(6).hex()=="#eeeeee","Theme order, variable inheritance, importance or Quick CSS priority");
    const auto& panel=result.panelCss;
    require(panel.find("#13579b")<panel.find("#2468ac") && panel.find("#2468ac")<panel.find("#445566") &&
            panel.find("#445566")!=panel.npos,"Panel sheet cascade lost or reordered a source");
    model.save(theme);
    const auto local=dir/L".local",library=local/L"themes.json",native=local/L"native/themes/betterphoenix.theme.css";
    require(read(local/L"quick.css")==theme.quickCss && read(native).find("--bg-primary: #345678")!=std::string::npos,
            "Library was flattened into Quick CSS or missed the native renderer");
    require(read(first)==original && read(second)==other && read(library).find("Library source")==std::string::npos,
            "Library modified an original or saved a local folder capability");
    const auto out=model.exportTheme(theme);
    require(read(out/L"themes/betterphoenix.theme.css").find("--bg-primary: #345678")!=std::string::npos &&
            read(out/L"betterphoenix.theme.json").find("styles.example")==std::string::npos,
            "Export needs resolved colors without the source files");
    const auto moved=root/L"Offline";
    fs::rename(folder,moved);
    auto offline=model.load();
    const auto restored=offline.layers.at(0).source;
    require(offline.layers.size()==2 && offline.quickCss==theme.quickCss && restored->original==original &&
            restored->local()==a->local() && restored->css()==cached->css() && restored->images.root.empty() &&
            linked_css::origins(restored->local(),restored->imports)==hosts,
            "Offline reload did not restore the original, imports and approved snapshot independently");
    offline.quickCss.clear();
    require(quick_css::compileProfile(offline).nativeColor(4).hex()=="#abcdef","Clearing Quick CSS did not reveal the last theme");
    std::swap(offline.layers[0],offline.layers[1]);
    offline.layers.front().enabled=false;
    model.save(offline);
    offline=model.load();
    const auto active=quick_css::compileProfile(offline);
    require(!offline.layers[0].enabled && offline.layers[0].source->original==other &&
            active.nativeColor(2).hex()=="#fedcab" && active.nativeColor(4).hex()=="#123456" &&
            active.panelCss.find("#2468ac")==panel.npos,"Disabled theme leaked into the snapshot");
    const auto good=read(library),goodCss=read(native);
    auto bad=std::make_shared<theme_library::Source>(*b);
    bad->snapshot=":root{--accent:#123456;";
    offline.layers.front()={bad,true};
    offline.quickCss="}:root{--accent:#999;}";
    rejects([&]{model.save(offline);},"Rule split between layers");
    require(read(library)==good && read(native)==goodCss && model.load().quickCss.empty(),"Invalid layer damaged last saved theme");
    offline=model.load();
    auto excessive=offline;
    excessive.layers.resize(theme_library::maxThemes+1,offline.layers[0]);
    rejects([&]{model.save(excessive);},"Too many themes");
    auto heavy=std::make_shared<theme_library::Source>(*b);
    heavy->original=std::string(theme_source::maxBytes,' ');
    excessive.layers.assign(2,ThemeLayer{heavy,true});
    rejects([&]{model.save(excessive);},"Active CSS budget");
    excessive.layers.assign(3,ThemeLayer{heavy,false});
    rejects([&]{model.save(excessive);},"Disabled CSS budget");
    auto wrong=json(library);
    wrong.GetNamedArray(L"themes").GetObjectAt(1).GetNamedArray(L"imports").GetArrayAt(0)
        .SetAt(1,JsonValue::CreateNumberValue(999999));
    receipt(library,wrong);
    rejects([&]{model.load();},"Corrupt saved import range");
    write(library,good);
    const std::string remoteOriginal="\xef\xbb\xbf/** @name Horizon */\n@import './base.css';"
        "@import 'https://denied.example.org/colors.css';:root{--accent:var(--ink);}";
    const auto link=theme_library::remote("  https://styles.example.org/dir/Night.theme.css\r\n");
    require(link->fileName==L"Night.theme.css","Theme URL filename");
    rejects([&]{theme_library::remote("http://styles.example.org/test.css");},"Insecure URL");
    unsigned downloads=0;
    const auto downloaded=theme_library::refresh(*link,hosts,[&](const auto& target,size_t) {
        ++downloads;
        if (target.host=="styles.example.org" && target.path=="/dir/Night.theme.css") return remoteOriginal;
        if (target.host=="styles.example.org" && target.path=="/dir/base.css") return std::string(":root{--ink:#dbeafe;}");
        throw std::runtime_error("Unapproved remote theme request");
    });
    require(downloads==2 && downloaded->original==remoteOriginal && downloaded->title()==L"Horizon" &&
            downloaded->url==link->url && !link->snapshot,"Remote entry or domain policy changed");
    theme_library::Review review(link);
    std::vector<std::string> calls;
    const auto request=[&](const linked_css::Link& target,size_t) {
        calls.push_back(target.url());
        if (target.url()==link->url) return remoteOriginal;
        if (target.host=="styles.example.org") return std::string(":root{--ink:#fed;}@import 'https://late.example.org/never.css';");
        return std::string(":root{--ink:#cbdaff;}");
    };
    rejects([&]{review.load({"other.example.org"},request);},"Unconfirmed origin");
    require(calls.empty() && review.pending==hosts,"Unconfirmed fetch reached the transport");
    const auto pending=review.load(hosts,request);
    require(calls.size()==2 && pending->original==remoteOriginal && review.pending==linked_css::Hosts{"denied.example.org"},
            "A nested import escaped approval or a late import was included");
    rejects([&]{review.load(hosts,request);},"Stale consent for a new site");
    const auto final=review.load({"denied.example.org"},request);
    require(calls.size()==3 && calls.back()=="https://denied.example.org/colors.css" &&
            review.pending.empty() && final->css().find("#cbdaff")!=std::string::npos &&
            final->original==remoteOriginal,"Review fetched a URL twice or lost a nested import");
    // A failed refresh must never change the cached theme. Recovery is
    // limited to a reviewed missing CSS file, including across approvals.
    const std::string withMissing=
        "@import 'gone.css';@import './gone.css';@import 'https://extras.example.org/colors.css';"
        ":root{--accent:var(--ink)}";
    unsigned missingCalls=0,approvedCalls=0;
    const auto incomplete=[&](const linked_css::Link& target,size_t)->std::string {
        ++approvedCalls;
        if (target.url()==link->url) return withMissing;
        if (target.path=="/dir/gone.css") {
            ++missingCalls;
            throw linked_css::MissingSheet("Gone");
        }
        return ":root{--ink:#bcd}";
    };
    theme_library::Review partial(downloaded);
    const auto initial=partial.load(hosts,incomplete);
    require(initial->original==withMissing && missingCalls==1 && approvedCalls==2 &&
            partial.pending==linked_css::Hosts{"extras.example.org"} &&
            partial.missing==linked_css::Missing{"https://styles.example.org/dir/gone.css"},
            "A missing sheet was retried or hid a pending approval");
    const auto recovered=partial.load({"extras.example.org"},incomplete);
    require(missingCalls==1 && approvedCalls==3 && recovered->original==withMissing &&
            recovered->css().find("gone.css")==std::string::npos &&
            quick_css::compile(preset(0),recovered->css(),quick_css::Target::importedTheme).nativeColor(4).hex()=="#bbccdd" &&
            downloaded->original==remoteOriginal && downloaded->css().find("gone.css")==std::string::npos,
            "Partial recovery lost the cascade, local path isolation or previous copy");
    rejects([&]{theme_library::refresh(*downloaded,hosts,incomplete);},"Unreviewed partial import");
    rejects([&]{theme_library::Review only(downloaded);only.load(hosts,[](const auto&,size_t)->std::string {
        throw linked_css::MissingSheet("Gone");
    });},"Missing root accepted");
    rejects([&]{theme_library::Review failed(downloaded);failed.load(hosts,[&](const auto& target,size_t)->std::string {
        if (target.url()==link->url) return withMissing;
        throw std::runtime_error("Interrupted transfer");
    });},"Transport error accepted as a missing stylesheet");
    rejects([&]{linked_css::Missing gone;std::string source=link->request();
        for (int i=0;i<64;++i) source+="@import 'https://styles.example.org/dir/gone.css';";
        linked_css::expand(source,hosts,[&](const auto& target,size_t)->std::string {
            if (target.url()==link->url) return ":root{--accent:#456}";
            throw linked_css::MissingSheet("Gone");
        },{},&gone);
    },"Missing imports bypassed the request budget");
    theme_library::Review many(link);
    rejects([&]{many.load(hosts,[](const auto&,size_t) {
        std::string text;
        for (unsigned i=0;i<8;++i) text+="@import 'https://site"+std::to_string(i)+".example.org/file.css';";
        return text;
    });},"Cross-origin site limit");
    offline.layers={{downloaded,true}};
    model.save(offline);
    const auto previous=model.load().layers.at(0).source;
    rejects([&]{theme_library::refresh(*previous,hosts,[](const auto&,size_t)->std::string {
        throw std::runtime_error("Offline");
    });},"Refresh offline");
    require(previous->original==remoteOriginal && previous->request()==link->request() &&
            quick_css::compileProfile(model.load()).nativeColor(4).hex()=="#dbeafe",
            "Remote refresh failure changed saved CSS or lost the source address");
    offline.layers.clear();
    model.save(offline);
    require(model.load().layers.empty() && read(native).find("#fedcab")==std::string::npos &&
            read(moved/L"First.theme.css")==original,"Removing a theme failed to restore the base or altered the source");
    fs::remove(library);
    require(model.load().layers.empty(),"Profiles from before the library must still load");
}

// Exercise the full profile-to-worker handoff. A large unrelated style
// block must not suppress the user's button rule or the add-on's own color.
void testLayeredPanelPixels(HWND window,const fs::path& root) {
    const auto plugin=root/L"ThemeLayers.plugin.js";
    write(plugin,R"JS(/** @name ThemeLayers */
        module.exports = {
            start() {
                BdApi.DOM.addStyle("base","button{height:32px;background-color:#112233}");
                const action=document.createElement("button");
                action.className="action vc-widget";
                action.textContent="Apply";
                document.body.appendChild(action);
            },
            stop() { document.body.replaceChildren(); }
        };
    )JS");
    auto profile=preset(0);
    const auto original=root/L"ThemeLayers.theme.css";
    std::string css=":root{--action-ink:#366699;}\n";
    for (unsigned i=0;i<maxPanelSelectors;++i)
        css+=".other-"+std::to_string(i)+"{opacity:.7}\n";
    css+="[class~=\"vc-widget\"]{background-color:#225577;}";
    write(original,css);
    profile.layers={{theme_library::imported(theme_source::read(original)),true}};
    profile.quickCss="button.action{background-color:var(--action-ink);}";
    compat::JsCompatRuntime runtime(window,{},plugin);
    runtime.enableNativePanel();
    require(runtime.start() && runtime.invokeLifecycle("start"),"Start layered panel");
    runtime.tick();
    const auto color=[&] {
        const auto result=quick_css::compileProfile(profile);
        runtime.setPanelCss(result.panelCss);
        runtime.tick();
        std::vector<uint8_t> pixels;
        int w{},h{};
        require(runtime.paintCompositorSurface(pixels,w,h) && w==320 && h>=32,"Render layered plugin surface");
        const auto* pixel=&pixels[4*(w*15+280)];
        return (pixel[2]<<16) | (pixel[1]<<8) | pixel[0];
    };
    require(color()==0x366699,"Quick CSS must paint above a large theme");
    profile.useQuickCss=false;
    require(color()==0x225577,"Pausing Quick CSS must reveal the add-on rule");
    profile.layers[0].enabled=false;
    require(color()==0x112233,"Switching off the theme must restore the plugin color");
    profile.layers[0].enabled=true;
    profile.useQuickCss=true;
    require(color()==0x366699 && read(original)==css,"Resuming the theme must leave its original intact");
    profile.layers[0].enabled=false;
    require(runtime.debugRun(R"JS((() => {
        const b=globalThis.action=document.querySelector("button");
        const row=document.createElement("div");
        const empty=row.matches(":empty");
        row.textContent=" ";
        if (!empty || row.matches(":empty") || !row.matches(":not(:empty)")) return false;
        row.textContent="";
        row.appendChild(document.createElement("span"));
        if (row.matches(":empty")) return false;
        globalThis.activations=0;
        b.addEventListener("click",()=>activations++);
        b.setAttribute("data-label","TEST");
        globalThis.initialCount=b.childNodes.length;
        return !b.matches(":empty");
    })())JS")=="true","Empty selectors must see whitespace and ordinary children");
    profile.quickCss=R"CSS(
        .action:before {content:""; position:absolute; top:0; left:0; width:28px; height:32px;
                        background-color:#dd2233; pointer-events:auto}
        button:not(:empty)::after {content:"\2b " attr(data-label); position:absolute; top:0; right:0;
                        width:72px; height:32px; background-color:#3955aa; color:#ffffff}
        button::before {background-color:#ffffff}
        button::after {content:none}
    )CSS";
    const auto render=[&] {
        const auto sheet=quick_css::compileProfile(profile);
        runtime.setPanelCss(sheet.panelCss);
        runtime.tick();
        std::vector<uint8_t> pixels;
        int w{},h{};
        require(runtime.paintCompositorSurface(pixels,w,h) && w==320 && h==32,"Decoration changed control bounds");
        return pixels;
    };
    const auto sample=[](const auto& pixels,int x,int y) {
        const auto* p=&pixels.at(4*(320*y+x));
        return (p[2]<<16) | (p[1]<<8) | p[0];
    };
    const auto visible=render();
    require(sample(visible,6,5)==0xdd2233 && sample(visible,316,2)==0x3955aa &&
        sample(visible,76,3)==0x112233,"Generated boxes must honor the cascade without covering their parent");
    int ink=0;
    for (int y=2;y<30;++y) for (int x=248;x<320;++x)
        if ((sample(visible,x,y)>>16)>190) ++ink;
    require(ink>16,"Generated label text was not drawn");
    require(runtime.debugRun("action.childNodes.length===initialCount && action.textContent==='Apply' && "
        "!document.querySelector('button::before') && !action.matches(':after')")=="true",
        "Generated boxes leaked into DOM queries or text");
    const auto panel=runtime.keyboardPanel();
    require(panel!=nullptr,"No input panel for decoration test");
    SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(8,10));
    SendMessageW(panel,WM_LBUTTONUP,0,MAKELPARAM(8,10));
    runtime.tick();
    require(runtime.debugRun("activations")=="1","A decoration intercepted or duplicated the click");
    profile.quickCss+=".action::before{content:none!important} .action::after{display:none!important}";
    const auto retired=render();
    require(sample(retired,6,5)==0x112233 && sample(retired,316,2)==0x112233,
        "Removing generated content left stale pixels");
    std::cout << "PASS before and after labels, empty selectors, click delivery and DOM isolation\n";
    runtime.stop();
    std::cout << "PASS native panel pixels with large theme, Quick CSS, pause and resume\n";
}

void testPluginClient(const fs::path& root) {
    namespace pc=bp::plugin_client;
    // Real windows owned by this test process, never the user's Discord.
    WNDCLASSW wc{};
    wc.lpfnWndProc=DefWindowProcW;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"Zed::Window";
    require(RegisterClassW(&wc)!=0,"Register local test class");
    const auto create=[&](const wchar_t* name, HWND owner=nullptr) {
        HWND w=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,name,L"",WS_POPUP,-30000,-30000,
            600,360,owner,nullptr,wc.hInstance,nullptr);
        require(w!=nullptr,"Create local test window");
        return w;
    };
    const auto primary=create(wc.lpszClassName);
    const auto child=create(wc.lpszClassName,primary);
    const auto unrelated=create(L"Static");
    pc::Window live;
    require(!pc::inspect(primary,live),"Hidden Phoenix windows must wait");
    for (HWND w:{primary,child,unrelated}) ShowWindow(w,SW_SHOWNOACTIVATE);
    testLayeredPanelPixels(unrelated,root);
    require(!pc::inspect(child,live) && !pc::inspect(unrelated,live),"Reject owned popups and unrelated windows");
    require(pc::inspect(primary,live) && live.pid==GetCurrentProcessId() && live.created &&
            live.current()==primary && live.area==600*360,"Read the visible window's owner and creation time");
    const auto windows=pc::visible();
    require(std::any_of(windows.begin(),windows.end(),[&](const auto& w){return w.handle==primary;}),
            "Visible test window disappeared during enumeration");
    require(!pc::choose({}, {live}, {}, {}).target.handle,"A matching class alone cannot identify Phoenix");
    pc::Window stale=live;
    ++stale.pid;
    require(!stale.current(),"Reused handle with a different owner must detach");
    ShowWindow(primary,SW_SHOWMINNOACTIVE);
    require(!live.current() && !pc::inspect(primary,stale),"Minimized panels must suspend");
    ShowWindow(primary,SW_SHOWNOACTIVATE);
    DestroyWindow(child);
    DestroyWindow(unrelated);
    DestroyWindow(primary);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    require(!live.current(),"A destroyed window must detach");

    // Exercise selection independently of process enumeration and installation state.
    const fs::path first=L"C:\\Fixture\\Discord\\phoenix-2.0.10\\Discord.exe";
    const fs::path second=L"C:\\Fixture\\DiscordCanary\\phoenix-2.0.11\\DiscordCanary.exe";
    const ClientInfo a{first,L"native-candidate",true,1,L"Discord",L"2.0.10",false};
    const ClientInfo b{second,L"native-candidate",true,1,L"DiscordCanary",L"2.0.11",false};
    const pc::Window one{reinterpret_cast<HWND>(1),100,1234,first,900};
    const pc::Window two{reinterpret_cast<HWND>(2),200,5678,second,1000};
    require(pc::choose({a,b},{one},{},{}).target.handle==one.handle,"A late launch must work without renderer status");
    require(!pc::choose({a,b},{one},second,{}).target.handle,"Respect an explicit unavailable selection");
    require(pc::choose({a,b},{one,two},{},{},L"Discord").target.handle==one.handle,
        "Installed host follows the requested channel even with two clients open");
    require(!pc::choose({a,b},{one},{},{},L"DiscordCanary").target.handle,
        "A missing channel never attaches to the other client");
    const auto multiple=pc::choose({a,b},{one,two},{},{});
    require(multiple.ambiguous && !multiple.target.handle,"Wait for a choice when several clients are visible");
    require(pc::choose({a,b},{one,two},second,{}).target.handle==two.handle,"Select the specified channel");
    auto smallerWindow=one; smallerWindow.handle=reinterpret_cast<HWND>(3); smallerWindow.area=42;
    require(pc::choose({a},{smallerWindow,one},{},{}).target.handle==one.handle,"Choose the largest window for the same process");
    auto invalid=a; invalid.kind=L"electron";
    require(!pc::choose({invalid},{one},{},{}).target.handle,"Electron must never receive a panel");
    invalid=a; invalid.x64=false;
    require(!pc::choose({invalid},{one},{},{}).target.handle,"Reject a non-x64 installation");
    requireStoppedClient({a,b},first);
    rejects([&]{requireStoppedClient({invalid},first);},"Invalid client after quit");
    rejects([&]{requireStoppedClient({b},first);},"The selected release disappeared after quit");
    auto other=b;
    other.running=true;
    requireStoppedClient({a,other},first);
    other.channel=a.channel;
    rejects([&]{requireStoppedClient({a,other},first);},"A new build of this channel opened during the wait");
    const auto updated=pc::choose({a},{two},{},{});
    require(updated.unknownBuild && !updated.target.handle,"Unknown releases require a new inventory before binding");
    require(pc::choose({a,b},{two},{},{}).target.handle==two.handle,"Attach after inventory refresh");
    NativeStatus renderer;
    renderer.online=true; renderer.pid=one.pid; renderer.processCreationTime=one.created;
    require(pc::choose({a,b},{one,two},{},renderer).target.handle==one.handle,"Prefer this profile's active renderer");
    require(!pc::choose({a,b},{one,two},second,renderer).target.handle,"Conflicting identities must not silently switch");
    ++renderer.processCreationTime;
    require(!pc::choose({a},{one},{},renderer).target.handle,"Reject reused renderer PID");
    std::cout << "PASS plugin window discovery identity selection isolation restart and update\n";
}

void testSettingsFrame() {
    settings::Frame frame{};
    frame.dpi=96;
    frame.viewport={1864,983};
    frame.body={486,122,1631,910};
    // Phoenix exposes a one-pixel title anchor. Its text never supplies a path.
    const RECT close{1591,81,1623,113},title{506,96,507,97};
    require(settings::locate(frame,close,title) && frame.entry.left==1427 &&
        frame.entry.right==1579 && frame.entry.bottom<frame.body.top,"Settings entry clears the native close button");
    require(settings::contentDpi(frame)==96,"Full-size Settings keep the system text size");
    require(!settings::locate(frame,{599,81,631,113},title),"Ignore a close button from an unrelated pane");
    require(!settings::locate(frame,close,{506,96,1460,97}),"Do not cover a long native title");
    require(!settings::locate(frame,close,{506,135,507,136}),"A title in page content is not the header");
    require(!settings::locate(frame,{1591,100,1623,132},title),"Close button cannot overlap the content");
    frame.body.bottom=984;
    require(!settings::locate(frame,close,title),"Reject Settings extending outside the verified window");
    frame.body={304,126,879,565};
    require(settings::locate(frame,{839,82,871,114},{329,96,330,97}) &&
        settings::contentDpi(frame)>=75,"Compact display uses scrolling instead of reducing text to fit the height");
    frame.dpi=144;
    frame.viewport={2796,1475}; frame.body={729,183,2447,1365};
    require(settings::locate(frame,{2387,122,2435,170},{759,144,761,146}) &&
        frame.entry.right==2369 && settings::contentDpi(frame)==144,"Settings anchors honor monitor scale");
    require(!frame.valid(),"Missing client handle can never open an integration");
}

void testDiscovery(const fs::path& root) {
    testSettingsFrame();
    const auto base = root / "installs";
    require(discoverPhoenix(base, {}, {}).empty(), "Missing Phoenix should be empty");
    wchar_t exe[MAX_PATH]{};
    require(GetModuleFileNameW(nullptr, exe, MAX_PATH) != 0, "Missing test image");
    auto fixture = [&](const wchar_t* channel, const wchar_t* version) {
        const auto folder = base / channel / version;
        write(folder / "discord-packaging.json", R"({"platform":"win","runtime_executable":"Discord.exe"})");
        fs::copy_file(exe, folder / "Discord.exe");
        return folder / "Discord.exe";
    };
    const auto old = fixture(L"Discord", L"phoenix-2.0.9");
    const auto current = fixture(L"DiscordCanary", L"phoenix-2.0.10");
    fixture(L"Discord", L"phoenix-2.0.11.installing");
    fixture(L"Discord", L"app-99");
    const auto electron = fixture(L"Discord", L"phoenix-2.0.12");
    write(electron.parent_path() / "resources/app.asar", "Electron");
    const auto damaged = fixture(L"Discord", L"phoenix-2.0.13");
    write(damaged, "incomplete");
    write(base / "Discord/phoenix-2.0.14/discord-packaging.json", "{}");
    const auto all = discoverPhoenix(base, {}, {});
    require(all.size() == 2 && all.front().executable == current, "Choose numeric version 10 over 9 and ignore incomplete installs");
    require(discoverPhoenix(base, old, {}).front().executable == old, "Prefer a saved version when available");
    auto running = current.wstring();
    CharLowerBuffW(running.data(), static_cast<DWORD>(running.size()));
    const auto active = discoverPhoenix(base, old, {running});
    require(active.front().running && active.front().executable == current, "Prefer the running version");
    Model profile(root);
    require(profile.installedChannel().empty(),"First launch needs setup");
    profile.installChannel(L"Discord");
    require(Model(root).installedChannel()==L"Discord","Installation follows a channel across launches");
    rejects([&]{profile.installChannel(old.wstring());},"Reject an executable passed as a channel");
    require(profile.installedChannel()==L"Discord","Invalid setup cannot overwrite existing preferences");
    auto newer=all.back();
    newer.version=L"2.0.109";
    newer.executable=base/L"Discord/phoenix-2.0.109/Discord.exe";
    auto wrong=all.front();
    wrong.kind=L"electron"; wrong.channel=L"DiscordPTB"; wrong.running=true;
    auto list=installationChoices({active[0],all.back(),newer,wrong});
    require(list.size()==2 && list[0].channel==L"DiscordCanary" && list[1].executable==newer.executable,
        "Prefer open channels and resolve the newest installed version even when a saved path is older");
    auto older=all.back(); older.running=true;
    list=installationChoices({all.front(),newer,older});
    require(list.size()==2 && list[0].executable==old,"An open version wins within the same channel");
    list=installationChoices({all.front(),newer});
    require(list[0].channel==L"Discord","First setup prefers Stable when no client is open");
    const auto record=root/L".local/installed-channel.txt";
    write(record,utf8(old.wstring()));
    require(profile.installedChannel().empty(),"An edited path cannot select a client");
    write(record,std::string(512,'A'));
    require(profile.installedChannel().empty(),"Oversized preferences do not launch anything");
    profile.installChannel(L"DiscordPTB");
    const auto sentinel=root/L".local/keep-on-uninstall.txt";
    write(sentinel,"saved");
    profile.removeInstallation();
    profile.removeInstallation();
    require(!fs::exists(record) && fs::is_regular_file(sentinel),"Removal preserves other portable data");
    fs::create_directory(record);
    rejects([&]{profile.removeInstallation();},"A directory cannot be mistaken for the setup receipt");
    fs::remove(record);
    fs::remove(old);
    require(discoverPhoenix(base, old, {}).front().executable == current, "Recover after an update");
}

void testModel(const fs::path& root) {
    // The target is valid but a GUID-based sibling can cross MAX_PATH.
    // The same location must support repeated saves, load and export.
    const auto deep=root/std::wstring(root.native().size()<200 ? 200-root.native().size() : 4,L'x');
    fs::create_directories(deep);
    Model longFolder(deep);
    auto first=preset(0);
    first.quickCss=":root{--accent-color:#123abc}";
    longFolder.save(first);
    first.quickCss=":root{--accent-color:#cba321}";
    longFolder.save(first);
    const auto native=deep/L".local/native/themes";
    const auto exportedPath=longFolder.exportTheme(longFolder.load())/L"themes/betterphoenix.theme.css";
    require((native/std::wstring(40,L'x')).native().size()>=MAX_PATH &&
        longFolder.load().quickCss==first.quickCss &&
        read(extendedFilePath((native/L"betterphoenix.theme.css").make_preferred())).find("#cba321")!=std::string::npos &&
        read(extendedFilePath(fs::path(exportedPath).make_preferred())).find("#cba321")!=std::string::npos,
        "Portable profile lost CSS at a long but valid destination");
    for (const auto& entry:fs::directory_iterator(native))
        require(entry.path().extension()!=L".tmp","Pending theme file survived a successful save");
    std::puts("PASS long portable path atomic save replacement reopen export and cleanup");

    Model model(root);
    require(model.load().name == L"Ember", "Missing settings must load defaults");
    for (unsigned index = 0; index < 3; ++index) {
        auto theme = preset(index); auto parsed = parseTheme(serializeTheme(theme));
        require(parsed.colors == theme.colors && parsed.name == theme.name, "Preset JSON round trip failed");
    }
    auto framed = preset(1);
    require(framed.framing.centeredFill(), "Legacy placement defaults");
    framed.framing = {true, 1.75, 0.25, 1};
    model.save(framed);
    const auto savedFrame = model.load().framing;
    require(savedFrame.fit && savedFrame.zoom == 1.75 && savedFrame.x == 0.25 && savedFrame.y == 1, "Framing round trip");
    const auto nativeFrame = json(root / L".local/native/config.json");
    require(nativeFrame.GetNamedBoolean(L"wallpaper_fit") && nativeFrame.GetNamedNumber(L"wallpaper_zoom") == 1.75 &&
        nativeFrame.GetNamedNumber(L"wallpaper_x") == 0.25 && nativeFrame.GetNamedNumber(L"wallpaper_y") == 1, "Renderer framing");
    framed.framing.zoom = 4.01;
    rejects([&] { model.save(framed); }, "Oversized zoom");
    framed.framing.zoom = 1;
    framed.framing.y = -0.01;
    rejects([&] { model.save(framed); }, "Negative alignment");
    auto theme = preset(1); theme.name = L"夜の部屋 — Café"; theme.wallpaperOpacity = 0; theme.panelOpacity = 1; theme.radiusScale = 0;
    auto revision = model.save(theme);
    require(revision.size() == 36, "Save must create a revision UUID");
    require(model.load().name == theme.name && model.load().wallpaperOpacity == 0 && model.load().radiusScale == 0, "Unicode or zero-valued settings were lost");
    const auto configPath = root / L".local/native/config.json";
    require(utf8(json(configPath).GetNamedString(L"betterphoenix_revision").c_str()) == revision, "Native config must publish the requested revision");
    const auto lastGood = read(root / L".local/theme.json"), lastConfig = read(configPath);
    auto bad = theme; bad.panelOpacity = std::numeric_limits<double>::quiet_NaN();
    rejects([&] { model.save(bad); }, "NaN opacity");
    rejects([&] { parseTheme("{ broken json"); }, "Malformed JSON");
    rejects([&] { parseTheme(std::string("\xff", 1)); }, "Invalid UTF-8");
    bad = theme; bad.wallpaperAsset = L"assets/../../outside.png";
    rejects([&] { model.save(bad); }, "Traversal asset");
    require(read(root / L".local/theme.json") == lastGood && read(configPath) == lastConfig, "Rejected save must preserve the previous theme and native config");

    const auto statusPath = root / L".local/native/status.json";
    require(!model.nativeStatus().online, "Missing status cannot count as applied");
    receipt(statusPath, status(revision, L"presented"));
    require(model.nativeStatus().online && model.nativeStatus().presented, "Matching live frame receipt should be presented");
    receipt(statusPath, status("older-revision", L"presented"));
    require(model.nativeStatus().online && !model.nativeStatus().presented && model.nativeStatus().phase == L"pending", "Older frame receipt must remain pending");
    auto rendererError = status("older-revision", L"error");
    rendererError.Insert(L"message", JsonValue::CreateStringValue(L"Wallpaper resources could not be decoded."));
    receipt(statusPath, rendererError);
    const auto errorStatus = model.nativeStatus();
    require(errorStatus.online && !errorStatus.presented && errorStatus.phase == L"error" && errorStatus.message == L"Wallpaper resources could not be decoded.",
            "Explicit renderer errors must survive a revision mismatch");
    rendererError.Insert(L"message", JsonValue::CreateNumberValue(123));
    receipt(statusPath, rendererError);
    require(model.nativeStatus().online && model.nativeStatus().phase == L"error" && !model.nativeStatus().message.empty(), "Malformed optional error text must use the safe error fallback");
    receipt(statusPath, status(revision, L"unknown-phase"));
    require(!model.nativeStatus().online && !model.nativeStatus().presented, "Unsupported renderer phases must be rejected");
    auto malformedPhase = status(revision, L"presented"); malformedPhase.Insert(L"phase", JsonValue::CreateBooleanValue(true));
    receipt(statusPath, malformedPhase);
    require(!model.nativeStatus().online, "Renderer phase must have the schema's string type");
    receipt(statusPath, status(revision, L"resources-ready"));
    require(!model.nativeStatus().presented, "Resource loading cannot count as a presented frame");
    receipt(statusPath, status(revision, L"presented", 10000));
    require(!model.nativeStatus().online, "Stale heartbeat cannot count as an active client");
    receipt(statusPath, status(revision, L"presented", -10000));
    require(!model.nativeStatus().online, "Future heartbeat cannot count as an active client");
    auto wrongProcess = status(revision, L"presented"); wrongProcess.Insert(L"processCreationTime", JsonValue::CreateStringValue(L"1"));
    receipt(statusPath, wrongProcess);
    require(!model.nativeStatus().online, "Reused process identity must be rejected");
    write(statusPath, "not json"); require(!model.nativeStatus().online, "Corrupt status must be handled safely");
    rejects([&] { model.openNormally(root / L"missing/Discord.exe"); }, "Unrecognized normal launch");
    rejects([&] { model.launchClient(root / L"missing/Discord.exe", true); }, "Missing native payload dry run");
}
void testShortcutProfile(const fs::path& root) {
    namespace keys=bp::shortcuts;
    for (const WORD key:{static_cast<WORD>(VK_F8),MAKEWORD('T',HOTKEYF_SHIFT|HOTKEYF_CONTROL),
                          MAKEWORD(VK_OEM_COMMA,HOTKEYF_CONTROL),MAKEWORD(VK_OEM_PERIOD,HOTKEYF_CONTROL),
                          MAKEWORD(VK_F11,HOTKEYF_SHIFT),MAKEWORD(VK_F23,HOTKEYF_CONTROL)})
        require(keys::supported(key),"Supported plugin shortcut rejected");
    for (const WORD key:{static_cast<WORD>('T'),static_cast<WORD>(VK_F12),MAKEWORD(VK_F8,HOTKEYF_ALT),
                          MAKEWORD(VK_OEM_PERIOD,0),MAKEWORD(VK_OEM_COMMA,HOTKEYF_SHIFT),
                          MAKEWORD('S',HOTKEYF_CONTROL),MAKEWORD(VK_F1,HOTKEYF_EXT)})
        require(!keys::supported(key),"Unexpected shortcut permission");
    require(keys::label(MAKEWORD(VK_OEM_COMMA,HOTKEYF_CONTROL))==L"Ctrl+Comma" &&
        keys::label(MAKEWORD(VK_OEM_PERIOD,HOTKEYF_CONTROL))==L"Ctrl+Period","Punctuation labels");
    require(keys::label(VK_F8)==L"F8" && keys::label(MAKEWORD('G',HOTKEYF_CONTROL|HOTKEYF_SHIFT))==
        L"Ctrl+Shift+G","Shortcut label");
    const auto profile=root/L"shortcuts";
    fs::create_directories(profile/L"plugins");
    const Model model(profile);
    require(model.loadShortcuts().empty(),"Unexpected shortcut on first launch");
    const auto file=profile/L"plugins"/L"Example.plugin.js";
    std::ofstream(file,std::ios::binary)<<"abc";
    const auto digest=model.shortcutSource(file);
    require(digest==L"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","Plugin source digest");
    keys::Grants grants{{VK_F8,{L"example",digest}},{VK_F9,{L"example",digest}}};
    model.saveShortcuts(grants);
    require(Model(profile).loadShortcuts()==grants,"Shortcut persistence");
    const auto grantPath=profile/L".local"/L"plugin-shortcuts.json";
    const auto originalGrants=read(grantPath);
    grants.at(VK_F9).selection=true;
    model.saveShortcuts(grants);
    require(Model(profile).loadShortcuts()==grants && read(grantPath)!=originalGrants,
        "Selection and keyboard grants must remain distinct");
    grants.at(VK_F9).selection=false;
    model.saveShortcuts(grants);
    require(read(grantPath)==originalGrants,"Standard shortcut grants lost compatibility");
    std::ofstream(file,std::ios::binary)<<"def";
    require(model.shortcutSource(file)!=digest,"Changed source retained approval");
    const auto settings=profile/L".local"/L"plugin-shortcuts.json";
    rejects([&]{model.shortcutSource(settings);},"Shortcut source must live in plugins");
    const auto original=read(settings);
    grants['A']={L"example",digest};
    rejects([&]{model.saveShortcuts(grants);},"Text key allowed");
    require(read(settings)==original,"Invalid chord changed saved shortcuts");
    grants.erase('A');
    grants.at(VK_F8).digest+=L"x";
    rejects([&]{model.saveShortcuts(grants);},"Invalid shortcut digest");
    std::ofstream(settings)<<"{}";
    rejects([&]{model.loadShortcuts();},"Invalid shortcut file");
    model.saveShortcuts({});
    require(model.loadShortcuts().empty(),"Revoked shortcuts came back");
}

void testImages(const fs::path& root) {
    Model model(root);
    const auto inputs = root / L"test-inputs"; fs::create_directories(inputs);
    const auto source = inputs / L"Wallpaper café.png"; makeImage(source, 5, 3);
    const auto original = read(source);
    const auto image = model.importImage(source);
    require(image.width == 5 && image.height == 3 && image.sourceWidth == 5 && image.sourceBytes == original.size(), "Imported image metadata is incorrect");
    require(image.assetPath.size() == 75 && image.file.extension() == L".png", "Image must be a content-addressed PNG");
    require(image.displayName == source.filename().wstring(), "Source basename should be preserved");
    require(read(source) == original, "Import must preserve the source image");
    const auto reopened = Model(root).imageInfo(image.assetPath);
    require(reopened.displayName == image.displayName && reopened.sourceBytes == image.sourceBytes, "Image details must survive reopening");
    require(model.importImage(source).assetPath == image.assetPath, "Identical images should reuse one content-addressed asset");
    const std::string fill="linear-gradient(to right, #ff0000 50%, rgba(0,0,255,0.5) 50%)";
    const auto painted=importGradient(root,fill,4,3);
    const auto gradientInfo=Model(root).imageInfo(painted.assetPath);
    require(painted.width==4 && painted.height==3 && painted.gradient==fill && gradientInfo.gradient.empty() &&
        gradientInfo.displayName==L"CSS gradient" && painted.file==gradientInfo.file &&
        importGradient(root,fill,4,3).assetPath==painted.assetPath &&
        importGradient(root,fill,4,3,{{wallpaper::Effect::blur,1}}).assetPath!=painted.assetPath &&
        image.gradient.empty() && reopened.gradient.empty(),"CSS gradient persistence or caching");
    {
        winrt::com_ptr<IWICImagingFactory> imaging;
        winrt::check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(imaging.put())));
        const auto readPixels=[&](const fs::path& path) {
            winrt::com_ptr<IWICBitmapDecoder> decoder;
            winrt::check_hresult(imaging->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,
                WICDecodeMetadataCacheOnLoad,decoder.put()));
            winrt::com_ptr<IWICBitmapFrameDecode> frame;
            winrt::check_hresult(decoder->GetFrame(0,frame.put()));
            winrt::com_ptr<IWICBitmapSource> colors;
            winrt::check_hresult(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA,frame.get(),colors.put()));
            std::array<BYTE,4*4*3> output{};
            winrt::check_hresult(colors->CopyPixels(nullptr,16,static_cast<UINT>(output.size()),output.data()));
            return output;
        };
        const auto radial=importGradient(root,
            "radial-gradient(circle 1px at 1.5px 1.5px, red 99%, #0000ff80 99%)",4,3);
        const auto dots=readPixels(radial.file);
        for (int z=0;z<12;++z) {
            const auto* px=dots.data()+4*z;
            require(z==5 ? px[0]==255 && px[1]==0 && px[2]==0 && px[3]==255 :
                px[0]==0 && px[1]==0 && px[2]==255 && px[3]==128,
                "Radial position, transparency or radius changed after PNG encoding");
        }
        const auto output=readPixels(painted.file);
        for (int y=0;y<3;y++) for (int x=0;x<4;x++) {
            const auto* px=output.data()+16*y+4*x;
            require(x<2 ? px[0]==255 && px[1]==0 && px[2]==0 && px[3]==255 :
                px[0]==0 && px[1]==0 && px[2]==255 && px[3]==128,
                "Gradient changed direction, transparency or hard stop after PNG encoding");
        }
    }
    const std::string otherFill="linear-gradient(to right, red 50%, rgba(0,0,255,0.5) 50%)";
    const auto selected=importGradient(root,otherFill,4,3);
    require(selected.assetPath==painted.assetPath && selected.gradient!=painted.gradient,
            "Equivalent gradients should share only the encoded pixels");
    Theme first=preset(0);
    first.wallpaperAsset=painted.assetPath;
    first.wallpaperGradient=painted.gradient;
    auto second=first;
    second.wallpaperGradient=selected.gradient;
    require(parseTheme(serializeTheme(first)).wallpaperGradient==fill &&
            parseTheme(serializeTheme(second)).wallpaperGradient==otherFill,
            "Shared gradient metadata crossed profiles");
    second.wallpaperGradient="url(local-file.png)";
    rejects([&]{serializeTheme(second);},"Unvalidated wallpaper metadata");
    first.wallpaperAsset.clear();
    rejects([&]{serializeTheme(first);},"Gradient without approved pixels");
    rejects([&]{importGradient(root,fill,0,4);},"Empty gradient width");
    rejects([&]{importGradient(root,fill+", URL(fake)",4,2);},"Layered background");
    rejects([&]{importGradient(root,fill+std::string(512,' '),4,2);},"Oversized gradient");
    rejects([&]{importGradient(root,fill,4,3,{{wallpaper::Effect::blur,100}});},"Invalid gradient blur");
    // A transparent pixel's hidden RGB must never tint its opaque neighbors.
    std::vector<std::uint8_t> row{255,0,0,0, 0,0,255,255, 255,0,0,0};
    wallpaper::blur(row,3,1,1);
    require(row[0]==0 && row[2]==255 && row[3]>0 && row[3]<255 &&
            row[4]==0 && row[6]==255 && row[7]<255 && row[3]==row[11],
            "Wallpaper blur lost alpha or introduced a colored fringe");
    std::vector<std::uint8_t> solid(11*9*4,155);
    const auto flat=solid;
    wallpaper::blur(solid,11,9,32);
    require(solid==flat,"Blur darkened a solid background or its edges");
    const auto blurred=model.importImage(source,{{wallpaper::Effect::blur,5}});
    require(blurred.assetPath!=image.assetPath && read(source)==original &&
        importLinkedImage(root,L"images.example",original,{{wallpaper::Effect::blur,5}}).assetPath==blurred.assetPath &&
        Model(root).imageInfo(blurred.assetPath).width==5 &&
        model.importImage(source).assetPath==image.assetPath,"Blur import, original or offline copy");
    rejects([&] { model.importImage(source,{{wallpaper::Effect::blur,100}}); },"Invalid wallpaper blur");
    using wallpaper::Effect;
    using wallpaper::Filters;
    const auto pixel=[](const char* sheet,std::vector<std::uint8_t> sample={255,0,0,180}) {
        const auto parsed=background_css::filters(sheet);
        require(parsed.has_value(),"Wallpaper filter test syntax");
        wallpaper::applyFilters(sample,1,1,*parsed);
        return sample;
    };
    using Pixel=std::vector<std::uint8_t>;
    require(pixel("sepia()")==Pixel{100,89,69,180} && pixel("grayscale()")==Pixel{54,54,54,180} &&
            pixel("saturate(0)")==Pixel{54,54,54,180} && pixel("hue-rotate(90deg)")==Pixel{0,91,0,180},
            "CSS wallpaper channel matrices");
    require(pixel("brightness(.5) invert() opacity(50%)")==Pixel{127,255,255,90} &&
            pixel("invert() brightness(.5) opacity(50%)")==Pixel{0,128,128,90} &&
            pixel("contrast(0)")==Pixel{128,128,128,180} &&
            pixel("brightness(200%) brightness(50%)")==Pixel{128,0,0,180},
            "Ordered wallpaper operations, saturation or independent alpha");
    const Pixel reference{73,164,214,38};
    require(pixel("hue-rotate(1turn) sepia(0) saturate() contrast() invert(0) opacity()",reference)==reference,
            "Identity filters changed RGBA");
    const Filters chain{{Effect::invert,1},{Effect::blur,2},{Effect::opacity,.4}};
    const auto filtered=model.importImage(source,chain);
    require(filtered.assetPath!=image.assetPath && filtered.assetPath!=blurred.assetPath &&
            importLinkedImage(root,L"wall.example",original,chain).assetPath==filtered.assetPath &&
            importGradient(root,fill,4,3,chain).assetPath!=painted.assetPath &&
            model.importImage(source).assetPath==image.assetPath && read(source)==original,
            "Local, linked and gradient filter import");
    auto unchanged=reference;
    rejects([&]{wallpaper::applyFilters(unchanged,1,1,{{Effect::invert,.5},{Effect::blur,100}});},
            "Malformed filters rejected before mutation");
    require(unchanged==reference,"Partially applied invalid filter chain");
    // Exercise MAX_PATH on normal short CI checkouts as well as deep build trees.
    const auto deep = root / std::wstring(root.native().size()<186 ? 186-root.native().size() : 5,L'd');
    fs::create_directories(deep);
    const auto saved = Model(deep).importImage(source);
    const auto restored = Model(deep).imageInfo(saved.assetPath);
    require((deep / L".local" / saved.assetPath).native().size()>=MAX_PATH &&
            restored.displayName==image.displayName && read(restored.file)==read(saved.file) &&
            Model(deep).importImage(source).assetPath==saved.assetPath,
            "Reopen and reuse an image when its hashed filename exceeds MAX_PATH");
    const auto linked=importLinkedImage(root,L"images.example",original);
    require(linked.assetPath==image.assetPath && Model(root).imageInfo(linked.assetPath).displayName==L"images.example",
            "Linked background failed native normalization or offline reopen");
    const auto goodBytes=read(image.file);
    rejects([&]{importLinkedImage(root,L"images.example","<html>error</html>");},"Linked non-image");
    rejects([&]{importLinkedImage(root,L"images.example",original.substr(0,10));},"Truncated linked image");
    rejects([&]{importLinkedImage(root,L"images.example",std::string(maxLinkedImageBytes+1,'a'));},"Oversize linked image");
    require(read(image.file)==goodBytes && model.imageInfo(image.assetPath).width==5,"Failed import damaged asset");
    const auto pasted = importPastedImage(root, std::vector<BYTE>(original.begin(), original.end()), false);
    require(pasted.assetPath == image.assetPath && pasted.displayName == L"Pasted image", "Pasted PNG should use the normal importer");
    BITMAPINFOHEADER dibHeader{};
    dibHeader.biSize = sizeof(dibHeader); dibHeader.biWidth = 3; dibHeader.biHeight = -2;
    dibHeader.biPlanes = 1; dibHeader.biBitCount = 24;
    std::vector<BYTE> dib(sizeof(dibHeader) + 24, 0x88);
    std::memcpy(dib.data(), &dibHeader, sizeof(dibHeader));
    const auto bitmap = importPastedImage(root, dib, true);
    require(bitmap.width == 3 && bitmap.height == 2 && bitmap.file.extension() == L".png", "Clipboard DIB conversion");
    dib.pop_back();
    rejects([&] { importPastedImage(root, dib, true); }, "Truncated DIB");
    dibHeader.biWidth = 60000; dibHeader.biHeight = 60000;
    std::memcpy(dib.data(), &dibHeader, sizeof(dibHeader));
    rejects([&] { importPastedImage(root, dib, true); }, "Oversized DIB");
    rejects([&] { importPastedImage(root, { 0, 1, 2 }, true); }, "Missing DIB header");
    const auto wideSource = inputs / L"wide.png"; makeImage(wideSource, 4200, 2);
    const auto resized = model.importImage(wideSource);
    require(resized.width == 4096 && resized.height >= 1 && resized.sourceWidth == 4200, "Image import must enforce the 4096-pixel derived edge limit");
    const auto rotatedSource = inputs / L"portrait-orientation.jpg"; makeImage(rotatedSource, 2, 3, true, 6);
    const auto rotated = model.importImage(rotatedSource);
    require(rotated.width == 3 && rotated.height == 2 && rotated.sourceWidth == 2 && rotated.sourceHeight == 3, "EXIF orientation must be applied before publishing the PNG");

    auto theme = preset(0); theme.wallpaperAsset = image.assetPath;
    model.save(theme);
    const auto priorTheme = read(root / L".local/theme.json"), priorConfig = read(root / L".local/native/config.json"), priorCss = read(root / L".local/native/themes/betterphoenix.theme.css");
    const unsigned char header[] = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,2,0,0,0,3};
    const std::string corrupt(reinterpret_cast<const char*>(header), sizeof(header));
    const auto corruptSource = inputs / L"header-only.png"; write(corruptSource, corrupt);
    rejects([&] { model.importImage(corruptSource); }, "Header-only PNG import");
    require(model.load().wallpaperAsset == image.assetPath, "Failed import must keep the previously selected asset");
    const auto corruptAsset = L"assets/" + hash(corrupt) + L".png";
    write(extendedFilePath((root / L".local" / corruptAsset).make_preferred()), corrupt);
    auto bad = theme; bad.wallpaperAsset = corruptAsset;
    rejects([&] { model.imageInfo(corruptAsset); }, "Hash-valid but undecodable saved PNG");
    rejects([&] { model.save(bad); }, "Saving corrupt existing image");
    rejects([&] { model.exportTheme(bad); }, "Exporting corrupt existing image");
    require(read(root / L".local/theme.json") == priorTheme && read(root / L".local/native/config.json") == priorConfig && read(root / L".local/native/themes/betterphoenix.theme.css") == priorCss,
            "Corrupt image validation must precede every theme/native write");
    require(!fs::exists(root / L"exports"), "Corrupt export must not publish an output directory");
    rejects([&] { model.imageInfo(L"assets/../test-inputs/Wallpaper café.png"); }, "Escaping saved image path");
    rejects([&] { model.imageInfo(L"https://example.test/image.png"); }, "Remote image path");
    const auto output = model.exportTheme(theme);
    require(read(output / L"themes/wallpaper.png") == read(image.file), "Portable export must include its validated image");
    require(read(output / L"themes/betterphoenix.theme.css").find("./wallpaper.png") != std::string::npos, "Portable export CSS must use a relative image path");
    require(json(output / L"config.json").GetNamedString(L"wallpaper_file").empty(), "Portable config cannot override the relative CSS image");
    require(read(output / L"themes/betterphoenix.theme.css").find(utf8(root.wstring())) == std::string::npos, "Portable CSS cannot retain a workstation path");
    const auto exportBefore = read(output / L"themes/betterphoenix.theme.css");
    rejects([&] { model.exportTheme(bad); }, "Corrupt replacement export");
    require(read(output / L"themes/betterphoenix.theme.css") == exportBefore, "Failed replacement export must retain the last good bundle");
    require(read(source) == original, "Save and export must preserve the user-selected source");
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) { std::cerr << "Usage: desktop-core-tests <isolated-project-test-workspace> <theme-contract.json>\n"; return 2; }
    fs::path testRoot;
    const HRESULT apartment = RoInitialize(RO_INIT_SINGLETHREADED);
    if (FAILED(apartment)) { std::cerr << "Windows runtime initialization failed\n"; return 1; }
    int result = 0;
    try {
        if (std::wstring_view(argv[1])==L"--repository-css") {
            inspectRepositoryStyles(fs::path(argv[2]));
            RoUninitialize();
            return 0;
        }
        fs::path workspace(argv[1]);
        if (!workspace.is_absolute()) throw std::runtime_error("Pass an absolute project-owned fixture directory");
        fs::create_directories(workspace); workspace = fs::canonical(workspace);
        testRoot = workspace / (L"native-core-" + unique()); fs::create_directory(testRoot);
        testStartLink(testRoot);
        testEnabledPlugins(testRoot);
        testLocalLibraries(testRoot);
        testPluginPreferences(testRoot);
        testContract(fs::path(argv[2]));
        testWatchedCss(testRoot);
        testImportedTokens(testRoot);
        testThemeSource(testRoot); testMixedImports(testRoot); testLinkedCss(); testBetterDiscordCatalog(testRoot); testRelativeImages(testRoot); testWallpaperCss(); testCssCascade(testRoot); testRegisteredSwitches(testRoot); testPaletteAlpha(testRoot); testGradients(); testQuickCss(testRoot); testThemeSharing(testRoot); testRepositoryStyles(); testThemeLibrary(testRoot); testDiscovery(testRoot); testPluginClient(testRoot); testModel(testRoot); testImages(testRoot); testShortcutProfile(testRoot);
        std::cout << "PASS: Native desktop core: " << checks << " checks passed (shared theme contract, WIC images, persistence, receipts, portable export).\n";
        // This unique task-owned directory is the only recursive cleanup target.
        const auto physical = fs::canonical(testRoot);
        if (physical.parent_path() != workspace || physical.filename().wstring().rfind(L"native-core-", 0) != 0) throw std::runtime_error("Fixture cleanup target left its workspace");
        fs::remove_all(bp::extendedFilePath(physical));
    } catch (const winrt::hresult_error& error) {
        std::cerr << "Native desktop core failed: " << utf8(error.message().c_str()) << "\n"; result = 1;
    } catch (const std::exception& error) {
        std::cerr << "Native desktop core failed: " << error.what() << "\n"; result = 1;
    }
    RoUninitialize();
    return result;
}
