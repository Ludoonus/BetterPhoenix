// SPDX-License-Identifier: Apache-2.0
// Command controls belong to the manager. Only typed requests for the
// selected plugin cross the worker channel. No editor contents are persisted.
    void sizeCommandChoices() {
        for (int id:{kCommandList,kCommandChoice,kCommandChoice+1}) {
            SendMessageW(control(id),CB_SETITEMHEIGHT,0,scale(28));
            SendMessageW(control(id),CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),scale(29));
        }
    }

    void openCommands() {
        const auto* plugin=selectedPlugin();
        if (!plugin || !plugin->running || !optionsId_.empty()) return;
        const auto revision=plugins_.commandRevision(plugin->id);
        const bool direct=revision<0 && !options_.noPluginWindows;
        if (!revision || direct!=draftAction_) {
            refreshPanelAction();
            setMessage(L"The available actions changed. Choose again.");
            return;
        }
        if (direct && !pluginClient_.target.current()) {
            setMessage(L"Open Discord Phoenix, then choose Open draft.",true);
            return;
        }
        if (!commandControls_) {
            const auto start=controls_.size();
            const auto search=add(L"EDIT",L"",ES_AUTOHSCROLL,kCommandSearch,WS_EX_CLIENTEDGE);
            SendMessageW(search,EM_SETLIMITTEXT,128,0);
            SendMessageW(search,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"Find a command"));
            add(L"COMBOBOX",L"Commands",CBS_DROPDOWNLIST|CBS_HASSTRINGS|CBS_OWNERDRAWFIXED|WS_VSCROLL,kCommandList);
            for (int i=0;i<2;++i) {
                const auto field=add(L"EDIT",L"",ES_AUTOHSCROLL,kCommandInput+i,WS_EX_CLIENTEDGE);
                SendMessageW(field,EM_SETLIMITTEXT,4000,0);
                add(L"COMBOBOX",L"",CBS_DROPDOWNLIST|CBS_HASSTRINGS|CBS_OWNERDRAWFIXED|WS_VSCROLL,kCommandChoice+i);
            }
            const auto output=add(L"EDIT",L"",ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY|WS_VSCROLL,kCommandText,WS_EX_CLIENTEDGE);
            SendMessageW(output,EM_SETLIMITTEXT,16384,0);
            button(L"Copy result",kCommandCopy);
            button(L"Run locally",kCommandRun);
            for (auto index=start;index<controls_.size();++index)
                SendMessageW(controls_[index],WM_SETFONT,reinterpret_cast<WPARAM>(body_),TRUE);
            commandControls_=true;
            sizeCommandChoices();
        }
        optionsId_=plugin->id;
        optionsName_=plugin->name.empty() ? plugin->id : plugin->name;
        commandScreen_.emplace();
        commandRevision_=revision;
        if (direct) {
            commandScreen_->pending=bp::commands::Request::openDraft;
            requestOptions(R"({"openDraft":true})");
        } else requestOptions({});
    }

    void resetCommands() {
        if (!commandScreen_) return;
        commandScreen_.reset();
        commandRevision_=0;
        pendingFilter_=false;
        if (!commandControls_) return;
        for (int id:{kCommandSearch,kCommandText,kCommandInput,kCommandInput+1})
            SetWindowTextW(control(id),L"");
        for (int id:{kCommandList,kCommandChoice,kCommandChoice+1})
            SendMessageW(control(id),CB_RESETCONTENT,0,0);
    }

    bp::commands::Field* commandField(int slot) {
        if (!commandScreen_) return nullptr;
        const auto index=commandScreen_->first+static_cast<unsigned>(slot);
        return index<commandScreen_->fields.size() ? &commandScreen_->fields[index] : nullptr;
    }

    void layoutCommands(int left,int content) {
        move(kPluginCommands,width_-170,height_-60,138,36);
        if (!commandControls_) return;
        const bool open=commandScreen_ && commandScreen_->pending!=bp::commands::Request::openDraft;
        move(kCommandSearch,left+145,120,172,36);
        move(kCommandList,left+327,120,content-327,270);
        move(kCommandRun,width_-170,height_-60,138,36);
        move(kCommandCopy,width_-304,height_-60,122,36);
        show(kCommandSearch,open); show(kCommandList,open); show(kCommandRun,open);
        show(kCommandCopy,open && !commandScreen_->text.empty());
        const bool result=open && commandScreen_->revision && commandScreen_->reason.empty();
        const auto count=open ? commandScreen_->fields.size() : size_t{};
        const int top=234+86*static_cast<int>(std::min<size_t>(2,count));
        move(kCommandText,left,top+32,content,height_-top-155);
        show(kCommandText,result && !commandScreen_->text.empty());
        if (open) {
            move(kOptionsPrev,left+content-218,174,110,36);
            move(kOptionsNext,left+content-98,174,98,36);
            show(kOptionsPrev,commandScreen_->first>0);
            show(kOptionsNext,commandScreen_->first+2<count);
        }
        for (int slot=0;slot<2;++slot) {
            const auto* field=commandField(slot);
            move(kCommandInput+slot,left,265+86*slot,content,36);
            move(kCommandChoice+slot,left,265+86*slot,content,210);
            show(kCommandInput+slot,result && field && field->choices.empty());
            show(kCommandChoice+slot,result && field && !field->choices.empty());
        }
    }

    void showCommandFields() {
        for (int slot=0;slot<2;++slot) {
            const auto* field=commandField(slot);
            const auto choice=control(kCommandChoice+slot),edit=control(kCommandInput+slot);
            SendMessageW(choice,CB_RESETCONTENT,0,0);
            SetWindowTextW(edit,L"");
            if (!field) continue;
            if (field->choices.empty()) {
                const auto hint=field->hint.empty() || field->hint==field->name ?
                    (field->type==4 ? L"Enter a whole number" : field->type==10 ? L"Enter a number" :
                    field->required ? L"Required" : L"Optional") : field->hint.c_str();
                SendMessageW(edit,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(hint));
                SetWindowTextW(edit,field->input.c_str());
            } else {
                SendMessageW(choice,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(field->required ? L"Choose a value" : L"Use default"));
                for (const auto& name:field->choices)
                    SendMessageW(choice,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
                SendMessageW(choice,CB_SETCURSEL,field->input.empty()?0:_wtoi(field->input.c_str())+1,0);
            }
        }
        layout();
    }
    void saveCommandFields() {
        for (int slot=0;slot<2;++slot) {
            auto* field=commandField(slot);
            if (!field) continue;
            if (field->choices.empty()) {
                wchar_t input[4001]{};
                GetWindowTextW(control(kCommandInput+slot),input,4001);
                field->input=input;
            } else {
                const auto index=SendMessageW(control(kCommandChoice+slot),CB_GETCURSEL,0,0);
                field->input=index>0 ? std::to_wstring(index-1) : L"";
            }
        }
    }
    void pageCommands(bool next) {
        if (!commandScreen_ || optionsDeadline_) return;
        auto& view=*commandScreen_;
        saveCommandFields();
        if (next && view.first+2<view.fields.size()) view.first+=2;
        else if (!next && view.first>=2) view.first-=2;
        showCommandFields();
    }

    void syncCommands() {
        if (!commandScreen_ || optionsDeadline_ || busy_ || closing_.load()) return;
        const auto revision=plugins_.commandRevision(optionsId_);
        if (revision==commandRevision_) return;
        if (!revision) {
            closeOptions();
            layout();
            setMessage(L"This plugin has no active commands.");
            return;
        }
        commandRevision_=revision;
        commandScreen_->pending=bp::commands::Request::list;
        requestOptions({});
    }

    void selectCommand() {
        if (optionsDeadline_ || !commandScreen_) return;
        auto& view=*commandScreen_;
        const auto list=control(kCommandList);
        const auto pos=SendMessageW(list,CB_GETCURSEL,0,0);
        const auto index=static_cast<size_t>(SendMessageW(list,CB_GETITEMDATA,pos,0));
        SetWindowTextW(control(kCommandText),L"");
        if (index>=view.commands.size()) {
            view.deselect();
            setMessage(L"No commands match that search.");
            layout(); return;
        }
        SetWindowTextW(control(kCommandRun),view.commands[index].localDraft?L"Open draft":L"Run locally");
        requestOptions(view.choose(index));
    }
    void filterCommands(const std::wstring& preferred={}) {
        if (!commandScreen_) return;
        if (optionsDeadline_) { pendingFilter_=true; return; }
        pendingFilter_=false;
        wchar_t input[129]{};
        GetWindowTextW(control(kCommandSearch),input,129);
        const auto& entries=commandScreen_->commands;
        const auto list=control(kCommandList);
        SendMessageW(list,CB_RESETCONTENT,0,0);
        LRESULT selected=-1;
        for (size_t i=0;i<entries.size();++i) {
            const auto& entry=entries[i];
            if (*input && FindStringOrdinal(FIND_FROMSTART,entry.name.c_str(),-1,input,-1,TRUE)<0) continue;
            const auto row=SendMessageW(list,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(entry.name.c_str()));
            if (row>=0) SendMessageW(list,CB_SETITEMDATA,row,i);
            if (entry.id==preferred) selected=row;
        }
        SendMessageW(list,CB_SETCURSEL,selected<0?0:selected,0);
        if (selected>=0 && preferred==commandScreen_->selectedId && commandScreen_->revision) {
            setMessage(L"Commands updated.");
            layout();
        } else selectCommand();
    }

    void runCommand() {
        if (optionsDeadline_ || !commandScreen_) return;
        try {
            saveCommandFields();
            const auto request=commandScreen_->run();
            SetWindowTextW(control(kCommandText),L"");
            requestOptions(request);
        } catch (const std::exception& error) {
            setMessage(bp::wide(error.what()),true);
        }
    }

    void followPluginDialog() {
        if (const auto client=pluginClient_.target.current()) {
            // Only follow the command if the manager still has focus.
            if (GetForegroundWindow()==hwnd_) {
                if (IsIconic(client)) ShowWindowAsync(client,SW_RESTORE);
                SetForegroundWindow(client);
            }
            setMessage(L"Continue in the plugin’s window in Phoenix.");
        } else setMessage(L"Open Phoenix to see this plugin’s form.",true);
    }

    void showCommandReply(const std::string& response) {
        auto& view=*commandScreen_;
        using bp::commands::Request;
        std::vector<bp::commands::Choice> previous;
        if (view.pending==Request::list) previous=std::move(view.commands);
        const auto error=view.receive(response);
        if (view.pending==Request::openDraft) {
            const bool dialog=view.dialog;
            closeOptions();
            layout();
            if (!error.empty()) setMessage(error,true);
            else if (!dialog) setMessage(L"The plugin could not open a draft. Try again.",true);
            else followPluginDialog();
            return;
        }
        if (pendingFilter_ && view.pending==Request::select) { filterCommands(); return; }
        if (!error.empty()) { setMessage(error,true); layout(); return; }
        if (view.pending==Request::list) {
            std::wstring preferred=view.selectedId;
            if (!previous.empty()) {
                // A single new registration after a command opens a form
                // should be accessible immediately, even through an old filter.
                const bp::commands::Choice* added=nullptr;
                for (const auto& entry:view.commands) {
                    if (std::any_of(previous.begin(),previous.end(),[&](const auto& old){return entry.id==old.id;})) continue;
                    if (added) {added=nullptr;break;}
                    added=&entry;
                }
                if (!view.dialog) added=nullptr;
                if (added) preferred=added->id;
                if (added || std::none_of(view.commands.begin(),view.commands.end(),
                        [&](const auto& entry){return entry.id==preferred;})) {
                    updatingFilter_=true;
                    SetWindowTextW(control(kCommandSearch),L"");
                    updatingFilter_=false;
                }
            }
            filterCommands(preferred);
            if (commandScreen_ && previous.empty()) SetFocus(control(kCommandSearch));
        } else if (view.pending==Request::select) {
            setMessage(view.reason,!view.reason.empty());
            showCommandFields();
        } else {
            std::wstring display;
            for (const auto ch:view.text) {
                if (ch==L'\n' && (display.empty() || display.back()!=L'\r')) display+=L'\r';
                display+=ch;
            }
            SetWindowTextW(control(kCommandText),display.c_str());
            if (view.dialog) followPluginDialog();
            else setMessage(display.empty()?L"Command finished without a text result.":L"Result ready.");
            layout();
        }
    }

    void paintCommands(HDC dc,int left,int content) {
        const auto& view=*commandScreen_;
        if (!view.revision) {
            label(dc,optionsDeadline_ ? L"Loading commands..." : L"Choose a command.",left,184,content);
            return;
        }
        const auto count=view.fields.size();
        auto summary=view.reason.empty()?view.description:view.reason;
        if (view.reason.empty()) {
            if (summary.empty() || view.title==L"/"+summary) summary=L"Options for "+view.title;
            if (count>2) summary+=L"   ·   "+std::to_wstring(view.first+1)+L"–"+
                std::to_wstring(std::min<size_t>(count,view.first+2))+L" of "+std::to_wstring(count);
        }
        text(dc,summary,rect(left,174,content-(count>2?230:0),52),body_,view.reason.empty()?palette_.text:palette_.accent,
            DT_LEFT|DT_WORDBREAK|DT_END_ELLIPSIS|DT_NOPREFIX);
        if (!view.reason.empty()) return;
        for (int slot=0;slot<2;++slot) {
            const auto* field=commandField(slot);
            if (!field) continue;
            const auto suffix=field->required ? L"   ·   Required" : L"   ·   Optional";
            const auto title=field->name+suffix;
            label(dc,title,left,234+86*slot,content,24,true,palette_.text);
        }
        const int top=234+86*static_cast<int>(std::min<size_t>(2,count));
        if (!view.text.empty()) label(dc,view.draft?L"Local draft":L"Plugin reply",left,top,content,24,true,palette_.text);
        else if (!view.ran) label(dc,L"Ctrl+Enter runs the selected command.",left,top,content);
        else if (view.dialog) label(dc,L"The plugin opened a form in Phoenix.",left,top,content);
    }
