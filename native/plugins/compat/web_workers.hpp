// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "../../../vendor/quickjs-ng/quickjs.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <windows.h>

namespace bp::compat::web {
inline constexpr UINT replyMessage = WM_APP + 2;
inline constexpr size_t maxScript = 512 * 1024, maxPacket = 1024 * 1024;
inline constexpr size_t maxWorkers = 2;

inline JSValue detach(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    if (argc != 1 || !JS_IsArrayBuffer(argv[0])) return JS_ThrowTypeError(ctx, "Expected an ArrayBuffer");
    JS_DetachArrayBuffer(ctx, argv[0]);
    return JS_UNDEFINED;
}

inline JSValue decodeBytes(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    uint32_t offset{}, length{};
    if (argc != 4 || !JS_IsArrayBuffer(argv[0])) return JS_ThrowTypeError(ctx, "Expected a byte buffer");
    if (JS_ToUint32(ctx, &offset, argv[1]) < 0 || JS_ToUint32(ctx, &length, argv[2]) < 0) return JS_EXCEPTION;
    size_t size{};
    const auto bytes = JS_GetArrayBuffer(ctx, &size, argv[0]);
    if (!bytes && JS_HasException(ctx)) return JS_EXCEPTION;
    if (offset > size || length > size - offset || length > INT_MAX)
        return JS_ThrowRangeError(ctx, "Invalid byte range");
    if (!length) return JS_NewString(ctx, "");
    const auto text = reinterpret_cast<const char*>(bytes + offset);
    if (JS_ToBool(ctx, argv[3]) && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, int(length), nullptr, 0))
        return JS_ThrowTypeError(ctx, "Invalid UTF-8 input");
    return JS_NewStringLen(ctx, text, length);
}

// The only wire format is produced here by the same QuickJS build. Never
// transfer a JSValue across contexts or allow bytecode or shared memory.
struct Message {
    uint32_t id{};
    std::vector<uint8_t> bytes;
    std::string error;
    bool terminal{};
};

class Mailbox {
    std::mutex lock_;
    std::condition_variable ready_;
    std::deque<Message> messages_;
    size_t bytes_{};
    bool closed_{};
    HWND owner_{};
public:
    void attach(HWND owner) {
        std::lock_guard guard(lock_);
        owner_ = owner;
        if (owner && !messages_.empty()) PostMessageW(owner, replyMessage, 0, 0);
    }
    bool push(Message&& packet) {
        std::lock_guard guard(lock_);
        if (closed_) return false;
        // Reserve one terminal signal for each worker even under backpressure.
        if (!packet.terminal && (messages_.size() >= 64 || packet.bytes.size() > 2 * maxPacket - bytes_))
            return false;
        const bool wake = messages_.empty();
        messages_.push_back(std::move(packet));
        bytes_ += messages_.back().bytes.size();
        if (wake) {
            ready_.notify_one();
            if (owner_) PostMessageW(owner_, replyMessage, 0, 0);
        }
        return true;
    }
    bool pop(Message& packet) {
        std::lock_guard guard(lock_);
        if (messages_.empty()) return false;
        bytes_ -= messages_.front().bytes.size();
        packet = std::move(messages_.front());
        messages_.pop_front();
        return true;
    }
    bool wait(int ms) {
        std::unique_lock guard(lock_);
        const auto ready = [&] { return closed_ || !messages_.empty(); };
        if (ms < 0) ready_.wait(guard, ready);
        else ready_.wait_for(guard, std::chrono::milliseconds(ms), ready);
        return !messages_.empty();
    }
    void close() {
        std::lock_guard guard(lock_);
        closed_ = true;
        ready_.notify_all();
    }
    void discard(uint32_t id) {
        std::lock_guard guard(lock_);
        std::erase_if(messages_, [&](const auto& msg) {
            if (msg.id != id) return false;
            bytes_ -= msg.bytes.size();
            return true;
        });
    }
};

inline bool encode(JSContext* ctx, JSValueConst value, Message& packet) {
    size_t size{};
    auto* buffer = JS_WriteObject(ctx, &size, value, JS_WRITE_OBJ_REFERENCE);
    if (!buffer) return false;
    if (size > maxPacket) {
        js_free(ctx, buffer);
        JS_ThrowRangeError(ctx, "A worker message exceeds 1 MiB");
        return false;
    }
    try { packet.bytes.assign(buffer, buffer + size); }
    catch (...) { js_free(ctx, buffer); JS_ThrowOutOfMemory(ctx); return false; }
    js_free(ctx, buffer);
    return true;
}
inline JSValue decode(JSContext* ctx, const Message& packet) {
    return JS_ReadObject(ctx, packet.bytes.data(), packet.bytes.size(), JS_READ_OBJ_REFERENCE);
}

// Reuse the bounded, data-only message codec, including references. The
// JS wrapper detaches validated transfers only after a successful read.
inline JSValue copyData(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    if (argc!=1) return JS_ThrowTypeError(ctx,"A value is required");
    Message packet;
    if (!encode(ctx,argv[0],packet)) return JS_EXCEPTION;
    return decode(ctx,packet);
}

