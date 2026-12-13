// SPDX-License-Identifier: Apache-2.0
// Build-time tool. Uses the same parser, defaults and schema as the desktop manager.
#include "quick_css.hpp"
#include "theme_source.hpp"
#include <iostream>

int wmain(int argc, wchar_t** argv) {
    try {
        const bool panel=argc==3 && std::wstring_view(argv[1])==L"--panel";
        if (!panel && argc!=2) throw std::runtime_error("Expected [--panel] and a local CSS file.");
        auto sheet=bp::theme_source::read(argv[panel ? 2 : 1]);
        const auto& file=sheet.entry;
        auto base = bp::preset(0);
        if (panel) {
            const auto result=bp::quick_css::compile(base,std::move(sheet.css));
            if (result.panelLimited || !result.panelSelectors)
                throw std::runtime_error("Expected a complete set of supported plugin selectors.");
            std::cout << result.panelCss;
            std::cerr << result.panelSelectors << " selectors, " << result.panelCss.size() << " bytes, "
                      << result.skipped << " skipped\n";
            return 0;
        }
        base.name = file.stem().wstring();
        if (base.name.size() > 6 && !_wcsicmp(base.name.c_str()+base.name.size()-6,L".theme"))
            base.name.resize(base.name.size() - 6);
        if (base.name.size() > 80) base.name = L"Imported";
        const auto result = bp::quick_css::compile(base, std::move(sheet.css), bp::quick_css::Target::paletteOnly);
        if (!result.mapped) throw std::runtime_error("No palette declarations found.");
        const auto contract = bp::serializeTheme(result.theme);
        if (bp::parseTheme(contract).colors != result.theme.colors)
            throw std::runtime_error("Palette failed to round-trip.");
        std::cout << result.mapped << " " << result.skipped << "\n" << contract;
        if (result.skipped) std::cerr << result.firstGap << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
