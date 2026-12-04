#pragma once
#include "Menu.h"
#include "SdlInput.h"
#include <atomic>

namespace cs2 {
class MenuInput {
    static std::atomic<MenuInput*> attached_;
    std::atomic<HWND> window_{};
    std::atomic<WNDPROC> previous_{};
    std::atomic<bool> capturing_{};
    std::atomic<unsigned> callbacks_{};
    SRWLOCK lock_ = SRWLOCK_INIT;
    MenuPointer pointer_;
    SdlInput sdl_;
    std::atomic<bool> syncPending_{}, failed_{};
    bool synchronizing_{};
    bool armed_{};
    ULONGLONG rawTick_{};
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM parameter, LPARAM data);
    void button(bool down);
    void movement(Point position, bool relative);
    void raw(HRAWINPUT input);
    void requestSync();
    void synchronize();
public:
    bool installSdl(HMODULE module = nullptr) { return sdl_.install(module); }
    bool attach(HWND window);
    bool detach();
    void capture(bool value);
    bool capturing() const { return capturing_.load(); }
    bool failed() const { return failed_.load(); }
    unsigned callbacks() const { return callbacks_.load()+sdl_.callbacks(); }
    MenuPointer snapshot(float width, float height);
};
}
