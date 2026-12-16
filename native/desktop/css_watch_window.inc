// SPDX-License-Identifier: Apache-2.0
// Session-only access. Never remember an external source or give a plugin
// the path. Saving uses the existing profile transaction and update signal.
bp::css_watch::Watch cssWatch_;
unsigned watchRetries_{};
ULONGLONG watchDue_{};

void stopCssWatch() {
    KillTimer(hwnd_,kWatchTimer);
    watchDue_=0;
    cssWatch_.stop();
}
void scheduleCssWatch(UINT delay) {
    watchDue_=GetTickCount64()+delay;
    if (!SetTimer(hwnd_,kWatchTimer,delay,nullptr)) {
        stopCssWatch();
        refreshEnabled();
        setMessage(L"Could not schedule a CSS update. Watching stopped.",true);
    }
}
void cssWatchEvent(WPARAM generation) {
    try {
        if (cssWatch_.change(generation)) {
            watchRetries_=2;
            scheduleCssWatch(300);
        }
    } catch (const std::exception& error) {
        stopCssWatch();
        refreshEnabled();
        setMessage(bp::wide(error.what()),true);
    }
}
void updateWatchedCss() {
    if (!watchDue_ || GetTickCount64()<watchDue_) return;
    KillTimer(hwnd_,kWatchTimer);
    watchDue_=0;
    if (closing_ || updateRestarting_ || !cssWatch_.active()) return;
    if (!theme_.useQuickCss || dirty_) {
        stopCssWatch();
        refreshEnabled();
        setMessage(L"Watching stopped. Your changes in BetterPhoenix take priority.");
        return;
    }
    if (busy_ || durableLayers_ || !IsWindowEnabled(hwnd_)) { scheduleCssWatch(350); return; }

    const auto file=cssWatch_.path();
    startJob(ResultKind::WatchedCss,nullptr,[this,file,snapshot=theme_](Result& result) mutable {
        result.retryCss=true;
        const auto css=bp::css_watch::read(file);
        result.retryCss=false;
        if (css==snapshot.quickCss) return;
        bp::theme_source::detail::imports(css,[](auto,auto,const auto&,auto) {
            throw std::runtime_error("Watch one self-contained file. Use Import CSS for themes with imports.");
        });
        // Validate this sheet independently. A supported rule on another
        // layer cannot make an empty or broken external save acceptable.
        const auto preview=bp::quick_css::compile(snapshot,css);
        if (!preview.mapped && !preview.hasEdges() && !preview.panelSelectors && !preview.hasImage())
            throw std::runtime_error("No supported styles in the watched file. Check your CSS and save again.");
        snapshot.quickCss=css;
        result.editor=bp::wide(css);
        result.revision=model_.save(snapshot,&result.pinnedColors);
        result.savedTheme=std::move(snapshot);
    });
}
void chooseCssWatch() {
    if (page_!=5 || report_ || busy_ || closing_ || updateRestarting_) return;
    if (cssWatch_.active()) {
        stopCssWatch();
        refreshEnabled();
        setMessage(L"Watching stopped. Your last saved Quick CSS stays in place.");
        return;
    }
    if (!readCssEditor()) return;
    if (dirty_ || !theme_.useQuickCss) {
        setMessage(theme_.useQuickCss ? L"Save your changes before watching a file." :
            L"Enable Quick CSS and save before watching a file.",true);
        return;
    }
    const auto files=chooseAddons(L"Watch one CSS file",L"CSS files\0*.css\0\0",false);
    if (files.size()!=1) return;
    try {
        const auto file=bp::css_watch::checkPath(files.front(),model_.root());
        const auto prompt=L"Replace Quick CSS with this file and automatically save its changes?\n\n"+
            file.wstring()+L"\n\nBetterPhoenix will only read this file. Editing a theme in the app or quitting stops watching.";
        if (MessageBoxW(hwnd_,prompt.c_str(),L"Watch CSS file",MB_ICONQUESTION|MB_YESNO|MB_DEFBUTTON2)!=IDYES)
            return;
        if (dirty_ || busy_ || closing_ || updateRestarting_ || !theme_.useQuickCss) {
            setMessage(L"The theme changed. Check Quick CSS before watching a file.",true);
            return;
        }
        cssWatch_.start(hwnd_,kWatchChanged,file,model_.root());
        watchRetries_=2;
        refreshEnabled();
        setMessage(L"Watching "+file.filename().wstring()+L". Save changes in your editor.");
        scheduleCssWatch(30);
    } catch (const std::exception& error) {
        stopCssWatch();
        refreshEnabled();
        setMessage(bp::wide(error.what()),true);
    }
}