class Dedicated {
    uint32_t id_;
    Mailbox& out_;
    Mailbox in_;
    std::atomic<bool> cancel_{};
    ULONGLONG deadline_{};
    bool closing_{};
    std::thread thread_;

    static JSValue send(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
        auto& job = *static_cast<Dedicated*>(JS_GetContextOpaque(ctx));
        if (argc != 1 || job.closing_) return JS_UNDEFINED;
        Message packet{job.id_};
        if (!encode(ctx, argv[0], packet)) return JS_EXCEPTION;
        try {
            if (!job.out_.push(std::move(packet))) return JS_ThrowRangeError(ctx, "Worker reply queue is full");
        } catch (...) { return JS_ThrowOutOfMemory(ctx); }
        return JS_UNDEFINED;
    }
    static JSValue shutdown(JSContext* ctx, JSValueConst, int, JSValueConst*) {
        static_cast<Dedicated*>(JS_GetContextOpaque(ctx))->closing_ = true;
        return JS_UNDEFINED;
    }
    static JSValue bootstrap(JSContext* ctx, const std::string& name) {
        static constexpr char prelude[] =
#include "worker_scope.inc"
        ;
        panel::Value factory(ctx, JS_Eval(ctx, prelude, sizeof(prelude)-1, "<worker-host>", JS_EVAL_TYPE_GLOBAL));
        if (JS_IsException(factory.v)) return JS_EXCEPTION;
        JSValue args[] = { JS_NewCFunction(ctx, send, "postMessage", 1), JS_NewCFunction(ctx, shutdown, "close", 0),
            JS_NewCFunction(ctx, detach, "detach", 1), JS_NewCFunction(ctx, decodeBytes, "decodeBytes", 4),
            JS_NewStringLen(ctx, name.data(), name.size()), JS_NewCFunction(ctx, copyData, "copyData", 1) };
        JSValue result = JS_Call(ctx, factory.v, JS_UNDEFINED, int(std::size(args)), args);
        for (auto arg : args) JS_FreeValue(ctx, arg);
        return result;
    }
    static std::string reason(JSContext* ctx) {
        panel::Value exception(ctx, JS_GetException(ctx));
        const char* message = JS_ToCString(ctx, exception.v);
        std::string result = message ? std::string(message, strnlen_s(message, 420)) : "Worker execution failed";
        if (message) JS_FreeCString(ctx, message);
        return result;
    }
    std::string pump(JSRuntime* rt, JSContext* ctx, const std::string& source, const std::string& name) {
        deadline_ = GetTickCount64() + 250;
        panel::Value handler(ctx, bootstrap(ctx, name));
        if (JS_IsException(handler.v)) return reason(ctx);
        {
            panel::Value script(ctx, JS_Eval(ctx, source.c_str(), source.size(), "<local-worker>", JS_EVAL_TYPE_GLOBAL));
            if (JS_IsException(script.v)) return reason(ctx);
        }
        while (!cancel_ && !closing_) {
            for (unsigned jobs = 0; JS_IsJobPending(rt); ++jobs) {
                if (cancel_ || closing_) return {};
                if (jobs >= 4096 || GetTickCount64() >= deadline_) return "Worker microtasks exceeded their time budget";
                JSContext* job = ctx;
                if (JS_ExecutePendingJob(rt, &job) < 0) return reason(ctx);
            }
            int32_t delay = -1;
            {
                panel::Value next(ctx, JS_NewString(ctx, "delay"));
                panel::Value result(ctx, JS_Call(ctx, handler.v, JS_UNDEFINED, 1, &next.v));
                if (JS_IsException(result.v) || JS_ToInt32(ctx, &delay, result.v) < 0) return reason(ctx);
            }
            // A worker with no timers blocks here until it receives a message or is terminated.
            if (delay != 0) in_.wait(delay);
            if (cancel_) return {};
            deadline_ = GetTickCount64() + 100;
            Message packet;
            const bool message = delay != 0 && in_.pop(packet);
            panel::Value kind(ctx, JS_NewString(ctx, message ? "message" : "timer"));
            panel::Value data(ctx, message ? decode(ctx, packet) : JS_UNDEFINED);
            if (JS_IsException(data.v)) return reason(ctx);
            JSValue args[] = {kind.v, data.v};
            panel::Value result(ctx, JS_Call(ctx, handler.v, JS_UNDEFINED, 2, args));
            if (JS_IsException(result.v)) return reason(ctx);
        }
        return {};
    }
    void run(std::string source, std::string name) noexcept {
        Message terminal{id_, {}, {}, true};
        try {
            std::unique_ptr<JSRuntime, decltype(&JS_FreeRuntime)> rt(JS_NewRuntime(), JS_FreeRuntime);
            if (!rt) throw std::bad_alloc();
            JS_SetMemoryLimit(rt.get(), 16u * 1024 * 1024);
            JS_SetMaxStackSize(rt.get(), 384u * 1024);
            JS_SetCanBlock(rt.get(), false);
            JS_SetInterruptHandler(rt.get(), [](JSContext*, void* opaque) -> int {
                const auto& job = *static_cast<Dedicated*>(opaque);
                return job.cancel_ || GetTickCount64() >= job.deadline_;
            }, this);
            deadline_ = GetTickCount64() + 250;
            std::unique_ptr<JSContext, decltype(&JS_FreeContext)> ctx(JS_NewContext(rt.get()), JS_FreeContext);
            if (!ctx) throw std::bad_alloc();
            JS_SetContextOpaque(ctx.get(), this);
            terminal.error = pump(rt.get(), ctx.get(), source, name);
        } catch (...) { terminal.error = "Worker could not start"; }
        if (!cancel_) {
            try { out_.push(std::move(terminal)); }
            catch (...) {} // The owning plugin can still terminate a failed task.
        }
    }
public:
    Dedicated(uint32_t id, Mailbox& replies, std::string source, std::string name)
        : id_(id), out_(replies), thread_(&Dedicated::run, this, std::move(source), std::move(name)) {}
    ~Dedicated() {
        cancel_ = true;
        in_.close();
        thread_.join();
    }
    bool post(Message&& packet) { return in_.push(std::move(packet)); }
};

