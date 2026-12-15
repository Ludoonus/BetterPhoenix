// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "compat/addon_catalog.hpp"
#include <windows.h>
#include <charconv>
#include <cstring>
#include <optional>

namespace bp::addon {

// Fixed-size, single-producer mailboxes in the worker's existing mapping.
// No settings pages or user-entered strings are marshalled here.
struct SharedControls {
    enum : LONG { idle, writing, ready, reading };

    struct Edits {
        volatile LONG state;
        DWORD owner, revision;
        double value;
        ULONGLONG sent;
        char plugin[1025], key[97];

        bool put(const compat::ControlEdit& edit) {
            if (!edit.valid() || InterlockedCompareExchange(&state,writing,idle)!=idle) return false;
            owner=edit.owner;
            revision=edit.revision;
            value=edit.value;
            sent=GetTickCount64();
            memcpy(plugin,edit.plugin.c_str(),edit.plugin.size()+1);
            memcpy(key,edit.key.c_str(),edit.key.size()+1);
            InterlockedExchange(&state,ready);
            return true;
        }
        std::optional<compat::ControlEdit> take() {
            if (state!=ready || InterlockedCompareExchange(&state,reading,ready)!=ready) return {};
            const auto elapsed=GetTickCount64()-sent;
            compat::ControlEdit edit{
                std::string(plugin,strnlen_s(plugin,sizeof(plugin))),std::string(key,strnlen_s(key,sizeof(key))),
                owner,revision,value
            };
            InterlockedExchange(&state,idle);
            if (elapsed>1500 || !edit.valid()) return {};
            return edit;
        }
    } outbound,inbound;

    volatile LONG state;
    DWORD revision;
    char rows[compat::maxControlBytes+1];

    bool publish(const std::string& json) {
        if (json.size()>=sizeof(rows) || json.find('\0')!=json.npos) return false;
        if (InterlockedCompareExchange(&state,writing,idle)!=idle &&
            InterlockedCompareExchange(&state,writing,ready)!=ready) return false;
        if (!++revision) ++revision;
        memcpy(rows,json.c_str(),json.size()+1);
        InterlockedExchange(&state,ready);
        return true;
    }
    bool receive(DWORD pid,DWORD& epoch,std::string& snapshot) {
        if (state!=ready || InterlockedCompareExchange(&state,reading,ready)!=ready) return false;
        epoch=revision;
        const auto size=strnlen_s(rows,sizeof(rows));
        snapshot.clear();
        if (pid && epoch && size>=2 && size<sizeof(rows) && rows[0]=='[' && rows[size-1]==']') {
            snapshot="["+std::to_string(pid)+","+std::to_string(epoch)+",";
            snapshot.append(rows,size);
            snapshot.push_back(']');
        }
        InterlockedExchange(&state,idle);
        return true;
    }
    // The only worker-side target is the receiving plugin's own public
    // editor. It rechecks visibility, bounds and isValid at the time of use.
    std::string takeInput() {
        const auto edit=inbound.take();
        if (!edit || edit->owner!=GetCurrentProcessId() || edit->revision!=revision) return {};
        char number[48];
        const auto [end,error]=std::to_chars(number,number+sizeof(number),edit->value);
        if (error!=std::errc{}) return {};
        return "control:"+edit->key+":"+std::string(number,end);
    }
};
} // namespace bp::addon
