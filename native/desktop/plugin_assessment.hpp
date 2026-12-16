// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../plugins/compat/repository_pin.hpp"
#include <algorithm>
#include <iterator>
#include <string>

namespace bp::repository {
// This describes only the measured lifecycle in an isolated worker. It cannot
// grant a capability, enable an entry or replace an unavailable client API.
enum class Status {
    unknown, passed, draft, registered, shortcut, voice, toolbar, importFailed, startup, shutdown, layout, account, composer,
    menu, keyboard, servers, messages, network, dependency
};
enum class Editor { none, controls, partial };
struct Assessment {
    std::string_view folder;
    Status status=Status::unknown;
    bool settings=false;
    unsigned commands=0;
    Editor editor=Editor::none;

    bool passed() const { return status==Status::passed || status==Status::draft || status==Status::registered ||
        status==Status::shortcut || status==Status::voice || status==Status::toolbar; }
    bool blocked() const { return !passed() && status!=Status::unknown; }
    bool matches(unsigned filter) const {
        switch (filter) {
        case 1: return status==Status::passed;
        case 2: return passed() && settings;
        case 3: return passed() && commands;
        case 4: return blocked();
        case 5: return editor==Editor::controls;
        case 6: return editor==Editor::partial;
        case 7: return status==Status::draft;
        case 8: return status==Status::shortcut;
        case 9: return status==Status::voice;
        case 10: return status==Status::toolbar;
        case 11: return status==Status::layout;
        case 12: return status==Status::menu;
        case 13: return status==Status::account;
        case 14: return status==Status::composer || status==Status::messages;
        case 15: return status==Status::servers;
        case 16: return status==Status::dependency;
        case 17: return status==Status::network;
        case 18: return status==Status::registered;
        default: return true;
        }
    }
    const wchar_t* label() const {
        if (status==Status::voice) return L"Voice panel";
        if (status==Status::toolbar) return L"Title bar";
        if (status==Status::draft) return L"Local draft";
        if (status==Status::registered) return L"Menu registered";
        if (status==Status::shortcut) return L"Key listener";
        if (passed()) return L"Startup passed";
        if (blocked() && editor==Editor::controls) return L"Settings only";
        return blocked() ? L"Blocked" : L"Untested";
    }
    const wchar_t* editorHint() const {
        if (editor==Editor::controls) return L"Install and choose Configure to edit settings while off. ";
        if (editor==Editor::partial) return L"Configure opens some settings. Other fields failed to render. ";
        return L"";
    }
    const wchar_t* summary() const {
        switch (status) {
        case Status::toolbar: return L"Looks for a free spot beside Inbox and Help in the English Phoenix title bar.";
        case Status::voice: return L"Appears above the account controls when Phoenix shows a leave button. Member cards and join times are unavailable.";
        case Status::shortcut: return L"Check whether the action is supported. Enable the plugin and allow its key in Details.";
        case Status::draft: return L"Choose Commands, then Open draft. Nothing is sent to Discord.";
        case Status::registered:
            return L"The plugin registered a menu, but no plugin action appeared for the test examples.";
        case Status::passed:
            if (commands) return settings ? L"Commands and settings found. Live Discord actions are unavailable." :
                L"Commands found. Live Discord actions are unavailable.";
            return settings ?
            L"Start and stop passed. Settings found. Features may still be incomplete." :
            L"Start and stop passed. Features may still be incomplete.";
        case Status::importFailed: return L"The original plugin could not load in the test.";
        case Status::startup: return L"The plugin loaded but failed to start in the test.";
        case Status::shutdown: return L"The plugin started but could not shut down cleanly.";
        case Status::layout: return L"Needs a Discord component that Phoenix does not expose here.";
        case Status::account: return L"Needs a connection to Discord account settings.";
        case Status::composer: return L"Needs a connection to the message composer.";
        case Status::menu: return L"Needs a Discord menu that BetterPhoenix cannot open yet.";
        case Status::keyboard: return L"Needs keyboard events from the Discord window.";
        case Status::servers: return L"Needs access to the server list.";
        case Status::messages: return L"Needs access to Discord messages.";
        case Status::network: return L"Needs a network feature unavailable to the offline worker.";
        case Status::dependency: return L"Needs another plugin or API to start.";
        default: return L"No startup result for this source.";
        }
    }
};
#include "runtime_catalog.hpp"

inline Assessment assessmentFor(std::string_view folder) {
    const auto found=std::find_if(std::begin(assessments),std::end(assessments),
        [&](const auto& item) { return item.folder==folder; });
    return found==std::end(assessments) ? Assessment{} : *found;
}
} // namespace bp::repository
