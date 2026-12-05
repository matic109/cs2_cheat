// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "StreamerOverlay.h"
#include <dwmapi.h>
#include <cwchar>

namespace cs2 {
namespace {
constexpr DWORD ExcludeFromCapture = 0x11;
bool captureExclusionSupported() {
    // Older Windows accepts 0x11 but silently substitutes a black recording rectangle.
    using Version = LONG (WINAPI*)(OSVERSIONINFOW*);
    const auto module = GetModuleHandleW(L"ntdll.dll");
    const auto address = module ? GetProcAddress(module,"RtlGetVersion") : nullptr;
    Version version{};
    static_assert(sizeof(version) == sizeof(address),"Unexpected function pointer size.");
    std::memcpy(&version,&address,sizeof(version));
    OSVERSIONINFOW info{}; info.dwOSVersionInfoSize = sizeof(info);
    BOOL composing{};
    return version && version(&info) == 0 &&
        (info.dwMajorVersion > 10 || (info.dwMajorVersion == 10 && info.dwBuildNumber >= 19041)) &&
        SUCCEEDED(DwmIsCompositionEnabled(&composing)) && composing;
}
bool targetForeground(HWND target) {
    return IsWindow(target) && IsWindowVisible(target) && !IsIconic(target) &&
        GetAncestor(GetForegroundWindow(),GA_ROOT) == GetAncestor(target,GA_ROOT);
}
struct PhysicalCoordinates {
    DPI_AWARENESS_CONTEXT previous{SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)};
    ~PhysicalCoordinates() { if (previous) SetThreadDpiAwarenessContext(previous); }
};
}

DWORD WINAPI StreamerOverlay::windowThread(void* data) {
    auto& self = *static_cast<StreamerOverlay*>(data);
    const auto instance = GetModuleHandleW(nullptr);
    PhysicalCoordinates physical;
    std::array<wchar_t,96> className{};
    std::swprintf(className.data(),className.size(),L"CS2Internal.StreamerOverlay.%lu.%lu",
        GetCurrentProcessId(),GetCurrentThreadId());
    WNDCLASSEXW klass{};
    klass.cbSize = sizeof(klass);
    klass.lpfnWndProc = DefWindowProcW;
    klass.hInstance = instance;
    klass.lpszClassName = className.data();
    const bool registered = RegisterClassExW(&klass) != 0;
    if (registered) {
        self.window_ = CreateWindowExW(WS_EX_TOPMOST|WS_EX_NOREDIRECTIONBITMAP|WS_EX_LAYERED|
            WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,klass.lpszClassName,L"",WS_POPUP,
            0,0,1,1,nullptr,nullptr,instance,nullptr);
    }
    DWORD affinity{};
    if (self.window_ && SetLayeredWindowAttributes(self.window_,0,255,LWA_ALPHA) &&
        SetWindowDisplayAffinity(self.window_,ExcludeFromCapture) &&
        GetWindowDisplayAffinity(self.window_,&affinity) && affinity == ExcludeFromCapture) {
        self.windowResult_ = S_OK;
    } else self.windowResult_ = E_FAIL;
    SetEvent(self.ready_);
    if (SUCCEEDED(self.windowResult_)) {
        HANDLE events[] = {self.stop_,self.update_};
        bool running = true;
        while (running) {
            const DWORD wait = MsgWaitForMultipleObjects(2,events,FALSE,50,QS_ALLINPUT);
            if (wait == WAIT_OBJECT_0 || wait == WAIT_FAILED) break;
            if (wait == WAIT_OBJECT_0+1) {
                // Cross-thread asynchronous placement can show an HWND without promoting it.
                // Apply placement here and acknowledge the actual desktop state to the renderer.
                AcquireSRWLockExclusive(&self.windowLock_);
                const auto& bounds = self.requestedBounds_;
                const bool visible = self.requestedVisible_ && targetForeground(self.target_);
                const bool placed = visible ? SetWindowPos(self.window_,HWND_TOPMOST,bounds.left,bounds.top,
                    bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOACTIVATE|SWP_SHOWWINDOW) != FALSE :
                    SetWindowPos(self.window_,nullptr,0,0,0,0,
                        SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_HIDEWINDOW) != FALSE;
                self.placementResult_ = placed && (!visible || (IsWindowVisible(self.window_) &&
                    (GetWindowLongPtrW(self.window_,GWL_EXSTYLE)&WS_EX_TOPMOST))) ? S_OK : E_FAIL;
                SetEvent(self.updated_);
                ReleaseSRWLockExclusive(&self.windowLock_);
            }
            MSG message{};
            while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
                if (message.message == WM_QUIT) { running = false; break; }
                TranslateMessage(&message); DispatchMessageW(&message);
            }
            // Also hide on alt-tab/minimize when the game stops presenting entirely.
            if (!targetForeground(self.target_)) ShowWindow(self.window_,SW_HIDE);
        }
    }
    if (self.window_) DestroyWindow(self.window_);
    if (registered) UnregisterClassW(klass.lpszClassName,instance);
    return 0;
}

