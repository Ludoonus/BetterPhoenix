// SPDX-License-Identifier: Apache-2.0
// Only the manager can start a read. A worker can receive a reviewed
// excerpt through its own local draft, never an accessibility interface.
    struct TextRequest {
        WORD key{};
        WPARAM registration{};
        LPARAM chord{};
        bp::shortcuts::Grant grant;
        HWND window{};
        DWORD process{};
        LONG revision{};
        std::uint64_t worker{};
    };
    struct EditReview {
        TextRequest origin;
        bp::selected_text::Destination target;
        ULONGLONG expires{};
        std::uint32_t ticket{};
        DWORD input{};
        std::optional<bp::compat::DraftRequest> replacement;
    };
    std::optional<EditReview> editReview_;
    std::uint32_t nextReview_{};
    std::optional<TextRequest> textRequest_;
    bp::selected_text::Reader textReader_;
    bool reviewingText_{};

    const bp::PluginInfo* selectionOwner(const TextRequest& request) {
        if (!request.grant.selection || !request.window || shortcutClient_!=request.window ||
            shortcutPid_!=request.process || pluginClient_.target.current()!=request.window ||
            pluginClient_.target.pid!=request.process || pluginClient_.ambiguous || options_.noPluginWindows ||
            plugins_.switching() || busy_ || closing_ || updateRestarting_ || quitWait_.pending() ||
            !optionsId_.empty() || optionsDeadline_ || configuration_ || commandScreen_ ||
            !request.worker || plugins_.workerInstance(request.grant.plugin)!=request.worker ||
            request.revision>=0 || plugins_.commandRevision(request.grant.plugin)!=request.revision) return nullptr;
        const auto entry=listening_.find(request.key);
        if (entry==listening_.end() || entry->second!=request.grant ||
            plugins_.shortcutSource(request.grant.plugin)!=request.grant.digest) return nullptr;
        const auto plugin=std::find_if(pluginList_.begin(),pluginList_.end(),[&](const auto& item) {
            return item.id==request.grant.plugin && item.available && item.running && item.singleFile && item.runtime==L"js";
        });
        if (plugin==pluginList_.end() || !canOpenSelection(&*plugin)) return nullptr;
        try {
            if (model_.shortcutSource(plugin->entryFile)!=request.grant.digest) return nullptr;
        } catch (...) { return nullptr; }
        return &*plugin;
    }

    void editUnavailable(bool partial=false) {
        setMessage(partial ? L"Editing stopped. Check the text in Discord." :
            L"The selected field changed. Select the text again.",true);
        if (bp::selected_text::current(shortcutClient_,shortcutPid_))
            MessageBoxW(hwnd_,partial ? L"Editing stopped. Check your text in Discord before continuing." :
                L"Discord no longer has the same selection. Select the entire field and try again.",
                L"Review edit",MB_OK|MB_ICONINFORMATION);
    }

    // Consume an explicit click once. The worker submits text only. The client
    // window and the field identity come from the earlier, approved selection.
    void handleDraftReview() {
        if (!editReview_ || reviewingText_ || editReview_->replacement) return;
        auto& pending=*editReview_;
        if (GetTickCount64()>=pending.expires || closing_ ||
            pending.origin.worker!=plugins_.workerInstance(pending.origin.grant.plugin)) {
            editReview_.reset();
            return;
        }
        auto proposal=plugins_.takeDraftRequest(pending.origin.grant.plugin,pending.origin.window);
        if (!proposal || pending.ticket!=proposal->ticket) return;
        auto review=std::move(pending);
        editReview_.reset();
        const auto& origin=review.origin;
        if (textRequest_ || !IsWindowEnabled(hwnd_) || !bp::compat::draftLine(proposal->text)) return;
        const auto plugin=selectionOwner(origin);
        if (!plugin) return;
        const auto name=plugin->name.empty() ? plugin->id : plugin->name;
        reviewingText_=true;
        struct Guard { bool& flag; ~Guard(){ flag=false; } } guard{reviewingText_};
        try {
            const auto file=plugin->entryFile.filename().wstring();
            if (!bp::selected_text::Review(true,origin.window).show(hwnd_,name,file,proposal->text)) return;
            if (GetTickCount64()>=review.expires || !selectionOwner(origin)) return;
            if (GetForegroundWindow()==hwnd_) SetForegroundWindow(origin.window);
            if (!bp::selected_text::current(origin.window,origin.process)) return;
            review.input=bp::selected_text::lastInput();
            if (!review.input || !SetTimer(hwnd_,kSelectionTimer,16,nullptr)) return;
            if (!textReader_.begin(origin.window,origin.process)) {
                KillTimer(hwnd_,kSelectionTimer);
                editUnavailable();
                return;
            }
            review.replacement.emplace(std::move(*proposal));
            editReview_.emplace(std::move(review));
        } catch (...) { editUnavailable(); }
    }

    void commitDraftReview() {
        if (!textReader_.ready() && !textReader_.expired()) return;
        KillTimer(hwnd_,kSelectionTimer);
        auto review=std::move(*editReview_);
        editReview_.reset();
        const auto& origin=review.origin;
        const auto fresh=textReader_.take();
        if (!selectionOwner(origin) || !IsWindowEnabled(hwnd_) || GetTickCount64()>=review.expires) {
            editUnavailable();
            return;
        }
        using bp::selected_text::Edit;
        const auto outcome=bp::selected_text::replace(origin.window,origin.process,review.target,fresh,
            review.replacement->text,review.input,std::min(review.expires,GetTickCount64()+750));
        if (outcome!=Edit::entered) editUnavailable(outcome==Edit::interrupted);
    }

    void beginSelectedText(WORD key,WPARAM id,LPARAM chord,const bp::shortcuts::Grant& grant) {
        if (textRequest_ || reviewingText_ || (editReview_ && editReview_->replacement) || !IsWindowEnabled(hwnd_)) return;
        TextRequest request{key,id,chord,grant,shortcutClient_,shortcutPid_,
                            plugins_.commandRevision(grant.plugin),plugins_.workerInstance(grant.plugin)};
        if (!selectionOwner(request)) {
            setMessage(L"Close plugin details or any open draft, then try the shortcut again.",true);
            return;
        }
        if (!SetTimer(hwnd_,kSelectionTimer,25,nullptr)) return;
        if (!textReader_.begin(request.window,request.process)) {
            KillTimer(hwnd_,kSelectionTimer);
            return;
        }
        textRequest_=std::move(request);
    }

    void pollSelectedText() {
        if (editReview_ && editReview_->replacement) { commitDraftReview(); return; }
        using bp::selected_text::State;
        if (!textRequest_ || (!textReader_.ready() && !textReader_.expired())) return;
        KillTimer(hwnd_,kSelectionTimer);
        const auto request=std::move(*textRequest_);
        textRequest_.reset();
        auto result=textReader_.take();
        if (result.state==State::changed || !IsWindowEnabled(hwnd_) ||
            shortcutRouter_.resolve(request.registration,request.chord)!=request.key) return;
        const auto owner=selectionOwner(request);
        if (!owner || !bp::selected_text::current(request.window,request.process)) return;
        reviewingText_=true;
        struct Review { bool& flag; ~Review(){ flag=false; } } review{reviewingText_};
        if (result.state!=State::available) {
            const auto reason=result.state==State::invalid ?
                L"Select up to 2,000 characters of plain text and try again." :
                result.state==State::empty ? L"Select a single passage in a text field and try again." :
                L"Phoenix did not make a selection available in this field. You can still use Open draft in BetterPhoenix.";
            MessageBoxW(hwnd_,reason,L"Selected text",MB_OK|MB_SETFOREGROUND|MB_ICONINFORMATION);
            return;
        }

        // The confirmation is native and names the exact grant. Don't keep
        // the plugin list iterator alive through the nested message loop.
        const auto name=owner->name.empty() ? owner->id : owner->name;
        try {
            const auto source=owner->entryFile.filename().wstring();
            if (!++nextReview_) ++nextReview_;
            const auto ticket=nextReview_;
            bp::selected_text::reviewSelection(hwnd_,name,source,result,[&](const std::string& json) {
                const HWND foreground=GetForegroundWindow();
                if ((foreground!=hwnd_ && foreground!=request.window) || !selectionOwner(request)) return false;
                commandScreen_.emplace();
                commandScreen_->pending=bp::commands::Request::openDraft;
                commandRevision_=request.revision;
                optionsId_=request.grant.plugin;
                optionsName_=name;
                requestOptions(json);
                if (result.target && commandScreen_ && optionsDeadline_)
                    editReview_.emplace(EditReview{request,result.target,GetTickCount64()+180000,ticket,0,{}});
                return true;
            },ticket,request.window);
        } catch (...) {
            closeOptions(); layout();
            setMessage(L"Could not open the selected text. Try Open draft instead.",true);
        }
    }
