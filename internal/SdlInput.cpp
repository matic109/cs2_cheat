#include "SdlInput.h"
#include "MinHook.h"

namespace cs2 {
std::atomic<SdlInput*> SdlInput::active_{};
thread_local unsigned SdlInput::adjusting_{};
namespace {
constexpr std::uint32_t KeyDown = 0x300, TextEditing = 0x302, TextInput = 0x303,
    EditingCandidates = 0x307, MouseMotion = 0x400, MouseDown = 0x401, MouseUp = 0x402, MouseWheel = 0x403;
struct EventPrefix { std::uint32_t type{}, reserved{}; std::uint64_t timestamp{}; std::uint32_t windowId{}; };
static_assert(offsetof(EventPrefix,windowId) == 16,"SDL3 event prefix changed.");
template<class T> T symbol(HMODULE module, const char* name) {
    const auto address = GetProcAddress(module,name);
    static_assert(sizeof(T) == sizeof(address),"Windows function-pointer width changed.");
    T result{}; std::memcpy(&result,&address,sizeof(result)); return result;
}
}
bool SdlInput::install(HMODULE module) {
    if (module_) return true;
    if (!module) module = GetModuleHandleW(L"SDL3.dll");
    if (!module) return true;
    const auto version = symbol<int (__cdecl*)()>(module,"SDL_GetVersion");
    if (!version || version() < 3002000 || version() >= 4000000) return false;
    getRelative_ = symbol<GetMode>(module,"SDL_GetWindowRelativeMouseMode");
    getGrab_ = symbol<GetMode>(module,"SDL_GetWindowMouseGrab");
    windows_ = symbol<decltype(windows_)>(module,"SDL_GetWindows");
    fromId_ = symbol<decltype(fromId_)>(module,"SDL_GetWindowFromID");
    id_ = symbol<decltype(id_)>(module,"SDL_GetWindowID");
    properties_ = symbol<decltype(properties_)>(module,"SDL_GetWindowProperties");
    property_ = symbol<decltype(property_)>(module,"SDL_GetPointerProperty");
    free_ = symbol<decltype(free_)>(module,"SDL_free");
    getFilter_ = symbol<decltype(getFilter_)>(module,"SDL_GetEventFilter");
    setFilter_ = symbol<decltype(setFilter_)>(module,"SDL_SetEventFilter");
    flush_ = symbol<decltype(flush_)>(module,"SDL_FlushEvents");
    resetKeyboard_ = symbol<decltype(resetKeyboard_)>(module,"SDL_ResetKeyboard");
    pushEvent_ = symbol<decltype(pushEvent_)>(module,"SDL_PushEvent");
    if (!getRelative_ || !getGrab_ || !windows_ || !fromId_ || !id_ || !properties_ || !property_ || !free_ ||
        !getFilter_ || !setFilter_ || !flush_ || !resetKeyboard_ || !pushEvent_) return false;
    const char* names[] = {"SDL_SetWindowRelativeMouseMode","SDL_SetWindowMouseGrab","SDL_GetRelativeMouseState",
        "SDL_GetMouseState","SDL_GetGlobalMouseState","SDL_GetKeyboardState","SDL_WarpMouseInWindow"};
    void* replacements[] = {reinterpret_cast<void*>(&setRelative),reinterpret_cast<void*>(&setGrab),reinterpret_cast<void*>(&relativeMouse),
        reinterpret_cast<void*>(&mouseState),reinterpret_cast<void*>(&globalMouse),reinterpret_cast<void*>(&keyboard),reinterpret_cast<void*>(&warp)};
    void* originals[7]{};
    for (std::size_t index = 0; index < hooks_.size(); ++index) {
        hooks_[index] = reinterpret_cast<void*>(GetProcAddress(module,names[index]));
        if (!hooks_[index] || MH_CreateHook(hooks_[index],replacements[index],&originals[index]) != MH_OK) {
            for (std::size_t previous = 0; previous < index; ++previous) MH_RemoveHook(hooks_[previous]);
            hooks_.fill(nullptr); return false;
        }
    }
    setRelative_ = reinterpret_cast<SetMode>(originals[0]); setGrab_ = reinterpret_cast<SetMode>(originals[1]);
    relativeMouse_ = reinterpret_cast<MouseState>(originals[2]); mouseState_ = reinterpret_cast<MouseState>(originals[3]);
    globalMouse_ = reinterpret_cast<MouseState>(originals[4]); keyboard_ = reinterpret_cast<KeyboardState>(originals[5]);
    warp_ = reinterpret_cast<decltype(warp_)>(originals[6]);
    // SDL permits callers to retain keyboard-state pointers for the process lifetime.
    // Keep this 1 KiB neutral buffer in the process heap even after the DLL unloads.
    releasedKeys_ = static_cast<const bool*>(HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,1024));
    if (!releasedKeys_) { for (auto* hook : hooks_) MH_RemoveHook(hook); hooks_.fill(nullptr); return false; }
    module_ = module; active_.store(this);
    return true;
}
SdlInput::Window* SdlInput::find(HWND window) const {
    int count{};
    auto** windows = windows_(&count);
    Window* result{};
    if (windows && count > 0 && count <= 128) for (int index = 0; index < count; ++index)
        if (property_(properties_(windows[index]),"SDL.window.win32.hwnd",nullptr) == window) { result = windows[index]; break; }
    if (windows) free_(windows);
    return result;
}
bool SdlInput::capture(HWND nativeWindow, bool value) {
    if (!module_) return true;
    if (captured_.load() == value) return true;
    Adjustment adjustment;
    if (value) {
        auto* window = find(nativeWindow);
        if (!window) return false;
        window_.store(window); windowId_.store(id_(window));
        wantedRelative_.store(getRelative_(window)); wantedGrab_.store(getGrab_(window));
        Filter previous{}; void* previousData{};
        getFilter_(&previous,&previousData);
        AcquireSRWLockExclusive(&filterLock_);
        previousFilter_ = previous; previousData_ = previousData;
        ReleaseSRWLockExclusive(&filterLock_);
        // Releases held keys before suppressing new presses; SDL queues key-up events.
        resetKeyboard_();
        const auto held = mouseState_(nullptr,nullptr);
        for (unsigned button = 1; button <= 5; ++button) if (held&(1U<<(button-1))) {
            alignas(8) std::array<std::uint8_t,128> release{};
            const EventPrefix event{MouseUp,0,0,windowId_.load()};
            std::memcpy(release.data(),&event,sizeof(event));
            release[24] = static_cast<std::uint8_t>(button);
            pushEvent_(release.data());
        }
        captured_.store(true);
        setFilter_(&filter,this);
        const bool released = setRelative_(window,false) && setGrab_(window,false);
        float x{}, y{}; relativeMouse_(&x,&y);
        if (!released) { capture(nativeWindow,false); return false; }
    } else {
        auto* window = window_.load();
        const bool valid = window && fromId_(windowId_.load()) == window;
        blockedButtons_.store(globalMouse_(nullptr,nullptr));
        resetKeyboard_();
        flush_(MouseMotion,MouseWheel); flush_(KeyDown,KeyDown); flush_(TextEditing,TextInput); flush_(EditingCandidates,EditingCandidates);
        float x{}, y{}; relativeMouse_(&x,&y);
        Filter current{}; void* data{};
        if (getFilter_(&current,&data) && current == &filter && data == this) setFilter_(previousFilter_,previousData_);
        captured_.store(false);
        bool restored = true;
        if (valid) {
            restored = setGrab_(window,wantedGrab_.load());
            restored = setRelative_(window,wantedRelative_.load()) && restored;
        }
        window_.store(nullptr); windowId_.store(0);
        return restored;
    }
    return true;
}
std::uint32_t SdlInput::buttons(std::uint32_t state) {
    if (captured_.load()) return 0;
    const auto physical = globalMouse_(nullptr,nullptr);
    auto blocked = blockedButtons_.load();
    while (!blockedButtons_.compare_exchange_weak(blocked,blocked&physical)) {}
    return state&~blocked;
}
bool __cdecl SdlInput::setRelative(Window* window, bool value) {
    auto* input = active_.load(); Callback callback(input);
    if (!input) return false;
    if (!adjusting_ && input->captured_.load() && input->window_.load() == window) { input->wantedRelative_.store(value); value = false; }
    Adjustment adjustment;
    return input->setRelative_(window,value);
}
bool __cdecl SdlInput::setGrab(Window* window, bool value) {
    auto* input = active_.load(); Callback callback(input);
    if (!input) return false;
    if (!adjusting_ && input->captured_.load() && input->window_.load() == window) { input->wantedGrab_.store(value); value = false; }
    Adjustment adjustment;
    return input->setGrab_(window,value);
}
std::uint32_t __cdecl SdlInput::relativeMouse(float* x, float* y) {
    auto* input = active_.load(); Callback callback(input);
    if (!input) return 0;
    const auto state = input->relativeMouse_(x,y);
    if (adjusting_) return state;
    if (input->captured_.load()) { if (x) *x = 0; if (y) *y = 0; }
    return input->buttons(state);
}
std::uint32_t __cdecl SdlInput::mouseState(float* x, float* y) {
    auto* input = active_.load(); Callback callback(input);
    if (!input) return 0;
    const auto state = input->mouseState_(x,y);
    if (adjusting_) return state;
    if (input->captured_.load()) { if (x) *x = 0; if (y) *y = 0; }
    return input->buttons(state);
}
std::uint32_t __cdecl SdlInput::globalMouse(float* x, float* y) {
    auto* input = active_.load(); Callback callback(input);
    if (!input) return 0;
    const auto state = input->globalMouse_(x,y);
    if (adjusting_) return state;
    if (input->captured_.load()) { if (x) *x = 0; if (y) *y = 0; }
    return input->buttons(state);
}
const bool* __cdecl SdlInput::keyboard(int* count) {
    auto* input = active_.load(); Callback callback(input);
    if (!input) { if (count) *count = 0; return nullptr; }
    int length{}; const auto* state = input->keyboard_(&length);
    if (count) *count = length;
    return !adjusting_ && input->captured_.load() && length >= 0 && length <= 1024 ? input->releasedKeys_ : state;
}
void __cdecl SdlInput::warp(Window* window, float x, float y) {
    auto* input = active_.load(); Callback callback(input);
    if (input && (adjusting_ || !input->captured_.load() || input->window_.load() != window)) input->warp_(window,x,y);
}
bool __cdecl SdlInput::filter(void* data, void* event) {
    auto* input = static_cast<SdlInput*>(data); Callback callback(input);
    EventPrefix prefix{};
    if (event) std::memcpy(&prefix,event,sizeof(prefix));
    const bool keyboard = prefix.type == KeyDown || prefix.type == TextEditing || prefix.type == TextInput || prefix.type == EditingCandidates;
    const bool mouse = prefix.type == MouseMotion || prefix.type == MouseDown || prefix.type == MouseWheel;
    if (input->captured_.load() && (keyboard || mouse) && (!prefix.windowId || prefix.windowId == input->windowId_.load())) return false;
    AcquireSRWLockShared(&input->filterLock_);
    const auto previous = input->previousFilter_; auto* previousData = input->previousData_;
    ReleaseSRWLockShared(&input->filterLock_);
    return !previous || previous(previousData,event);
}
}
