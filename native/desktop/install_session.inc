// SPDX-License-Identifier: Apache-2.0
// Included in App. A normal start is the only automatic launch request. A
// later Discord exit must never create a restart loop.
    bool startRequested_{},startingInstalled_{},managing_{};

    void manageInstallation() {
        if (managing_ || closing_ || updateRestarting_) return;
        if (!options_.settings || busy_ || dirty_ || plugins_.switching() || quitWait_.pending() ||
            !IsWindowEnabled(hwnd_)) {
            MessageBoxW(hwnd_,options_.settings ?
                L"Finish any current action and save your changes before changing the installation." :
                L"Quit the recovery window, then run BetterPhoenix with --setup.",
                L"BetterPhoenix Setup",MB_OK|MB_ICONINFORMATION);
            return;
        }
        managing_=true;
        struct Guard { bool& flag; ~Guard(){ flag=false; } } guard{managing_};
        clearSettings();
        Installer installer(model_);
        const auto action=installer.run(instance_,hwnd_);
        if (closing_ || action==Installer::Result::cancelled) return;
        if (action==Installer::Result::removed) {
            startRequested_=false;
            PostMessageW(hwnd_,WM_CLOSE,0,0);
            return;
        }
        options_.channel=model_.installedChannel();
        manualClient_.clear();
        options_.justInstalled=true;
        startRequested_=!options_.channel.empty();
        scanned_=false;
        if (!busy_) scanClients();
    }

    void startInstalled() {
        if (!startRequested_ || busy_ || managing_ || updateRestarting_ || closing_ || quitWait_.pending()) return;
        if (!scanned_) { scanClients(); return; }
        startRequested_=false;
        const auto choices=bp::installationChoices(clients_);
        const auto match=std::find_if(choices.begin(),choices.end(),[&](const auto& c){
            return c.channel==options_.channel;
        });
        if (match==choices.end()) { manageInstallation(); return; }
        const auto client=settingsClient();
        const bool running=match->running || client || pluginClient_.ambiguous;
        if (options_.justInstalled) {
            options_.justInstalled=false;
            tray_.notice(running ?
                L"In Discord, open User Settings → BetterPhoenix. To connect themes, quit Discord and reopen BetterPhoenix." :
                L"Open User Settings → BetterPhoenix in Discord to customize your client.");
        }
        if (running) {
            if (client) SetForegroundWindow(client);
            else tray_.notice(L"Restore the Discord Phoenix window to open BetterPhoenix in User Settings.");
            return;
        }
        if (dirty_) {
            tray_.notice(L"Save your changes before reconnecting Discord.");
            return;
        }
        selectedClient_=match->executable;
        SetWindowTextW(control(kClientPath),selectedClient_.c_str());
        launch(false,true);
        startingInstalled_=busy_;
    }
    void reopenInstalled() {
        if (managing_ || closing_ || updateRestarting_) return;
        if (options_.channel.empty() || settingsClient() || quitWait_.pending()) { showEditor(); return; }
        // Inventory can change while the host is in the notification area.
        startRequested_=true;
        manualClient_.clear();
        scanned_=false;
        startInstalled();
    }