bool StreamerOverlay::fail(const char* reason) {
    faulted_ = true; error_ = reason; hide(); return false;
}

bool StreamerOverlay::create(ID3D11Device* device, HWND target, UINT width, UINT height) {
    target_ = target;
    ready_ = CreateEventW(nullptr,TRUE,FALSE,nullptr);
    stop_ = CreateEventW(nullptr,TRUE,FALSE,nullptr);
    update_ = CreateEventW(nullptr,FALSE,FALSE,nullptr);
    updated_ = CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if (!ready_ || !stop_ || !update_ || !updated_) return fail("Overlay synchronization unavailable.");
    thread_ = CreateThread(nullptr,0,&StreamerOverlay::windowThread,this,0,nullptr);
    if (!thread_ || WaitForSingleObject(ready_,5000) != WAIT_OBJECT_0 || FAILED(windowResult_))
        return fail("Windows capture exclusion unavailable.");
    IDXGIDevice* dxgi{};
    IDXGIAdapter* adapter{};
    IDXGIFactory2* factory{};
    HRESULT hr = device->QueryInterface(__uuidof(IDXGIDevice),reinterpret_cast<void**>(&dxgi));
    if (SUCCEEDED(hr)) hr = dxgi->GetAdapter(&adapter);
    if (SUCCEEDED(hr)) hr = adapter->GetParent(__uuidof(IDXGIFactory2),reinterpret_cast<void**>(&factory));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width; desc.Height = height;
    desc.BufferCount = 2; desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; desc.SampleDesc.Count = 1;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.Scaling = DXGI_SCALING_STRETCH; desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    if (SUCCEEDED(hr)) hr = factory->CreateSwapChainForComposition(device,&desc,nullptr,&chain_);
    if (SUCCEEDED(hr)) hr = DCompositionCreateDevice(dxgi,__uuidof(IDCompositionDevice),reinterpret_cast<void**>(&composition_));
    if (SUCCEEDED(hr)) hr = composition_->CreateTargetForHwnd(window_,TRUE,&compositionTarget_);
    if (SUCCEEDED(hr)) hr = composition_->CreateVisual(&visual_);
    if (SUCCEEDED(hr)) hr = visual_->SetContent(chain_);
    if (SUCCEEDED(hr)) hr = compositionTarget_->SetRoot(visual_);
    if (SUCCEEDED(hr)) hr = composition_->Commit();
    release(factory); release(adapter); release(dxgi);
    if (FAILED(hr) || !renderer_.initialize(chain_)) return fail("Transparent overlay creation failed.");
    device_ = device; device_->AddRef();
    width_ = width; height_ = height;
    return true;
}

bool StreamerOverlay::resize(UINT width, UINT height) {
    if (width == width_ && height == height_) return true;
    if (FAILED(chain_->ResizeBuffers(0,width,height,DXGI_FORMAT_UNKNOWN,0)) || !renderer_.initialize(chain_)) {
        return fail("Overlay resize failed.");
    }
    width_ = width; height_ = height; clientWidth_ = clientHeight_ = 0;
    return true;
}

void StreamerOverlay::hide() {
    displayedBounds_ = {};
    if (!window_ || !update_) return;
    AcquireSRWLockExclusive(&windowLock_);
    requestedVisible_ = false;
    ReleaseSRWLockExclusive(&windowLock_);
    SetEvent(update_);
}

bool StreamerOverlay::show() {
    if (EqualRect(&bounds_,&displayedBounds_) && IsWindowVisible(window_) &&
        (GetWindowLongPtrW(window_,GWL_EXSTYLE)&WS_EX_TOPMOST)) return true;
    AcquireSRWLockExclusive(&windowLock_);
    requestedBounds_ = bounds_; requestedVisible_ = true;
    ResetEvent(updated_);
    ReleaseSRWLockExclusive(&windowLock_);
    if (!SetEvent(update_) || WaitForSingleObject(updated_,1000) != WAIT_OBJECT_0)
        return fail("Overlay display thread unavailable.");
    AcquireSRWLockShared(&windowLock_);
    const bool placed = SUCCEEDED(placementResult_);
    ReleaseSRWLockShared(&windowLock_);
    if (!placed) return fail("Overlay display failed.");
    displayedBounds_ = bounds_;
    return true;
}

