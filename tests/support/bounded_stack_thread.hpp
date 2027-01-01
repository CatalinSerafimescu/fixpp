#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/support/bounded_stack_thread.hpp — TEST-ONLY. Runs a callable on a thread whose stack
// size the caller chooses, and reports how much of that stack it used. `std::thread` cannot do
// this, and the default is no witness for a small stack: the top CMakeLists.txt links every
// MSVC test executable with a larger one (`/STACK`), which `std::thread` inherits.
//
// A callable that needs more than the size ends the process, so a caller belongs in an
// executable of its own.

#include <cstddef>
#include <exception>
#include <system_error>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <process.h>
#include <windows.h>

#include <cerrno>
#elif defined(__linux__)
#include <pthread.h>

#include <cstdint>
#include <cstring>
#else
#error "bounded_stack_thread.hpp: no implementation for this platform"
#endif

namespace fixpp::test_support {

namespace detail {

template <class Fn>
struct bounded_stack_call {
    Fn const& fn;
    std::size_t used = 0;
    std::exception_ptr error;

    void invoke() noexcept {
        try {
            fn();
        } catch (...) {
            error = std::current_exception();
        }
    }
};

#if defined(_WIN32)

// Windows commits a stack page by page as it is touched and never gives one back, so the
// lowest committed page is the deepest the thread has been.
template <class Fn>
unsigned __stdcall bounded_stack_entry(void* arg) {
    auto& call = *static_cast<bounded_stack_call<Fn>*>(arg);
    call.invoke();
    ULONG_PTR bottom = 0;
    ULONG_PTR top = 0;
    GetCurrentThreadStackLimits(&bottom, &top);
    MEMORY_BASIC_INFORMATION region{};
    for (ULONG_PTR at = bottom; at < top; at += region.RegionSize) {
        if (VirtualQuery(reinterpret_cast<void const*>(at), &region, sizeof(region)) == 0) {
            break;
        }
        if (region.State == MEM_COMMIT && (region.Protect & PAGE_GUARD) == 0) {
            call.used = top - at;
            break;
        }
    }
    return 0;
}

#else

inline constexpr unsigned char kStackPaint = 0xA5;

// Paints the unused part of the calling thread's stack. What a callee then overwrites tells
// how deep it went. The gap leaves this function's own frames alone.
[[gnu::noinline]] inline void paint_stack(unsigned char* bottom) {
    constexpr std::size_t kGap = 4096;
    auto const here = reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0));
    std::memset(bottom, kStackPaint, here - reinterpret_cast<std::uintptr_t>(bottom) - kGap);
}

template <class Fn>
void* bounded_stack_entry(void* arg) {
    auto& call = *static_cast<bounded_stack_call<Fn>*>(arg);
    pthread_attr_t attr;
    void* bottom = nullptr;
    std::size_t size = 0;
    if (pthread_getattr_np(pthread_self(), &attr) == 0) {
        pthread_attr_getstack(&attr, &bottom, &size);
        pthread_attr_destroy(&attr);
    }
    auto* const base = static_cast<unsigned char*>(bottom);
    if (base != nullptr) {
        paint_stack(base);
    }
    call.invoke();
    std::size_t untouched = 0;
    while (untouched < size && base[untouched] == kStackPaint) {
        ++untouched;
    }
    call.used = size - untouched;
    return nullptr;
}

#endif

}  // namespace detail

// Runs `fn()` on a new thread with a stack of `stack_bytes` (Windows rounds the size up to its
// allocation granularity, so give it a multiple of that), waits for it, and returns the bytes
// of that stack in use at the deepest point, the thread's own start-up included (on Windows to
// the page). An exception from `fn` is rethrown here. Throws `std::system_error` when the thread
// cannot be made. Not for a sanitizer build: it writes to the stack below the live frames.
template <class Fn>
std::size_t run_with_stack(std::size_t stack_bytes, Fn const& fn) {
    detail::bounded_stack_call<Fn> call{.fn = fn, .used = 0, .error = nullptr};
#if defined(_WIN32)
    auto const thread = reinterpret_cast<HANDLE>(_beginthreadex(
        nullptr, static_cast<unsigned>(stack_bytes), &detail::bounded_stack_entry<Fn>, &call,
        STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr));
    if (thread == nullptr) {
        throw std::system_error(errno, std::generic_category(), "_beginthreadex");
    }
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
#else
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_t thread{};
    int rc = pthread_attr_setstacksize(&attr, stack_bytes);
    if (rc == 0) {
        rc = pthread_create(&thread, &attr, &detail::bounded_stack_entry<Fn>, &call);
    }
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        throw std::system_error(rc, std::generic_category(), "a thread with a chosen stack size");
    }
    pthread_join(thread, nullptr);
#endif
    if (call.error) {
        std::rethrow_exception(call.error);
    }
    return call.used;
}

}  // namespace fixpp::test_support
