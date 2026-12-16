// SPDX-License-Identifier: Apache-2.0
// Part of the manager window. Only the user can add a shortcut permission.
    bp::shortcuts::Grants savedShortcuts_,verifiedShortcuts_,listening_;
    bp::shortcuts::Router shortcutRouter_;
    HWND shortcutClient_{};
    DWORD shortcutPid_{};
    bool shortcutEditor_=false,invalidShortcuts_=false;

    struct ShortcutRequest {
        LONG ticket{};
        WORD key{};
        WPARAM registration{};
        LPARAM chord{};
        bp::shortcuts::Grant grant;
        ULONGLONG expires{};
    } shortcutRequest_;
    unsigned shortcutGeneration_{};
    bp::shortcuts::SettingsLauncher settingsLauncher_;

    void cancelShortcutRequest() {
        shortcutRequest_={};
        settingsLauncher_.cancel();
    }
    bool currentShortcutRequest() {
        const auto& action=shortcutRequest_;
        if (!action.ticket || GetTickCount64()>=action.expires ||
            !shortcutClient_ || shortcutClient_!=pluginClient_.target.current() ||
            shortcutPid_!=pluginClient_.target.pid || pluginClient_.ambiguous || options_.noPluginWindows ||
            plugins_.switching() || (busy_ && !durableLayers_) || closing_ || updateRestarting_ ||
            quitWait_.pending() || shortcutRouter_.resolve(action.registration,action.chord)!=action.key)
            return false;
        const auto it=listening_.find(action.key);
        return it!=listening_.end() && it->second==action.grant &&
            plugins_.shortcutSource(action.grant.plugin)==action.grant.digest && plugins_.shortcut(action.grant.plugin);
    }
    bool pollShortcutAction() {
        using Result=bp::shortcuts::SettingsLauncher::Result;
        if (!shortcutRequest_.ticket && !settingsLauncher_.busy()) return false;
        if (!currentShortcutRequest()) {
            cancelShortcutRequest();
            // An unavailable accessibility provider must not keep the
            // fast input timer running after the permission has expired.
            settingsLauncher_.poll();
            return false;
        }
        if (settingsLauncher_.busy()) {
            const auto state=settingsLauncher_.poll();
            if (state==Result::working) return true;
            if (state==Result::unavailable && shortcutRequest_.ticket)
                setMessage(L"Phoenix’s User Settings button is unavailable.",true);
            shortcutRequest_={};
            return false;
        }
        if (plugins_.pendingShortcut()) return false;
        // Never apply a late request from a previous press or prior worker.
        const auto ticket=plugins_.takeSettingsTicket(shortcutRequest_.grant.plugin);
        if (ticket==shortcutRequest_.ticket &&
            settingsLauncher_.start(shortcutClient_,shortcutPid_,shortcutRequest_.expires)) return true;
        shortcutRequest_={};
        return false;
    }

    void verifyShortcutSources() {
        verifiedShortcuts_.clear();
        if (savedShortcuts_.empty()) return;
        std::map<std::wstring,std::wstring> verified;
        for (const auto& [key,grant]:savedShortcuts_) {
            auto [it,first]=verified.try_emplace(grant.plugin);
            if (first) {
                const auto p=std::find_if(pluginList_.begin(),pluginList_.end(),[&](const auto& plugin) {
                    return plugin.available && plugin.id==grant.plugin && plugin.singleFile && plugin.runtime==L"js";
                });
                if (p!=pluginList_.end()) {
                    try { it->second=model_.shortcutSource(p->entryFile); }
                    catch (const std::exception&) { /* Removed or replaced file. Leave the key unassigned. */ }
                }
            }
            if (it->second==grant.digest) verifiedShortcuts_.emplace(key,grant);
        }
    }

    void syncShortcuts() {
        if (verifiedShortcuts_.empty() && listening_.empty()) return;
        bp::shortcuts::Grants wanted;
        HWND target{};
        DWORD pid{};
        if (!options_.noPluginWindows && !pluginClient_.ambiguous && !plugins_.switching() &&
            !closing_ && !updateRestarting_ && !quitWait_.pending()) {
            target=pluginClient_.target.current();
            if (target) {
                pid=pluginClient_.target.pid;
                for (const auto& [key,grant]:verifiedShortcuts_)
                    if ((grant.selection ? plugins_.commandRevision(grant.plugin)<0 && !plugins_.shortcut(grant.plugin)
                                         : plugins_.shortcut(grant.plugin)) &&
                        plugins_.shortcutSource(grant.plugin)==grant.digest)
                        wanted.emplace(key,grant);
            }
        }
        if (listening_==wanted && shortcutClient_==target && shortcutPid_==pid) return;
        cancelShortcutRequest();
        shortcutClient_=target;
        shortcutPid_=pid;
        listening_=std::move(wanted);
        if (!shortcutRouter_.watch(hwnd_,target,pid,listening_))
            setMessage(L"Windows could not enable Phoenix shortcuts. Reopen BetterPhoenix to try again.",true);
    }

    void receiveShortcut(WPARAM id,LPARAM chord) {
        const WORD key=shortcutRouter_.resolve(id,chord);
        if (!key || !shortcutClient_ || shortcutClient_!=pluginClient_.target.current() ||
            shortcutPid_!=pluginClient_.target.pid || pluginClient_.ambiguous || options_.noPluginWindows ||
            plugins_.switching() || (busy_ && !durableLayers_) || closing_ || updateRestarting_ ||
            quitWait_.pending()) return;
        const auto it=listening_.find(key);
        if (it==listening_.end() || plugins_.shortcutSource(it->second.plugin)!=it->second.digest) return;
        if (it->second.selection) {
            beginSelectedText(key,id,chord,it->second);
            return;
        }
        if (!plugins_.shortcut(it->second.plugin)) return;
        LONG ticket=0;
        // The latest approved key supersedes a still pending request.
        // Discard a late acknowledgement before issuing a new ticket.
        if (!shortcutRequest_.ticket) settingsLauncher_.poll();
        if (!settingsLauncher_.busy()) {
            plugins_.takeSettingsTicket(it->second.plugin);
            shortcutGeneration_=(shortcutGeneration_%0x7fffffffu)+1;
            ticket=static_cast<LONG>(shortcutGeneration_);
            shortcutRequest_={ticket,key,id,chord,it->second,GetTickCount64()+750};
        }
        sendPluginShortcut(it->second.plugin,key,ticket);
    }

    WORD selectedShortcut() const {
        const HWND list=control(kPluginShortcut);
        const auto row=SendMessageW(list,CB_GETCURSEL,0,0);
        if (row==CB_ERR) return 0;
        const auto key=SendMessageW(list,CB_GETITEMDATA,row,0);
        return key!=CB_ERR && bp::shortcuts::supported(static_cast<WORD>(key)) ? static_cast<WORD>(key) : 0;
    }

    bool ownsShortcut(WORD key) const {
        const auto it=savedShortcuts_.find(key);
        return it!=savedShortcuts_.end() && it->second.plugin==optionsId_;
    }

    bool canOpenSelection(const bp::PluginInfo* plugin) {
        return plugin && plugin->running && !plugins_.shortcut(plugin->id) &&
            plugins_.commandRevision(plugin->id)<0;
    }
    bool receivesShortcuts(const bp::PluginInfo* plugin) {
        return plugin && plugin->available && plugin->singleFile && plugin->runtime==L"js" &&
            plugin->running && (plugins_.shortcut(plugin->id) || canOpenSelection(plugin)) &&
            !plugins_.shortcutSource(plugin->id).empty();
    }
    const bp::PluginInfo* shortcutOwner() const {
        if (!pluginInfo_ || optionsId_.empty()) return nullptr;
        for (const auto& p:pluginList_) if (p.id==optionsId_) return &p;
        return nullptr;
    }

    void fillShortcutChoices(WORD preferred=0) {
        HWND list=control(kPluginShortcut);
        SendMessageW(list,CB_RESETCONTENT,0,0);
        SendMessageW(list,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Choose a shortcut"));
        int selected=0;
        bool choose=!preferred;
        const auto addChoice=[&](WORD word) {
            if (!bp::shortcuts::supported(word)) return;
            auto text=bp::shortcuts::label(word);
            const bool mine=ownsShortcut(word);
            if (mine) {
                if (!verifiedShortcuts_.contains(word)) text+=L"   ·   File changed";
                else if (shortcutRouter_.unavailable(word)) text+=L"   ·   In use by Windows";
                else text+=L"   ·   Allowed";
            } else if (savedShortcuts_.contains(word)) text+=L"   ·   Another plugin";
            const auto row=SendMessageW(list,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));
            if (row<0) return;
            SendMessageW(list,CB_SETITEMDATA,row,word);
            if (word==preferred || (choose && mine)) { selected=static_cast<int>(row); choose=false; }
        };
        addChoice(MAKEWORD(VK_OEM_COMMA,HOTKEYF_CONTROL));
        addChoice(MAKEWORD(VK_OEM_PERIOD,HOTKEYF_CONTROL));
        for (int flags=0;flags<4;++flags)
            for (int k=VK_F1;k<=VK_F24;++k) addChoice(MAKEWORD(k,flags));
        for (int k='A';k<='Z';++k) addChoice(MAKEWORD(k,HOTKEYF_SHIFT|HOTKEYF_CONTROL));
        SendMessageW(list,CB_SETCURSEL,selected,0);
    }

    void changeShortcut() {
        const auto owner=shortcutOwner();
        const auto key=selectedShortcut();
        if (!shortcutEditor_ || !owner || !key || busy_ || closing_ || updateRestarting_ || plugins_.switching()) return;
        const auto id=owner->id;
        const auto name=bp::shortcuts::label(key);
        const bool selection=canOpenSelection(owner);
        const bool remove=ownsShortcut(key);
        try {
            auto updated=savedShortcuts_;
            if (remove) updated.erase(key);
            else {
                if (!receivesShortcuts(owner)) return;
                const auto instance=plugins_.workerInstance(id);
                if (!instance) return;
                const auto digest=model_.shortcutSource(owner->entryFile);
                if (plugins_.shortcutSource(id)!=digest) {
                    setMessage(L"The plugin file changed. Disable and enable the plugin before allowing this shortcut.",true);
                    return;
                }
                const auto recipient=bp::selected_text::label(optionsName_);
                auto prompt=selection ? L"Use "+name+L" to review selected text for "+recipient+L"?" :
                    L"Allow "+recipient+L" to receive "+name+L" while Phoenix is active?";
                if (selection) prompt+=L"\n\nInstalled file\n"+bp::selected_text::label(owner->entryFile.filename().wstring());
                prompt+=L"\n\nWindows will reserve this shortcut when the selected Phoenix window has focus.";
                if (selection)
                    prompt+=L" On each press BetterPhoenix will check the selection in the focused text field. "
                            L"You must approve each excerpt before the plugin can read or save it. Nothing is sent to chat.";
                else {
                    prompt+=L" Use the shortcut the plugin expects.";
                    if (owner->entryFile.filename().wstring().ends_with(L".vencord.js"))
                        prompt+=L" The plugin can open User Settings on this keypress.";
                }
                if (updated.contains(key)) prompt+=L"\n\nThis replaces another plugin’s permission for "+name+L".";
                if (invalidShortcuts_) prompt+=L"\n\nThe saved shortcut list is unreadable. Allowing this key will replace that list.";
                prompt+=L"\n\nRemove the key here at any time. A changed plugin file needs new approval.";
                if (MessageBoxW(hwnd_,prompt.c_str(),L"Allow Phoenix shortcut",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES) return;
                // A nested message loop may have processed a rescan or shutdown.
                const auto current=shortcutOwner();
                if (busy_ || closing_ || updateRestarting_ || plugins_.switching() ||
                    !current || current->id!=id || !receivesShortcuts(current) ||
                    plugins_.workerInstance(id)!=instance ||
                    model_.shortcutSource(current->entryFile)!=digest || plugins_.shortcutSource(id)!=digest) return;
                if (selection!=canOpenSelection(current)) return;
                updated[key]={id,digest,selection};
            }
            model_.saveShortcuts(updated);
            invalidShortcuts_=false;
            savedShortcuts_=std::move(updated);
            verifyShortcutSources();
            syncShortcuts();
            fillShortcutChoices(key);
            refreshEnabled();
            setMessage(remove ? name+L" removed." : name+L" allowed while Phoenix is active.");
        } catch (const std::exception& e) { setMessage(bp::wide(e.what()),true); }
    }
