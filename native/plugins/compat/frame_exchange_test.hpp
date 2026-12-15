// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "frame_exchange.hpp"
#include "js_compat.hpp"

namespace bp::test {
class PublishedFrames {
    using Exchange=compat::panel::FrameExchange;
    struct Local {
        HANDLE value;
        ~Local() { if (value) CloseHandle(value); }
    };
    Local mapping_,event_;
    Exchange reader_;
    compat::JsCompatRuntime* runtime_;
public:
    PublishedFrames(compat::JsCompatRuntime& runtime,size_t bytes)
        : mapping_{CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,
                DWORD(Exchange::mappingBytes(bytes)),nullptr)},
          event_{CreateEventW(nullptr,FALSE,FALSE,nullptr)},
          reader_(mapping_.value,event_.value,bytes,false),runtime_(&runtime) {
        runtime.setFrameOutput(std::make_shared<Exchange>(mapping_.value,event_.value,bytes,true));
    }
    void detach() {
        if (runtime_) runtime_->setFrameOutput({});
        runtime_=nullptr;
    }
    ~PublishedFrames(){ detach(); }
    bool idle() const { return WaitForSingleObject(event_.value,0)==WAIT_TIMEOUT; }
    bool next(unsigned w,unsigned h,const void* expected=nullptr) {
        compat::panel::VisualFrame frame{};
        if (WaitForSingleObject(event_.value,0)!=WAIT_OBJECT_0 ||
            reader_.receive(frame)!=Exchange::Result::ready ||
            frame.info.width!=w || frame.info.height!=h) return false;
        if (!w) return frame.pixels==nullptr;
        if (expected) return !std::memcmp(expected,frame.pixels,frame.bytes());
        const auto* p=static_cast<const BYTE*>(frame.pixels);
        for (size_t i=3;i<frame.bytes();i+=4) if (p[i]) return true;
        return false;
    }
};
} // namespace bp::test
