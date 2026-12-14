// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "runtime_heap.hpp"
#include <cstdio>

namespace bp::test {
// Test the same allocation callbacks as the worker, including a failed
// resize and two simultaneous runtimes with independent lifetimes.
inline bool heapLifetimes() {
    for (int cycle=0;cycle<3;++cycle) {
        compat::RuntimeHeap owner,peer;
        auto* rt=owner.create();
        auto* other=peer.create();
        if (!rt || !other || owner.create()) return false;
        JS_SetMemoryLimit(rt,1024u*1024);
        auto* bytes=static_cast<unsigned char*>(js_calloc_rt(rt,256,32));
        if (!bytes) return false;
        bool valid=js_malloc_usable_size_rt(rt,bytes)>=8192;
        for (int i=0;i<8192;++i) valid=valid && bytes[i]==0;
        bytes[8000]=197;
        auto* larger=static_cast<unsigned char*>(js_realloc_rt(rt,bytes,131072));
        if (!larger) { js_free_rt(rt,bytes); return false; }
        auto* beyond=js_realloc_rt(rt,larger,2*1024*1024);
        valid=valid && !beyond && larger[8000]==197 && js_malloc_usable_size_rt(rt,larger)>=131072;
        js_free_rt(rt,beyond ? beyond : larger);
        owner.reset();
        owner.reset();
        auto* stillLive=js_malloc_rt(other,32768);
        if (!stillLive) return false;
        js_free_rt(other,stillLive);
        if (!valid) return false;
        if (!owner.create()) return false;
    }
    std::puts("PASS worker heaps zeroed allocation, resize failure, independent release and reuse");
    return true;
}
} // namespace bp::test
