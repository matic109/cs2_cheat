#include "MenuInput.h"

namespace cs2 {
namespace { constexpr UINT SyncCursor = WM_APP+0x4D1; }
std::atomic<MenuInput*> MenuInput::attached_{};
bool MenuInput::attach(HWND window) {
    if (!window || !IsWindow(window)) return false;
    if (window_.load() == window) return true;
    if (window_.load() || (attached_.load() && attached_.load() != this)) return false;
    DWORD pid{}; GetWindowThreadProcessId(window,&pid);
    if (pid != GetCurrentProcessId()) return false;
    const auto previous = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window,GWLP_WNDPROC));
    if (!previous) return false;
    previous_.store(previous); window_.store(window); attached_ = this;
    SetLastError(0);
    const auto replaced = SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&procedure));
    if (!replaced && GetLastError()) { window_.store(nullptr); attached_ = nullptr; return false; }
    if (replaced) previous_.store(reinterpret_cast<WNDPROC>(replaced));
    return true;
}
bool MenuInput::detach() {
    capture(false);
    const auto window = window_.load();
    if (!window || !IsWindow(window)) {
        // SDL release must run on its event thread before that thread destroys its window.
        if (sdl_.captured()) return false;
        window_.store(nullptr); if (attached_.load() == this) attached_.store(nullptr); return true;
    }
    if (syncPending_.load() || sdl_.captured()) {
        DWORD_PTR result{};
        if (!SendMessageTimeoutW(window,SyncCursor,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,1000,&result) ||
            syncPending_.load() || sdl_.captured()) return false;
    }
    if (reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window,GWLP_WNDPROC)) != &procedure) return false;
    SetLastError(0);
    if (!SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(previous_.load())) && GetLastError()) return false;
    window_.store(nullptr);
    attached_.store(nullptr);
    // The instance stays alive until callbacks and their machine-code epilogues have returned.
    return true;
}
void MenuInput::capture(bool value) {
    if (capturing_.exchange(value) == value) return;
    AcquireSRWLockExclusive(&lock_);
    pointer_.down = pointer_.pressed = pointer_.released = false;
    rawTick_ = 0;
    if (value) {
        RECT client{};
        if (GetClientRect(window_.load(),&client) && client.right > 0 && client.bottom > 0) {
            if (!pointer_.valid) pointer_.position = {static_cast<float>(client.right)*0.5f,static_cast<float>(client.bottom)*0.5f};
            pointer_.valid = true;
        }
        pointer_.down = (GetAsyncKeyState(VK_LBUTTON)&0x8000) != 0;
        armed_ = !pointer_.down;
    } else armed_ = false;
    ReleaseSRWLockExclusive(&lock_);
    requestSync();
}
void MenuInput::requestSync() {
    syncPending_.store(true);
    const auto window = window_.load();
    if (GetWindowThreadProcessId(window,nullptr) == GetCurrentThreadId()) synchronize();
    else if (!PostMessageW(window,SyncCursor,0,0)) failed_.store(true);
}
void MenuInput::synchronize() {
    if (synchronizing_) return;
    synchronizing_ = true;
    // SDL mouse mode changes belong to the window/event thread, not the render thread.
    for (int pass = 0; pass < 3 && syncPending_.exchange(false); ++pass) {
        if (!sdl_.capture(window_.load(),capturing_.load())) {
            failed_.store(true); capturing_.store(false);
        }
    }
    synchronizing_ = false;
}
void MenuInput::button(bool down) {
    AcquireSRWLockExclusive(&lock_);
    if (pointer_.down != down) {
        if (down) pointer_.pressed = pointer_.pressed || armed_;
        else { pointer_.released = pointer_.released || armed_; armed_ = true; }
        pointer_.down = down;
    }
    ReleaseSRWLockExclusive(&lock_);
}
void MenuInput::movement(Point position, bool relative) {
    RECT client{};
    if (!GetClientRect(window_.load(),&client) || client.right <= 0 || client.bottom <= 0) return;
    AcquireSRWLockExclusive(&lock_);
    if (relative) { position.x += pointer_.position.x; position.y += pointer_.position.y; }
    pointer_.position = {std::clamp(position.x,0.0f,static_cast<float>(client.right-1)),
        std::clamp(position.y,0.0f,static_cast<float>(client.bottom-1))};
    pointer_.valid = true;
    ReleaseSRWLockExclusive(&lock_);
}
void MenuInput::raw(HRAWINPUT input) {
    RAWINPUT data{};
    UINT bytes = sizeof(data);
    const auto read = GetRawInputData(input,RID_INPUT,&data,&bytes,sizeof(RAWINPUTHEADER));
    if (read == UINT(-1) || read < sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE) || data.header.dwType != RIM_TYPEMOUSE) return;
    const auto& mouse = data.data.mouse;
    if (!(mouse.usFlags&MOUSE_MOVE_ABSOLUTE)) movement({static_cast<float>(mouse.lLastX),static_cast<float>(mouse.lLastY)},true);
    else {
        const bool desktop = (mouse.usFlags&MOUSE_VIRTUAL_DESKTOP) != 0;
        const int left = desktop ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0, top = desktop ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0;
        const int width = GetSystemMetrics(desktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN),
            height = GetSystemMetrics(desktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
        POINT point{left+MulDiv(mouse.lLastX,width,65535),top+MulDiv(mouse.lLastY,height,65535)};
        if (ScreenToClient(window_.load(),&point)) movement({static_cast<float>(point.x),static_cast<float>(point.y)},false);
    }
    AcquireSRWLockExclusive(&lock_); rawTick_ = GetTickCount64(); ReleaseSRWLockExclusive(&lock_);
    if (mouse.usButtonFlags&RI_MOUSE_LEFT_BUTTON_DOWN) button(true);
    if (mouse.usButtonFlags&RI_MOUSE_LEFT_BUTTON_UP) button(false);
}
MenuPointer MenuInput::snapshot(float width, float height) {
    MenuPointer result;
    RECT client{};
    if (!capturing_.load() || !std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0 ||
        !GetClientRect(window_.load(),&client) || client.right <= 0 || client.bottom <= 0) return result;
    AcquireSRWLockExclusive(&lock_);
    result = pointer_; pointer_.pressed = pointer_.released = false;
    ReleaseSRWLockExclusive(&lock_);
    result.position.x *= width/static_cast<float>(client.right);
    result.position.y *= height/static_cast<float>(client.bottom);
    return result;
}
LRESULT CALLBACK MenuInput::procedure(HWND window, UINT message, WPARAM parameter, LPARAM data) {
    auto* input = attached_.load();
    if (!input) return DefWindowProcW(window,message,parameter,data);
    input->callbacks_.fetch_add(1);
    struct Finish { MenuInput* input; ~Finish() { input->callbacks_.fetch_sub(1); } } finish{input};
    const auto previous = input->previous_.load();
    if (message == SyncCursor) { input->synchronize(); return 0; }
    if (message == WM_KILLFOCUS || message == WM_NCDESTROY) input->capture(false);
    if (input->capturing_.load()) {
        if (message == WM_INPUT) {
            input->raw(reinterpret_cast<HRAWINPUT>(data));
            return DefWindowProcW(window,message,parameter,data);
        }
        if (message == WM_MOUSEMOVE) {
            AcquireSRWLockShared(&input->lock_); const auto tick = input->rawTick_; ReleaseSRWLockShared(&input->lock_);
            if (!tick || GetTickCount64()-tick > 120) input->movement({static_cast<float>(static_cast<short>(LOWORD(data))),
                static_cast<float>(static_cast<short>(HIWORD(data)))},false);
            return 0;
        }
        if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) { input->button(true); return 0; }
        if (message == WM_LBUTTONUP) { input->button(false); return 0; }
        if (message == WM_SETCURSOR) { SetCursor(nullptr); return TRUE; }
        if ((message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) || message == WM_KEYDOWN || message == WM_KEYUP ||
            message == WM_CHAR || message == WM_DEADCHAR) return 0;
    }
    return previous ? CallWindowProcW(previous,window,message,parameter,data) : DefWindowProcW(window,message,parameter,data);
}
}
