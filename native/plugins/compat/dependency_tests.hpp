// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../host.hpp"
#include "../version_range.hpp"
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace bp::test {

inline bool versionComparisons() {
    using namespace package::versions;
    struct Case { const wchar_t* range; const wchar_t* installed; bool matches; };
    constexpr Case checks[]{
        Case{L"1.2.3",L"1.2.3+build.009",true}, {L"=1.2.3",L"v1.2.3",true},
        {L"~1.2.3",L"1.2.999",true}, {L"~1.2.3",L"1.3.0",false},
        {L"^1.2.3",L"1.3.0",true}, {L"^1.2.3",L"2.0.0",false},
        {L"^1.2.3",L"1.2.2",false}, {L"^1.2.3",L"1.4.0-beta",false},
        {L"^0.2.5",L"0.2.71",true}, {L"^0.2.5",L"0.3.0",false},
        {L"^0.0.3",L"0.0.4",false}, {L"~0.0.3",L"0.0.4",true},
        {L">=1.2.3 <2.0.0",L"1.2.3",true}, {L"> 1.2.3 <= 1.2.5",L"1.2.3",false},
        {L">=1.2.3 <2.0.0",L"2.0.0",false}, {L"=1.0.0-a",L"1.0.0-a.1",false},
        {L"^1.2.3-beta.2",L"1.2.3-beta.10",true}, {L"^1.2.3-beta.2",L"1.2.4-beta.10",false},
        {L">1.2.3-8",L"1.2.3-a",true}, {L">1.2.3-a",L"1.2.3",true},
        {L">9.0.0",L"100000000000000000000000000000000.0.1",true},
        {L">=0.0.0",L"",false}, {L">=0.0.0",L"unversioned",false},
        {L">=0.0.0",L"1.0.1.0",false}
    };
    for (const auto& input:checks) {
        if (!Range::parse(input.range) || accepts(input.range,input.installed)!=input.matches) {
            std::printf("FAIL %ls compared with %ls\n",input.installed,input.range);return false;
        }
    }
    for (const auto* bad:{L"",L" ",L"1",L"1.2",L"1.0.",L".1.2",L"1..2",L"01.2.3",L"1.01.0",
        L"1.2.3-01",L"1.2.3-alpha..one",L"1.2.3+",L"1.2.3+q.",L"1.2.3+?.0",
        L"^1.0.0 || 2.0.0",L"^1.0.0\n",L">=",L"=<1.0.0",L"1.2.3 1.2.3 1.2.3 1.2.3 1.2.3"})
        if (Range::parse(bad)) return false;
    return !Range::parse(std::wstring(257,L'1'));
}

inline bool dependencyVersions(const fs::path& workspace,const fs::path& exe) {
    if (!versionComparisons()) {std::puts("FAIL version comparisons");return false;}
    const auto dir=workspace/L"versioned";
    if (!fs::create_directory(dir)) return false;
    PluginHost host(dir);
    host.isolateScripts(exe);
    const auto fail=[&](const char* stage) {
        std::printf("FAIL versioned activation %s %ls\n",stage,host.status(L"Consumer").c_str());
        return false;
    };
    const auto manifest=[](const fs::path& target,const char* version,const char* requirements) {
        std::ofstream file(target/L"plugin.json",std::ios::binary);
        file<<R"({"runtime":"js","entry":"index.js","api":1,"id":")"<<target.filename().string()
            <<R"(","version":")"<<version<<R"(","dependencies":)"<<requirements<<"}";
        file.close();
        if (!file) throw std::runtime_error("Could not write test manifest");
    };
    const auto install=[&](const wchar_t* name,const char* version,const char* requirements) {
        const auto folder=dir/name;
        if (!fs::create_directory(folder)) throw std::runtime_error("Unexpected test package");
        manifest(folder,version,requirements);
        std::ofstream(folder/L"index.js")<<"module.exports=class {start(){} stop(){}};";
        return host.installScript(folder);
    };
    for (const auto& [key,value]:std::array{
        std::pair{L"Rule",R"({"Base":"~wrong"})"},std::pair{L"Number",R"({"Base":3})"},
        std::pair{L"NoId",R"({"":"1.2.3"})"}}) {
        bool rejected=false;
        try { install(key,"1.0.0",value); } catch (const std::exception&) { rejected=true; }
        if (!rejected || fs::exists(dir/L"plugins"/key)) return fail("invalid dependency installed");
    }
    const auto base=install(L"Base","1.1.9","[]");
    const auto consumer=install(L"Consumer","1.0.0",R"({"Base":"^1.2.3"})");
    const auto linked=install(L"Linked","1.0.0",R"(["Consumer"])");
    host.scan();
    const auto issue=host.plan(linked,true).error;
    if (issue.find(L"^1.2.3")==issue.npos || issue.find(L"1.1.9")==issue.npos ||
        host.setEnabled(linked,true,{base,consumer}) || host.hasRunning()) return fail("transitive mismatch");
    manifest(dir/L"plugins/Base","1.9.0+test","[]");
    host.scan();
    if (host.setEnabled(linked,true) || !host.setEnabled(linked,true,{base,consumer})) return fail("confirmation");
    const auto running=[&]{
        unsigned n=0;
        for (const auto& entry:host.scan()) {
            if (entry.enabled!=entry.running) return -1;
            n+=entry.running;
        }
        return int(n);
    };
    if (running()!=3) return fail("activation");
    host.stopAll();host.scan();host.startEnabled();
    if (running()!=3 || !host.setEnabled(linked,false)) return fail("restart");
    manifest(dir/L"plugins/Consumer","1.0.0",R"({"Base":">=2.0.0"})");
    if (host.reload(consumer) || running()!=1 || host.status(consumer).find(L">=2.0.0")==std::wstring::npos)
        return fail("incompatible reload");
    if (!host.setEnabled(base,false) || running()!=0) return fail("cleanup");
    std::puts("PASS linked versions compare, reject before startup, confirm, restart and retire incompatible reload");
    return true;
}
} // namespace bp::test