bool StreamerOverlay::begin(IDXGISwapChain* game, HWND target, UINT width, UINT height, bool foreground) {
    if (faulted_) return false;
    if (!game || !target || !IsWindow(target) || width < 320 || height < 200 || width > 32768 || height > 32768)
        return fail("Invalid game window or dimensions.");
    BOOL fullscreen{};
    if (FAILED(game->GetFullscreenState(&fullscreen,nullptr)) || fullscreen)
        return fail("Use windowed or borderless mode.");
    if (!captureExclusionSupported()) return fail("Requires Windows 10 2004+ and desktop composition.");
    ID3D11Device* device{};
    if (FAILED(game->GetDevice(__uuidof(ID3D11Device),reinterpret_cast<void**>(&device))))
        return fail("Game graphics device unavailable.");
    if (device_ && (device_ != device || target_ != target)) reset();
    const bool created = device_ || create(device,target,width,height);
    release(device);
    if (!created) return false;
    if (!resize(width,height)) return false;
    DWORD affinity{};
    if (!GetWindowDisplayAffinity(window_,&affinity) || affinity != ExcludeFromCapture)
        return fail("Window capture exclusion was lost.");
    PhysicalCoordinates physical;
    RECT client{};
    POINT origin{};
    const bool positioned = GetClientRect(target,&client) && ClientToScreen(target,&origin);
    const LONG clientWidth = client.right-client.left, clientHeight = client.bottom-client.top;
    if (!positioned || clientWidth <= 0 || clientHeight <= 0) return fail("Game client area unavailable.");
    if (clientWidth != clientWidth_ || clientHeight != clientHeight_) {
        D2D_MATRIX_3X2_F transform{};
        transform._11 = static_cast<float>(clientWidth)/static_cast<float>(width);
        transform._22 = static_cast<float>(clientHeight)/static_cast<float>(height);
        if (FAILED(visual_->SetTransform(transform)) || FAILED(composition_->Commit())) return fail("Overlay scaling failed.");
        clientWidth_ = clientWidth; clientHeight_ = clientHeight;
    }
    bounds_ = {origin.x,origin.y,origin.x+clientWidth,origin.y+clientHeight};
    foreground_ = foreground && targetForeground(target);
    if (!foreground_) hide();
    renderer_.begin(static_cast<float>(width),static_cast<float>(height));
    if (!renderer_.clear(chain_)) return fail("Overlay clear failed.");
    return true;
}

bool StreamerOverlay::present() {
    if (faulted_ || !window_ || !chain_) return false;
    DWORD affinity{};
    if (!GetWindowDisplayAffinity(window_,&affinity) || affinity != ExcludeFromCapture)
        return fail("Window capture exclusion was lost.");
    if ((!renderer_.empty() && !renderer_.flush(chain_)) || FAILED(chain_->Present(0,0)))
        return fail("Overlay presentation failed.");
    if (foreground_ && targetForeground(target_)) {
        if (!show()) return false;
    } else hide();
    return true;
}

void StreamerOverlay::reset() {
    hide();
    renderer_.reset();
    release(visual_); release(compositionTarget_); release(composition_); release(chain_); release(device_);
    // Window destruction and procedure removal must finish on their creating thread before DLL unload.
    if (stop_) SetEvent(stop_);
    if (thread_) { WaitForSingleObject(thread_,INFINITE); CloseHandle(thread_); }
    if (ready_) CloseHandle(ready_);
    if (stop_) CloseHandle(stop_);
    if (update_) CloseHandle(update_);
    if (updated_) CloseHandle(updated_);
    thread_ = ready_ = stop_ = update_ = updated_ = nullptr;
    window_ = target_ = nullptr; width_ = height_ = 0; clientWidth_ = clientHeight_ = 0;
    bounds_ = requestedBounds_ = displayedBounds_ = {}; requestedVisible_ = false; placementResult_ = E_FAIL;
    windowResult_ = E_FAIL; faulted_ = foreground_ = false; error_.clear();
}
}