class Workers {
    Mailbox replies_;
    std::unordered_map<uint32_t, std::unique_ptr<Dedicated>> active_;
    uint32_t next_{};
public:
    bool active() const { return !active_.empty(); }
    void attach(HWND owner) { replies_.attach(owner); }
    bool wait(int delay) { return replies_.wait(delay); }
    void terminate(uint32_t id) {
        active_.erase(id);
        replies_.discard(id);
    }
    void clear() {
        replies_.attach(nullptr);
        while (!active_.empty()) terminate(active_.begin()->first);
    }
    JSValue start(JSContext* ctx, int argc, JSValueConst* argv) {
        if (active_.size() >= maxWorkers || next_ == UINT32_MAX)
            return JS_ThrowRangeError(ctx, "Only two simultaneous workers are allowed per plugin");
        if (argc != 2 || !JS_IsArrayBuffer(argv[0]) || !JS_IsString(argv[1]))
            return JS_ThrowTypeError(ctx, "Expected local script bytes and a worker name");
        size_t size{};
        const auto bytes = JS_GetArrayBuffer(ctx, &size, argv[0]);
        if (!bytes && JS_HasException(ctx)) return JS_EXCEPTION;
        if (size > maxScript) return JS_ThrowRangeError(ctx, "Worker script exceeds 512 KiB");
        size_t length{};
        const char* name = JS_ToCStringLen(ctx, &length, argv[1]);
        if (!name) return JS_EXCEPTION;
        if (length > 256) { JS_FreeCString(ctx, name); return JS_ThrowRangeError(ctx, "Worker name exceeds 256 bytes"); }
        const auto id = ++next_;
        try {
            std::string source;
            if (size) source.assign(reinterpret_cast<const char*>(bytes), size);
            active_.emplace(id, std::make_unique<Dedicated>(id, replies_, std::move(source), std::string(name, length)));
        } catch (...) {
            JS_FreeCString(ctx, name);
            return JS_ThrowInternalError(ctx, "Could not start a local worker");
        }
        JS_FreeCString(ctx, name);
        return JS_NewUint32(ctx, id);
    }
    JSValue post(JSContext* ctx, uint32_t id, JSValueConst value) {
        Message packet{id};
        if (!encode(ctx, value, packet)) return JS_EXCEPTION;
        // A property getter invoked during serialization may have stopped the task.
        const auto it = active_.find(id);
        if (it == active_.end()) return JS_UNDEFINED;
        try {
            if (!it->second->post(std::move(packet))) return JS_ThrowRangeError(ctx, "Worker message queue is full");
        } catch (...) { return JS_ThrowOutOfMemory(ctx); }
        return JS_UNDEFINED;
    }
    bool dispatch(JSContext* ctx, JSValueConst receiver) {
        Message packet;
        if (!replies_.pop(packet)) return false;
        if (!active_.contains(packet.id)) return true;
        if (packet.terminal) active_.erase(packet.id);
        const char* type = !packet.terminal ? "message" : packet.error.empty() ? "close" : "error";
        panel::Value data(ctx, packet.terminal ? JS_NewString(ctx, packet.error.c_str()) : decode(ctx, packet));
        if (JS_IsException(data.v)) return true;
        panel::Value fn(ctx, JS_GetPropertyStr(ctx, receiver, "worker"));
        panel::Value kind(ctx, JS_NewString(ctx, type));
        JSValue args[]{JS_NewUint32(ctx, packet.id), kind.v, data.v};
        panel::Value result(ctx, JS_Call(ctx, fn.v, JS_UNDEFINED, 3, args));
        return true;
    }
};
} // namespace bp::compat::web
