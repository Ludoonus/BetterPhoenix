// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>
#pragma comment(lib,"pdh.lib")

namespace bp::metrics {
struct VideoBytes {
    std::int64_t dedicated{-1},shared{-1};
};
class VideoCounters {
    PDH_HQUERY query_{};
    PDH_HCOUNTER dedicated_{},shared_{};
    struct Items {
        std::vector<BYTE> storage;
        DWORD count{};
        void collect(PDH_HCOUNTER counter) {
            count=0;
            if (!counter) return;
            DWORD bytes=0,items=0;
            constexpr DWORD format=PDH_FMT_LARGE|PDH_FMT_NOSCALE;
            if (PdhGetFormattedCounterArrayW(counter,format,&bytes,&items,nullptr)!=PDH_MORE_DATA ||
                !bytes || bytes>16*1024*1024) return;
            storage.resize(bytes);
            auto* values=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(storage.data());
            if (PdhGetFormattedCounterArrayW(counter,format,&bytes,&items,values)==ERROR_SUCCESS &&
                items<=storage.size()/sizeof(*values)) count=items;
        }
        std::int64_t bytes(DWORD pid) const {
            const auto* values=reinterpret_cast<const PDH_FMT_COUNTERVALUE_ITEM_W*>(storage.data());
            const auto prefix=L"pid_"+std::to_wstring(pid)+L"_";
            std::int64_t total=-1;
            for (DWORD i=0;i<count;++i) {
                const auto& name=values[i].szName;
                const auto& value=values[i].FmtValue;
                if (!name || _wcsnicmp(name,prefix.c_str(),prefix.size())) continue;
                if ((value.CStatus!=PDH_CSTATUS_VALID_DATA && value.CStatus!=PDH_CSTATUS_NEW_DATA) ||
                    value.largeValue<0) return -1;
                if (total<0) total=0;
                if (total>(std::numeric_limits<std::int64_t>::max)()-value.largeValue) return -1;
                total+=value.largeValue;
            }
            return total;
        }
    } local_,system_;
public:
    VideoCounters() {
        if (PdhOpenQueryW(nullptr,0,&query_)!=ERROR_SUCCESS) return;
        if (PdhAddEnglishCounterW(query_,L"\\GPU Process Memory(*)\\Dedicated Usage",0,&dedicated_)!=ERROR_SUCCESS)
            dedicated_=nullptr;
        if (PdhAddEnglishCounterW(query_,L"\\GPU Process Memory(*)\\Shared Usage",0,&shared_)!=ERROR_SUCCESS)
            shared_=nullptr;
    }
    ~VideoCounters(){if (query_) PdhCloseQuery(query_);}
    VideoCounters(const VideoCounters&)=delete;
    VideoCounters& operator=(const VideoCounters&)=delete;
    void collect() {
        local_.count=system_.count=0;
        if (!query_ || PdhCollectQueryData(query_)!=ERROR_SUCCESS) return;
        local_.collect(dedicated_);
        system_.collect(shared_);
    }
    VideoBytes read(DWORD pid) const { return {local_.bytes(pid),system_.bytes(pid)}; }
};
} // namespace bp::metrics
