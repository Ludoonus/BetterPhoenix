// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <windows.h>
#include <winsqlite/winsqlite3.h>
#include <filesystem>
#include <map>
#include <set>
#include <string_view>
#include <vector>
#include <stdexcept>
#include <string>
#pragma comment(lib, "winsqlite3.lib")

namespace bp::addon {
using Values = std::map<std::string, std::string>;
inline constexpr size_t maxBytes = 1024 * 1024;
inline constexpr size_t maxEntries = 1024;
inline constexpr size_t maxKey = 512, maxValue = 65536;

// The host supplies the owner. Plugin IDs and data are bound parameters and
// never contribute to a filesystem path. BLOBs preserve embedded NULs.
class Store {
    static constexpr int ordinaryWaitMs=150;
    sqlite3* db_ = nullptr;
    // A database index and its binary records form one value. A stale
    // editor may replace that value, but it cannot splice two revisions.
    static std::string_view database(std::string_view key) {
        if (key.starts_with('B')) {
            const auto sep=key.find(':');
            if (sep==key.npos) return {};
            key.remove_prefix(sep+1);
        }
        return key.starts_with('I') ? key : std::string_view{};
    }

    static void check(int rc) {
        if (rc != SQLITE_OK) throw std::runtime_error("Plugin data is unavailable");
    }
    void exec(const char* sql) { check(sqlite3_exec(db_, sql, nullptr, nullptr, nullptr)); }
    struct Statement {
        sqlite3_stmt* stmt{};
        Statement(sqlite3* db, const char* sql) {
            check(sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr));
        }
        ~Statement() { sqlite3_finalize(stmt); }
        void bind(int index, const std::string& bytes) {
            check(sqlite3_bind_blob(stmt, index, bytes.data(), static_cast<int>(bytes.size()), SQLITE_TRANSIENT));
        }
        void owner(const std::wstring& id) {
            if (id.empty() || id.size() > 4096) throw std::runtime_error("Invalid plugin ID");
            check(sqlite3_bind_text16(stmt, 1, id.data(), static_cast<int>(id.size() * sizeof(wchar_t)), SQLITE_TRANSIENT));
        }
        void run() {
            if (sqlite3_step(stmt) != SQLITE_DONE) throw std::runtime_error("Plugin save failed");
            check(sqlite3_reset(stmt));
        }
        std::string bytes(int col) const {
            const int n = sqlite3_column_bytes(stmt, col);
            if (!n) return {};
            const auto* p = static_cast<const char*>(sqlite3_column_blob(stmt, col));
            if (!p) throw std::runtime_error("Invalid plugin data");
            return {p, static_cast<size_t>(n)};
        }
    };
public:
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;
    enum class Access { Values, Switches };
    explicit Store(const std::filesystem::path& workspace, Access access=Access::Values) {
        namespace fs = std::filesystem;
        const auto root = fs::canonical(workspace);
        const auto local = root / L".local";
        fs::create_directory(local);
        if (fs::canonical(local) != local) throw std::runtime_error("Invalid plugin data folder");
        const auto file = local / L"plugins.sqlite3";
        for (const auto* suffix : {L"", L"-journal", L"-wal", L"-shm"}) {
            const auto attrs = GetFileAttributesW((file.wstring() + suffix).c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)))
                throw std::runtime_error("Invalid plugin data file");
        }
        try {
            check(sqlite3_open16(file.c_str(), &db_));
            // A worker flushing its last setting can already hold an exclusive
            // lock when the manager opens this connection. The permission to
            // wait for it must apply before the schema read as well as through
            // BEGIN and COMMIT. Ordinary plugin traffic keeps its short wait.
            check(sqlite3_busy_timeout(db_, access==Access::Switches ? 1800 : ordinaryWaitMs));
            sqlite3_limit(db_, SQLITE_LIMIT_LENGTH, 128 * 1024);
            exec("PRAGMA trusted_schema=OFF; PRAGMA temp_store=MEMORY;"
                 "CREATE TABLE IF NOT EXISTS plugin_values_v1("
                 "owner TEXT NOT NULL,k BLOB NOT NULL,v BLOB NOT NULL, PRIMARY KEY(owner,k)) WITHOUT ROWID;");
        } catch (...) { sqlite3_close(db_); throw; }
    }
    ~Store() { sqlite3_close(db_); }

    Values load(const std::wstring& id) const {
        Statement q(db_, "SELECT k,v FROM plugin_values_v1 WHERE owner=?1");
        q.owner(id);
        Values out;
        size_t total = 0;
        for (;;) {
            const int rc = sqlite3_step(q.stmt);
            if (rc == SQLITE_DONE) break;
            if (rc != SQLITE_ROW) throw std::runtime_error("Cannot read plugin data");
            auto key = q.bytes(0), value = q.bytes(1);
            total += key.size() + value.size();
            if (key.size() > maxKey || value.size() > maxValue || out.size() >= maxEntries || total > maxBytes)
                throw std::runtime_error("Plugin data exceeds limits");
            out.emplace(std::move(key), std::move(value));
        }
        return out;
    }

    // Re-read the destination under the write lock. A plugin or editor that
    // saved a setting after preview wins. Never apply half a selection.
    using Batch = std::map<std::wstring, Values>;
    void insertMissing(const Batch& changes) { writeReviewed(changes,{}); }
    void writeReviewed(const Batch& changes,const Batch& expected) {
        for (const auto& [owner,before]:expected) {
            const auto pending=changes.find(owner);
            for (const auto& entry:before)
                if (pending==changes.end() || !pending->second.contains(entry.first))
                    throw std::runtime_error("Review the settings again.");
        }
        if (changes.empty()) return;
        exec("BEGIN IMMEDIATE");
        try {
            Statement put(db_, "INSERT OR REPLACE INTO plugin_values_v1(owner,k,v) VALUES(?1,?2,?3)");
            const Values empty;
            for (const auto& [owner, additions] : changes) {
                const auto current=load(owner);
                const auto it=expected.find(owner);
                const auto& before=it==expected.end() ? empty : it->second;
                if (additions.size()-before.size()>maxEntries-current.size()) throw std::runtime_error("Too many plugin settings.");
                size_t bytes=0;
                for (const auto& [key,value]:current)
                    if (!before.contains(key)) bytes+=key.size()+value.size();
                put.owner(owner);
                for (const auto& [key,value]:additions) {
                    const auto old=before.find(key),now=current.find(key);
                    if (old==before.end() ? now!=current.end() : (now==current.end() || now->second!=old->second))
                        throw std::runtime_error("A setting changed. Review the files again. Nothing was imported.");
                    if (key.empty() || key.size()>maxKey || value.size()>maxValue ||
                        (bytes+=key.size()+value.size())>maxBytes)
                        throw std::runtime_error("Plugin data exceeds limits. Nothing was imported.");
                    put.bind(2,key);
                    put.bind(3,value);
                    put.run();
                }
            }
            exec("COMMIT");
        } catch (...) {
            sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
            throw;
        }
    }

    // A failed group activation must never persist only part of the graph.
    void setSwitches(const std::vector<std::wstring>& owners, bool enabled) {
        if (owners.empty()) return;
        exec("BEGIN IMMEDIATE");
        try {
            Statement put(db_, "INSERT OR REPLACE INTO plugin_values_v1(owner,k,v) VALUES(?1,?2,?3)");
            put.bind(2, "enabled");
            put.bind(3, enabled ? "1" : "0");
            for (const auto& owner : owners) {
                put.owner(owner);
                put.run();
            }
            exec("COMMIT");
        } catch (...) {
            sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
            throw;
        }
    }

    // Only dirty keys are written. Concurrent changes to unrelated keys survive.
    bool save(const std::wstring& id, const Values& before, const Values& after) {
        if (before == after) return true;
        try {
            exec("BEGIN IMMEDIATE");
            auto current = load(id);
            Statement erase(db_, "DELETE FROM plugin_values_v1 WHERE owner=?1 AND k=?2");
            Statement put(db_, "INSERT OR REPLACE INTO plugin_values_v1(owner,k,v) VALUES(?1,?2,?3)");
            put.owner(id);
            erase.owner(id);
            std::set<std::string_view> changed;
            const auto mark=[&](const Values& from,const Values& to) {
                for (const auto& [k,v]:from) {
                    const auto group=database(k);
                    if (!group.empty() && (!to.contains(k) || v!=to.at(k))) changed.insert(group);
                }
            };
            mark(before,after);
            mark(after,before);
            for (auto it=current.begin();it!=current.end();) {
                const auto& k=it->first;
                if (after.contains(k) || (!before.contains(k) && !changed.contains(database(k)))) {
                    ++it;
                    continue;
                }
                erase.bind(2,k); erase.run();
                it=current.erase(it);
            }
            for (const auto& [k, v] : after) {
                if (!changed.contains(database(k)) && before.contains(k) && before.at(k) == v) continue;
                if (k.size() > maxKey || v.size() > maxValue) throw std::runtime_error("Plugin key or value too large");
                put.bind(2, k); put.bind(3, v); put.run();
                current[k] = v;
            }
            size_t total = 0;
            for (const auto& [k, v] : current) total += k.size() + v.size();
            if (current.size() > maxEntries || total > maxBytes) throw std::runtime_error("Plugin data exceeds limits");
            exec("COMMIT");
            return true;
        } catch (...) {
            sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
            return false;
        }
    }
};
} // namespace bp::addon
