// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <cstddef>
#include <limits>
#include "../../../vendor/quickjs-ng/quickjs.h"

namespace bp::compat {
// Keep QuickJS arenas out of the default process heap. Free the runtime
// first so its cleanup and accounting checks run with a valid allocator.
class RuntimeHeap {
    HANDLE handle_{};
    JSRuntime* runtime_{};

    // The usable-size callback has no opaque argument. Store the exact
    // payload size before the block without reducing Windows alignment.
    union Header { size_t bytes; std::byte aligned[MEMORY_ALLOCATION_ALIGNMENT]; };
    static constexpr auto limit=(std::numeric_limits<size_t>::max)()-sizeof(Header);

    static void* allocate(void* heap,size_t bytes,DWORD flags=0) noexcept {
        if (bytes>limit) return nullptr;
        auto block=static_cast<Header*>(HeapAlloc(heap,flags,sizeof(Header)+bytes));
        if (!block) return nullptr;
        block->bytes=bytes;
        return block+1;
    }
    static void* zeroed(void* heap,size_t count,size_t bytes) noexcept {
        if (bytes && count>limit/bytes) return nullptr;
        return allocate(heap,count*bytes,HEAP_ZERO_MEMORY);
    }
    static void* reserve(void* heap,size_t bytes) noexcept { return allocate(heap,bytes); }
    static void release(void* heap,void* payload) noexcept {
        if (payload) HeapFree(heap,0,static_cast<Header*>(payload)-1);
    }
    static void* resize(void* heap,void* payload,size_t bytes) noexcept {
        if (!bytes) { release(heap,payload); return nullptr; }
        if (!payload) return allocate(heap,bytes);
        if (bytes>limit) return nullptr;
        auto block=static_cast<Header*>(HeapReAlloc(heap,0,static_cast<Header*>(payload)-1,sizeof(Header)+bytes));
        if (!block) return nullptr;
        block->bytes=bytes;
        return block+1;
    }
    static size_t capacity(const void* payload) noexcept {
        return payload ? (static_cast<const Header*>(payload)-1)->bytes : 0;
    }
public:
    RuntimeHeap()=default;
    RuntimeHeap(const RuntimeHeap&)=delete;
    RuntimeHeap& operator=(const RuntimeHeap&)=delete;
    ~RuntimeHeap() { reset(); }
    void reset() noexcept {
        if (runtime_) JS_FreeRuntime(runtime_);
        runtime_=nullptr;
        if (handle_) HeapDestroy(handle_);
        handle_=nullptr;
    }
    JSRuntime* create() noexcept {
        if (handle_) return nullptr;
        handle_=HeapCreate(0,0,0);
        if (!handle_) return nullptr;
        static constexpr JSMallocFunctions functions{zeroed,reserve,release,resize,capacity};
        runtime_=JS_NewRuntime2(&functions,handle_);
        if (!runtime_) reset();
        return runtime_;
    }
};
} // namespace bp::compat
