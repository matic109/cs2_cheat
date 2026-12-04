#pragma once
#include "Common.h"
#include <atomic>

namespace cs2 {
// SDL 3.2+ public C ABI; window and event objects remain owned by SDL.
class SdlInput {
    using Window = void;
    using Filter = bool (__cdecl*)(void*,void*);
    using SetMode = bool (__cdecl*)(Window*,bool);
    using GetMode = bool (__cdecl*)(Window*);
    using MouseState = std::uint32_t (__cdecl*)(float*,float*);
    using KeyboardState = const bool* (__cdecl*)(int*);
    static std::atomic<SdlInput*> active_;
    static thread_local unsigned adjusting_;
    std::atomic<bool> captured_{};
    std::atomic<unsigned> callbacks_{};
    std::atomic<Window*> window_{};
    std::atomic<std::uint32_t> windowId_{};
    std::atomic<bool> wantedRelative_{}, wantedGrab_{};
    std::atomic<std::uint32_t> blockedButtons_{};
    HMODULE module_{};
    SetMode setRelative_{}, setGrab_{};
    GetMode getRelative_{}, getGrab_{};
    MouseState relativeMouse_{}, mouseState_{}, globalMouse_{};
    KeyboardState keyboard_{};
    const bool* releasedKeys_{};
    void (__cdecl* warp_)(Window*,float,float){};
    Window** (__cdecl* windows_)(int*){};
    Window* (__cdecl* fromId_)(std::uint32_t){};
    std::uint32_t (__cdecl* id_)(Window*){};
    std::uint32_t (__cdecl* properties_)(Window*){};
    void* (__cdecl* property_)(std::uint32_t,const char*,void*){};
    void (__cdecl* free_)(void*){};
    bool (__cdecl* getFilter_)(Filter*,void**){};
    void (__cdecl* setFilter_)(Filter,void*){};
    void (__cdecl* flush_)(std::uint32_t,std::uint32_t){};
    void (__cdecl* resetKeyboard_)(){};
    bool (__cdecl* pushEvent_)(void*){};
    Filter previousFilter_{};
    void* previousData_{};
    SRWLOCK filterLock_ = SRWLOCK_INIT;
    std::array<void*,7> hooks_{};
    struct Callback {
        SdlInput* input;
        explicit Callback(SdlInput* value) : input(value) { if (input) input->callbacks_.fetch_add(1); }
        ~Callback() { if (input) input->callbacks_.fetch_sub(1); }
    };
    struct Adjustment { Adjustment() { ++adjusting_; } ~Adjustment() { --adjusting_; } };
    Window* find(HWND window) const;
    std::uint32_t buttons(std::uint32_t state);
    static bool __cdecl setRelative(Window* window, bool value);
    static bool __cdecl setGrab(Window* window, bool value);
    static std::uint32_t __cdecl relativeMouse(float* x, float* y);
    static std::uint32_t __cdecl mouseState(float* x, float* y);
    static std::uint32_t __cdecl globalMouse(float* x, float* y);
    static const bool* __cdecl keyboard(int* count);
    static void __cdecl warp(Window* window, float x, float y);
    static bool __cdecl filter(void* data, void* event);
public:
    bool install(HMODULE module = nullptr);
    bool capture(HWND window, bool value);
    bool captured() const { return captured_.load(); }
    bool installed() const { return module_ != nullptr; }
    unsigned callbacks() const { return callbacks_.load(); }
};
}
