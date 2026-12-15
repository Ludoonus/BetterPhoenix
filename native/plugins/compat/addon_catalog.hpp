// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstdint>
#include <cmath>
#include <string_view>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace bp::compat {

// No workspaces, state, scripts or cross-worker references are exposed.
struct PluginRecord {
    std::string id, name, filename, version, author, description;
    bool operator==(const PluginRecord&) const = default;
};
struct PluginCatalog {
    std::vector<PluginRecord> entries;
    uint32_t revision = 0;
};

enum class PluginAction : uint32_t { Enable = 1, Disable, Reload };
// A page can be shown on an explicit gesture. These requests never perform
// plugin lifecycle actions, edit files or launch a settings-only worker.
enum class SettingsPage : uint32_t { Themes = 1, Plugins, QuickCss, Plugin };
struct PageRequest {
    SettingsPage page;
    uint32_t revision;
    std::string plugin;
};
using PageRequests = std::function<bool(const PageRequest&)>;

// Descriptions of visible controls, never plugin stores or module code.
// An edit carries a single numeric choice and an identity for the exact
// worker that published the options. The owner validates it again.
inline constexpr size_t maxControlBytes = 8192;
inline constexpr size_t maxMenuBytes = 32768;
struct ControlEdit {
    std::string plugin, key;
    uint32_t owner, revision;
    double value;
    bool valid() const {
        return !plugin.empty() && plugin.size()<=1024 && plugin.find('\0')==plugin.npos &&
            !key.empty() && key.size()<=96 && key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==key.npos &&
            owner && revision && std::isfinite(value);
    }
};
struct PublicControls {
    std::function<void(const std::string&)> publish;
    std::function<std::string(const std::string&)> read;
    std::function<bool(const ControlEdit&)> request;

    // Each id and JSON record are NUL terminated. A malformed or oversized
    // snapshot cannot change the registry's independent theme state.
    static std::string lookup(std::string_view records,std::string_view name) {
        while (!records.empty() && records.size()<=maxMenuBytes) {
            const auto separator=records.find('\0');
            if (!separator || separator==records.npos) break;
            const auto id=records.substr(0,separator);
            records.remove_prefix(separator+1);
            const auto end=records.find('\0');
            if (end==records.npos || end>maxControlBytes+32) break;
            if (name==id) return std::string(records.substr(0,end));
            records.remove_prefix(end+1);
        }
        return {};
    }
};

struct PluginRequest {
    std::string id;
    uint32_t revision;
    PluginAction action;
};
using PluginRequests = std::function<bool(const PluginRequest&)>;

// A bit denotes the corresponding position in one immutable library revision.
// Keep toggles relative until the manager applies them. Concurrent workers
// can then toggle the same entry twice without losing one of the actions.
struct ThemeChanges {
    uint32_t revision = 0;
    uint32_t fixed = 0;
    uint32_t value = 0;

    bool reconcile = false;
    // Quick CSS is independent of all 32 installed theme positions.
    enum QuickCss : uint32_t { Keep, Enable, Disable };
    QuickCss quickCss = Keep;

    bool empty() const { return !reconcile && !(fixed | value) && quickCss == Keep; }
    bool applyQuickCss(bool before) const {
        return quickCss == Enable || (quickCss != Disable && before);
    }
    uint32_t apply(uint32_t before) const { return (before & ~fixed) ^ value; }
    void append(ThemeChanges next) {
        if (revision != next.revision || next.empty()) return;
        reconcile = true;
        value = next.apply(value);
        fixed |= next.fixed;
        if (next.quickCss == Enable || next.quickCss == Disable) quickCss = next.quickCss;
    }
};

inline constexpr size_t maxThemeEntries = 32;
inline constexpr size_t maxThemeMetadata = 96 * 1024;

// Only public header fields and filenames cross the channel. The original
// CSS, linked resources and the user's paths stay in the desktop profile.
struct ThemeSnapshot {
    uint32_t revision = 0;
    uint32_t enabled = 0;
    std::string metadata;
    bool useQuickCss = true;
    bool operator==(const ThemeSnapshot&) const = default;

    static ThemeSnapshot build(const std::vector<PluginRecord>& entries, uint32_t epoch, uint32_t active,
                               bool useQuickCss = true) {
        ThemeSnapshot result{epoch, active, {}, useQuickCss};
        if (entries.size() > maxThemeEntries) throw std::length_error("Too many themes");
        for (const auto& item : entries) {
            for (const auto* field : {&item.name, &item.filename, &item.version, &item.author, &item.description}) {
                if (field->size() >= maxThemeMetadata - result.metadata.size() ||
                    field->find('\0') != std::string::npos)
                    throw std::length_error("Invalid theme metadata");
                result.metadata.append(*field);
                result.metadata.push_back('\0');
            }
        }
        return result;
    }
    std::vector<PluginRecord> entries() const {
        std::vector<PluginRecord> result;
        size_t at = 0;
        if (metadata.size() > maxThemeMetadata) return {};
        while (at < metadata.size()) {
            if (result.size() == maxThemeEntries) return {};
            auto& item = result.emplace_back();
            for (auto* field : {&item.name, &item.filename, &item.version, &item.author, &item.description}) {
                const auto end = metadata.find('\0', at);
                if (end == std::string::npos) return {};
                field->assign(metadata, at, end - at);
                at = end + 1;
            }
            if (item.name.empty() || item.filename.empty()) return {};
            item.id = item.name;
        }
        return result;
    }
};

struct ThemeCatalog : PluginCatalog {
    uint32_t enabled = 0;
    bool useQuickCss = true;
    ThemeChanges pending{};

    void adopt(const ThemeSnapshot& snapshot) {
        if (revision != snapshot.revision) {
            entries = snapshot.entries();
            revision = snapshot.revision;
            pending = {revision};
        }
        enabled = pending.apply(snapshot.enabled);
        useQuickCss = pending.applyQuickCss(snapshot.useQuickCss);
    }
    void setQuickCss(bool active) {
        if (active == useQuickCss) return;
        pending.quickCss = active ? ThemeChanges::Enable : ThemeChanges::Disable;
        useQuickCss = active;
    }
    enum Action : uint32_t { Query, Enable, Disable, Toggle };
    bool update(uint32_t index, uint32_t action) {
        if (index >= entries.size() || index >= maxThemeEntries || action > Toggle) return false;
        const auto bit = uint32_t{1} << index;
        const bool active = (enabled & bit) != 0;
        if (action == Query) return active;
        if (action != Toggle && (action == Enable) == active) return false;
        const ThemeChanges delta{revision, action == Toggle ? 0u : bit, action == Disable ? 0u : bit};
        pending.append(delta);
        enabled = delta.apply(enabled);
        return true;
    }
    ThemeChanges take() {
        const auto result = pending;
        pending = {revision};
        return result;
    }
};
} // namespace bp::compat
