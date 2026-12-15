// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace bp::css::neutral {
// Public surface names and numeric design tokens. See VENCORD_COMPAT.md.
// These are the host's semantic color slots, shared by the desktop compiler
// and the local stylesheet. The accent and border have no neutral alias.
struct Mode {
    std::wstring_view id;
    std::array<unsigned,8> slots;
};
inline constexpr Mode modes[] = {
    {L"dark",     {73,69,66,64,0,0, 4,23}},
    {L"light",    { 4, 2, 2, 1,0,0,72,41}},
    {L"darker",   {92,86,82,79,0,0, 5,29}},
    {L"midnight", {100,100,100,96,0,0,12,35}}
};
inline unsigned number(std::wstring_view mode, size_t slot) {
    if (slot<8) for (const auto& m:modes) if (mode==m.id) return m.slots[slot];
    return 0;
}
inline constexpr std::string_view address="betterphoenix:styles/tokens.css";

// The public sheet is immutable and identical for every worker. It never
// contains the user's Quick CSS, plugin list, assets or filesystem paths.
inline const std::string& stylesheet() {
    static const std::string source=[] {
        struct Sample { unsigned number; const char* hsl; };
        constexpr Sample samples[]={
            {1,"0 0% 100%"}, {2,"0 0% 98.431%"}, {4,"240 4.348% 95.49%"},
            {5,"240 6.667% 94.118%"}, {12,"225 4.878% 83.922%"}, {23,"231.429 4.348% 68.431%"},
            {29,"232.5 3.96% 60.392%"}, {35,"233.333 3.704% 52.353%"}, {41,"234 4.425% 44.314%"},
            {64,"232.5 6.557% 23.922%"}, {66,"232.5 6.897% 22.745%"}, {69,"231.429 6.542% 20.98%"},
            {72,"240 6.122% 19.216%"}, {73,"230 6.383% 18.431%"}, {79,"240 6.494% 15.098%"},
            {82,"240 5.882% 13.333%"}, {86,"240 7.143% 10.98%"}, {92,"240 5.263% 7.451%"},
            {96,"240 9.091% 4.314%"}, {100,"0 0% 0%"}
        };
        constexpr const char* tokens[]={"--background-base-lowest","--background-base-lower",
            "--background-base-low","--background-surface-high","","","--text-default","--text-muted"};
        std::string out=":root {\n";
        for (auto [id,hsl]:samples) {
            const auto key="--neutral-"+std::to_string(id);
            out+=key+"-hsl: "+hsl+";\n"+key+":hsl(var("+key+"-hsl));\n";
        }
        out+="}\n";
        for (const auto& mode:modes) {
            out+=".theme-";
            for (const auto c:mode.id) out+=static_cast<char>(c);
            out+=" {\n";
            for (size_t i=0;i<mode.slots.size();++i) if (mode.slots[i])
                out+=std::string(tokens[i])+":var(--neutral-"+std::to_string(mode.slots[i])+");\n";
            out+="}\n";
        }
        return out;
    }();
    return source;
}
} // namespace bp::css::neutral
