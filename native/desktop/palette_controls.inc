// SPDX-License-Identifier: Apache-2.0
// Included in App. These are the results of the existing preview compile.
// Drawing a button never reparses a theme or reads a file.
    unsigned cssColorMask_{};
    std::array<unsigned,8> colorSheets_{};
    std::array<unsigned,8> colorAlpha_{255,255,255,255,255,255,255,255};

    COLORREF activeColor(size_t index) const {
        if (const auto own=theme_.colorOverrides.at(index)) return *own;
        if (pluginColors_.mask & (1u<<index)) {
            const auto value=pluginColors_.rgb.at(index);
            return RGB(value>>16,value>>8,value);
        }
        if (cssPalette_) return cssPalette_->at(index);
        return theme_.colors.at(index);
    }
    const wchar_t* colorSource(size_t index) const {
        if (theme_.colorOverrides.at(index)) return L"Custom";
        if (pluginColors_.mask & (1u<<index)) return L"Plugin";
        if (!(cssColorMask_ & (1u<<index))) return L"Palette";
        return colorSheets_[index] ? L"Theme" : L"Quick CSS";
    }
    std::wstring colorCode(size_t index) const {
        const auto value=activeColor(index);
        wchar_t code[10]{};
        swprintf_s(code,L"#%02X%02X%02X%02X",GetRValue(value),GetGValue(value),GetBValue(value),colorAlpha_[index]);
        if (colorAlpha_[index]==255) code[7]=0;
        return code;
    }
    void refreshColorControls() {
        for (size_t i=0;i<kColorNames.size();++i) {
            const auto caption=std::wstring(kColorNames[i])+L", "+colorCode(i)+L", "+colorSource(i);
            const auto child=control(kColorFirst+static_cast<int>(i));
            wchar_t previous[96]{};
            GetWindowTextW(child,previous,static_cast<int>(std::size(previous)));
            if (caption==previous) continue;
            SetWindowTextW(child,caption.c_str());
            InvalidateRect(child,nullptr,FALSE);
        }
        show(kRestoreColors,page_==0 && theme_.overrideMask());
    }
    void chooseColor(unsigned index) {
        const auto previous=activeColor(index);
        const auto next=bp::color_picker::choose(hwnd_,previous);
        if (!next || (*next==previous && colorAlpha_[index]==255)) return;
        // An unfinished draft must not turn a personal choice into an
        // invisible base-palette edit when the stylesheet recovers.
        if (!cssPalette_ || theme_.colorOverrides[index] || ((cssColorMask_|pluginColors_.mask) & (1u<<index)))
            theme_.colorOverrides[index]=*next;
        else theme_.colors[index]=*next;
        changed();
        showCssSummary();
    }
    void restoreColors() {
        const auto mask=theme_.overrideMask();
        if (!mask || busy_ || page_!=0) return;
        unsigned first=0;
        while (!(mask & (1u<<first))) ++first;
        unsigned restore=mask;
        if (mask & (mask-1u)) {
            RECT button{};
            if (!GetWindowRect(control(kRestoreColors),&button)) return;
            HMENU menu=CreatePopupMenu();
            if (!menu) return;
            bool ready=true;
            for (unsigned i=0;i<kColorNames.size();++i)
                if (mask & (1u<<i)) ready=ready && AppendMenuW(menu,MF_STRING,i+1,kColorNames[i]);
            constexpr int all=100;
            ready=ready && AppendMenuW(menu,MF_SEPARATOR,0,nullptr) && AppendMenuW(menu,MF_STRING,all,L"Restore all colors");
            const auto action=ready ? TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTALIGN|TPM_RIGHTBUTTON,
                button.right,button.bottom,0,hwnd_,nullptr) : 0;
            DestroyMenu(menu);
            if (!action) return;
            if (action!=all) {
                if (action<1 || static_cast<size_t>(action)>kColorNames.size()) return;
                first=static_cast<unsigned>(action-1);
                restore=1u<<first;
            }
        }
        for (unsigned i=0;i<kColorNames.size();++i)
            if (restore & (1u<<i)) theme_.colorOverrides[i].reset();
        changed();
        showCssSummary();
        SetFocus(control(kColorFirst+static_cast<int>(first)));
    }
