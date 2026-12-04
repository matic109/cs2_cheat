// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "Game.h"
#include "Renderer.h"
#include "Aim.h"
#include "SceneDepth.h"
#include "MenuInput.h"
#include "MinHook.h"
#include <dxgi1_2.h>
#include <atomic>
#include <exception>
#include <tlhelp32.h>

namespace {
using Present = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT);
using Present1 = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain1*,UINT,UINT,const DXGI_PRESENT_PARAMETERS*);
using SetTargets = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,ID3D11RenderTargetView* const*,ID3D11DepthStencilView*);
using SetTargetsAndUavs = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,ID3D11RenderTargetView* const*,ID3D11DepthStencilView*,UINT,UINT,ID3D11UnorderedAccessView* const*,const UINT*);
Present originalPresent{};
Present1 originalPresent1{};
SetTargets originalSetTargets{};
SetTargetsAndUavs originalSetTargetsAndUavs{};
SetTargets originalDeferredTargets{};
SetTargetsAndUavs originalDeferredTargetsAndUavs{};
void* presentAddress{};
void* present1Address{};
void* setTargetsAddress{};
void* setTargetsAndUavsAddress{};
void* deferredTargetsAddress{};
void* deferredTargetsAndUavsAddress{};
HMODULE self{};
HANDLE stopEvent{}, frameEvent{}, settingsEvent{}, reloadEvent{}, menuEvent{}, statusMapping{};
struct SharedStatus { volatile LONG sequence{}; DWORD version{2}; ULONGLONG tick{}; char text[512]{}; };
static_assert(sizeof(SharedStatus) == 528,"Control-panel status layout changed.");
SharedStatus* sharedStatus{};
ULONGLONG lastStatusTick{};
std::atomic<bool> stopping{false};
std::atomic<unsigned> callbacks{0};
SRWLOCK renderLock = SRWLOCK_INIT;
std::wstring directory;
cs2::Renderer renderer;
cs2::Game game;
cs2::Settings settings;
cs2::SceneDepth sceneDepth;
cs2::AimActivation aimActivation;
cs2::AimMotion aimMotion;
cs2::MenuController menu;
cs2::MenuInput menuInput;
cs2::MenuPointer menuPointer;
bool configured{};
std::string status{"Waiting for a map."};
std::string aimStatus{"Aim helper disabled."};
std::array<bool,256> keys{};
std::array<bool,256> edges{};
LARGE_INTEGER aimClock{}, clockFrequency{};
std::uintptr_t targetPawn{};
std::size_t targetJoint{};
ULONGLONG lastFrameTick{};
bool drewFrame{};
thread_local bool insidePresent{};

bool callbacksOutsideModule() {
    // The active counter reaches zero before a callback's machine-code epilogue finishes.
    // Inspect thread instruction pointers before releasing the module's executable pages.
    struct Image { std::uintptr_t start{}, end{}; } image;
    const auto base = reinterpret_cast<std::uintptr_t>(self);
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 pe{};
    if (!cs2::read(base,0,dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 ||
        !cs2::read(base,static_cast<std::uint32_t>(dos.e_lfanew),pe) || pe.Signature != IMAGE_NT_SIGNATURE) return false;
    image = {base,base+pe.OptionalHeader.SizeOfImage};
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    bool outside = true;
    THREADENTRY32 thread{}; thread.dwSize = sizeof(thread);
    if (Thread32First(snapshot,&thread)) do {
        if (thread.th32OwnerProcessID != GetCurrentProcessId() || thread.th32ThreadID == GetCurrentThreadId()) continue;
        HANDLE handle = OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_LIMITED_INFORMATION,FALSE,thread.th32ThreadID);
        if (!handle) {
            // A live inaccessible thread cannot be checked; retaining the DLL is preferable.
            if (GetLastError() != ERROR_INVALID_PARAMETER) outside = false;
            continue;
        }
        if (SuspendThread(handle) == DWORD(-1)) { CloseHandle(handle); outside = false; continue; }
        CONTEXT context{}; context.ContextFlags = CONTEXT_CONTROL;
        const bool got = GetThreadContext(handle,&context) != FALSE;
        ResumeThread(handle); CloseHandle(handle);
        if (!got || (context.Rip >= image.start && context.Rip < image.end)) outside = false;
    } while (Thread32Next(snapshot,&thread));
    CloseHandle(snapshot);
    return outside;
}

std::wstring eventName(const wchar_t* kind) {
    return L"Local\\CS2Internal.Olivia."+std::wstring(kind)+L"."+std::to_wstring(GetCurrentProcessId());
}
void log(const std::string& message) {
    FILE* file = _wfopen((directory+L"internal.log").c_str(),L"ab");
    if (!file) return;
    SYSTEMTIME time{}; GetLocalTime(&time);
    std::fprintf(file,"%04u-%02u-%02u %02u:%02u:%02u %s\n",time.wYear,time.wMonth,time.wDay,
        time.wHour,time.wMinute,time.wSecond,message.c_str());
    std::fclose(file);
}
void reload() {
    cs2::Offsets offsets;
    configured = cs2::loadOffsets(directory+L"offsets.ini",offsets,status);
    if (configured) { game.configure(std::move(offsets)); status = "Offsets loaded."; }
    else log(status);
}
bool pressed(int key) {
    return edges[static_cast<std::size_t>(key)];
}
void resetAim();
void menuResult(const cs2::MenuResult& result) {
    if (result.changed) {
        resetAim();
        if (!cs2::saveSettings(directory+L"settings.ini",settings)) status = "Settings could not be saved.";
    }
    if (result.reload) { reload(); resetAim(); }
    if (result.unload) { stopping.store(true); SetEvent(stopEvent); }
}
void input() {
    for (std::size_t key = 1; key < 255; ++key) {
        const bool down = (GetAsyncKeyState(static_cast<int>(key))&0x8000) != 0;
        edges[key] = down && !keys[key]; keys[key] = down;
    }
    bool changed = false;
    if (pressed(VK_END)) { stopping.store(true); SetEvent(stopEvent); return; }
    if (pressed(VK_INSERT)) { menu.toggle(); resetAim(); }
    if (menu.state().binding) {
        for (int key = 1; key < 255; ++key) if (pressed(key)) {
            changed = menu.bind(settings,key);
            if (!menu.state().binding) break;
        }
        menuResult({changed,false,false});
        return;
    }
    if (pressed(VK_F6)) { settings.enabled = !settings.enabled; changed = true; }
    if (pressed(VK_F7)) { settings.teammates = !settings.teammates; changed = true; }
    if (pressed(VK_F8)) { settings.names = !settings.names; changed = true; }
    if (pressed(VK_F9)) reload();
    if (pressed(VK_F10)) { settings.glow = !settings.glow; changed = true; }
    const int virtualKeys[] = {VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,VK_RETURN,VK_TAB,VK_ESCAPE};
    const cs2::MenuKey menuKeys[] = {cs2::MenuKey::Up,cs2::MenuKey::Down,cs2::MenuKey::Left,cs2::MenuKey::Right,
        cs2::MenuKey::Enter,cs2::MenuKey::Tab,cs2::MenuKey::Escape};
    for (std::size_t i = 0; i < std::size(virtualKeys); ++i) if (pressed(virtualKeys[i])) menuResult(menu.key(settings,menuKeys[i]));
    menuResult({changed,false,false});
}
void resetAim() {
    aimActivation.reset(); aimMotion.reset(); aimClock = {}; targetPawn = 0;
}
void publishStatus() {
    const auto now = GetTickCount64();
    if (!sharedStatus || now-lastStatusTick < 200) return;
    lastStatusTick = now;
    const auto text = status+"\n"+aimStatus;
    InterlockedIncrement(&sharedStatus->sequence);
    sharedStatus->version = 2; sharedStatus->tick = now;
    const auto length = std::min(text.size(),sizeof(sharedStatus->text)-1);
    std::memcpy(sharedStatus->text,text.data(),length); sharedStatus->text[length] = '\0';
    MemoryBarrier(); InterlockedIncrement(&sharedStatus->sequence);
}
void assist(std::uintptr_t client, const cs2::Frame& frame, float width, float height, bool foreground, HWND window, ID3D11DeviceContext* context) {
    const auto& a = settings.aim;
    const bool keyDown = a.key > 0 && a.key < 255 && keys[static_cast<std::size_t>(a.key)];
    if (!aimActivation.update(a,keyDown,foreground && !menu.state().visible && frame.localAlive)) {
        aimMotion.reset(); aimClock = {}; targetPawn = 0;
        aimStatus = !a.enabled ? "Aim helper disabled." : !foreground ? "Aim paused / focus CS2." : menu.state().visible ? "Aim paused / close the menu." :
            !frame.localAlive ? "Aim paused / spawn first." :
            "Ready / "+cs2::aimKeyName(a.key)+(a.toggle ? " toggles aim." : " held to aim.");
        if (a.enabled && foreground && !menu.state().visible) renderer.aimGuide(settings,nullptr);
        return;
    }
    auto candidates = cs2::aimCandidates(frame,settings,width,height);
    cs2::AimTarget target;
    bool found = false;
    if (candidates.empty()) aimStatus = a.parts ? "No target inside aim radius." : "Enable at least one body part.";
    else if (a.wallCheck && !sceneDepth.snapshot(context,frame.matrix)) aimStatus = "Scene depth unavailable / aim blocked.";
    else {
        found = cs2::chooseAimTarget(candidates,a.wallCheck,[](const cs2::AimTarget& candidate) { return sceneDepth.visible(candidate); },target);
        aimStatus = found ? "Assisting / "+cs2::aimKeyName(a.key) : "Cover blocks selected body parts.";
    }
    renderer.aimGuide(settings,found ? &target : nullptr);
    LARGE_INTEGER now{}; QueryPerformanceCounter(&now);
    const double seconds = aimClock.QuadPart && clockFrequency.QuadPart > 0 ?
        static_cast<double>(now.QuadPart-aimClock.QuadPart)/static_cast<double>(clockFrequency.QuadPart) : 1.0/120.0;
    aimClock = now;
    if (!found) { aimMotion.reset(); targetPawn = 0; return; }
    if (targetPawn != target.pawn || targetJoint != target.joint) aimMotion.reset();
    targetPawn = target.pawn; targetJoint = target.joint;
    if (!game.assist(client,frame,target,aimMotion,width,height,a.smoothing,seconds,window,aimStatus)) resetAim();
    else aimStatus = "Mouse input / "+cs2::aimKeyName(a.key);
}
void render(IDXGISwapChain* chain, UINT flags) {
    if (stopping.load() || (flags&DXGI_PRESENT_TEST)) return;
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(chain->GetDesc(&desc)) || !desc.OutputWindow || !IsWindowVisible(desc.OutputWindow)) return;
    DWORD pid{};
    GetWindowThreadProcessId(desc.OutputWindow,&pid);
    if (pid != GetCurrentProcessId() || !TryAcquireSRWLockExclusive(&renderLock)) return;
    struct Unlock { ~Unlock() { ReleaseSRWLockExclusive(&renderLock); } } unlock;
    struct FinishDepth { ~FinishDepth() { sceneDepth.finish(); } } finishDepth;
    const auto frameTick = GetTickCount64();
    if (lastFrameTick && frameTick-lastFrameTick > 250) { resetAim(); keys.fill(true); menu.suspend(); }
    lastFrameTick = frameTick;
    if (settingsEvent && WaitForSingleObject(settingsEvent,0) == WAIT_OBJECT_0) {
        settings = cs2::loadSettings(directory+L"settings.ini"); resetAim();
    }
    if (reloadEvent && WaitForSingleObject(reloadEvent,0) == WAIT_OBJECT_0) { reload(); resetAim(); }
    if (menuEvent && WaitForSingleObject(menuEvent,0) == WAIT_OBJECT_0) { menu.open(); resetAim(); }
    // Backbuffer drawing cannot leak over another application; only hotkeys need foreground focus.
    const bool foreground = GetAncestor(GetForegroundWindow(),GA_ROOT) == GetAncestor(desc.OutputWindow,GA_ROOT);
    if (foreground) input();
    else { keys.fill(true); edges.fill(false); menu.suspend(); resetAim(); }
    if (stopping.load() || !renderer.initialize(chain)) return;
    ID3D11Texture2D* backBuffer{};
    if (FAILED(chain->GetBuffer(0,__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&backBuffer)))) return;
    D3D11_TEXTURE2D_DESC buffer{};
    backBuffer->GetDesc(&buffer); backBuffer->Release();
    if (buffer.Width < 320 || buffer.Height < 200 || buffer.Width > 32768 || buffer.Height > 32768) return;
    if (menuInput.attach(desc.OutputWindow)) menuInput.capture(foreground && menu.state().visible);
    if (menuInput.failed()) {
        menu.visible(false); menuInput.capture(false);
        status = "Menu input could not be released / see internal.log.";
    }
    menuPointer = menuInput.snapshot(static_cast<float>(buffer.Width),static_cast<float>(buffer.Height));
    menuResult(menu.pointer(settings,cs2::MenuLayout::fit(static_cast<float>(buffer.Width),static_cast<float>(buffer.Height)),menuPointer));
    if (!menu.state().visible || stopping.load()) menuInput.capture(false);
    if (stopping.load()) return;
    ID3D11Device* device{};
    ID3D11DeviceContext* context{};
    if (FAILED(chain->GetDevice(__uuidof(ID3D11Device),reinterpret_cast<void**>(&device)))) return;
    device->GetImmediateContext(&context);
    sceneDepth.expect(device,buffer.Width,buffer.Height);
    cs2::release(device);
    struct ReleaseContext { ID3D11DeviceContext*& value; ~ReleaseContext() { cs2::release(value); } } releaseContext{context};
    renderer.begin(static_cast<float>(buffer.Width),static_cast<float>(buffer.Height));
    if (configured && (settings.enabled || settings.aim.enabled)) {
        cs2::Frame frame;
        const auto client = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"client.dll"));
        if (client && game.capture(client,frame,status) && game.refreshCamera(client,frame)) {
            renderer.frame(frame,settings);
            assist(client,frame,static_cast<float>(buffer.Width),static_cast<float>(buffer.Height),foreground,desc.OutputWindow,context);
        } else { resetAim(); aimStatus = "Game data unavailable / aim paused."; }
    } else if (configured) { status = "ESP paused / F6 resumes."; resetAim(); aimStatus = "Aim helper disabled."; }
    else { resetAim(); aimStatus = "Offsets unavailable / aim paused."; }
    publishStatus();
    if (menu.state().visible) renderer.menu(settings,menu.state(),status,aimStatus,menuPointer);
    else renderer.text(12,10,"Matictf / Insert menu / End unload",{0.8f,0.8f,0.8f,1});
    if (settings.aim.enabled && !menu.state().visible) renderer.text(12,32,aimStatus,{0.7f,0.85f,0.9f,1});
    if (!renderer.flush(chain)) status = "Direct3D drawing failed.";
    else if (!drewFrame) {
        drewFrame = true;
        log("First internal frame drawn.");
        if (frameEvent) SetEvent(frameEvent);
    }
}
struct Callback {
    Callback() { callbacks.fetch_add(1); }
    // Nothing calls out of this module after decrementing: the IP check can then
    // distinguish the remaining epilogue from a thread that has fully returned.
    ~Callback() { callbacks.fetch_sub(1); }
};
bool hasColourTarget(UINT count, ID3D11RenderTargetView* const* targets) {
    if (!targets || count > D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT) return false;
    for (UINT i = 0; i < count; ++i) if (targets[i]) return true;
    return false;
}
void STDMETHODCALLTYPE onSetTargets(ID3D11DeviceContext* context, UINT count, ID3D11RenderTargetView* const* targets, ID3D11DepthStencilView* depth) {
    Callback active;
    if (!stopping.load() && !insidePresent && hasColourTarget(count,targets)) sceneDepth.observe(context,depth);
    originalSetTargets(context,count,targets,depth);
}
void STDMETHODCALLTYPE onSetTargetsAndUavs(ID3D11DeviceContext* context, UINT count, ID3D11RenderTargetView* const* targets,
    ID3D11DepthStencilView* depth, UINT start, UINT uavCount, ID3D11UnorderedAccessView* const* uavs, const UINT* initial) {
    Callback active;
    if (!stopping.load() && !insidePresent && hasColourTarget(count,targets)) sceneDepth.observe(context,depth);
    originalSetTargetsAndUavs(context,count,targets,depth,start,uavCount,uavs,initial);
}
void STDMETHODCALLTYPE onDeferredTargets(ID3D11DeviceContext* context, UINT count, ID3D11RenderTargetView* const* targets, ID3D11DepthStencilView* depth) {
    Callback active;
    if (!stopping.load() && !insidePresent && hasColourTarget(count,targets)) sceneDepth.observe(context,depth);
    originalDeferredTargets(context,count,targets,depth);
}
void STDMETHODCALLTYPE onDeferredTargetsAndUavs(ID3D11DeviceContext* context, UINT count, ID3D11RenderTargetView* const* targets,
    ID3D11DepthStencilView* depth, UINT start, UINT uavCount, ID3D11UnorderedAccessView* const* uavs, const UINT* initial) {
    Callback active;
    if (!stopping.load() && !insidePresent && hasColourTarget(count,targets)) sceneDepth.observe(context,depth);
    originalDeferredTargetsAndUavs(context,count,targets,depth,start,uavCount,uavs,initial);
}
HRESULT STDMETHODCALLTYPE onPresent(IDXGISwapChain* chain, UINT interval, UINT flags) {
    Callback active;
    const bool nested = insidePresent;
    if (!nested) {
        insidePresent = true;
        try { render(chain,flags); }
        catch (const std::exception& ex) { log(ex.what()); stopping.store(true); SetEvent(stopEvent); }
    }
    const HRESULT result = originalPresent(chain,interval,flags);
    if (!nested) insidePresent = false;
    return result;
}
HRESULT STDMETHODCALLTYPE onPresent1(IDXGISwapChain1* chain, UINT interval, UINT flags, const DXGI_PRESENT_PARAMETERS* parameters) {
    Callback active;
    const bool nested = insidePresent;
    if (!nested) {
        insidePresent = true;
        try { render(chain,flags); }
        catch (const std::exception& ex) { log(ex.what()); stopping.store(true); SetEvent(stopEvent); }
    }
    const HRESULT result = originalPresent1(chain,interval,flags,parameters);
    if (!nested) insidePresent = false;
    return result;
}
bool targets() {
    const wchar_t* className = L"CS2Internal.D3DProbe";
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = self; wc.lpszClassName = className;
    const ATOM atom = RegisterClassExW(&wc);
    if (!atom) return false;
    HWND window = CreateWindowExW(0,className,L"",WS_OVERLAPPEDWINDOW,0,0,64,64,nullptr,nullptr,self,nullptr);
    if (!window) { UnregisterClassW(className,self); return false; }
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 1; desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; desc.OutputWindow = window;
    desc.SampleDesc.Count = 1; desc.Windowed = TRUE; desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGISwapChain* chain{};
    ID3D11Device* device{};
    ID3D11DeviceContext* context{};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&desc,&chain,&device,nullptr,&context);
    if (FAILED(hr)) hr = D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&desc,&chain,&device,nullptr,&context);
    if (SUCCEEDED(hr)) {
        auto** contextTable = *reinterpret_cast<void***>(context);
        setTargetsAddress = contextTable[33]; setTargetsAndUavsAddress = contextTable[34];
        ID3D11DeviceContext* deferred{};
        if (SUCCEEDED(device->CreateDeferredContext(0,&deferred))) {
            auto** deferredTable = *reinterpret_cast<void***>(deferred);
            deferredTargetsAddress = deferredTable[33]; deferredTargetsAndUavsAddress = deferredTable[34];
            deferred->Release();
        }
        auto** table = *reinterpret_cast<void***>(chain);
        presentAddress = table[8];
        IDXGISwapChain1* modern{};
        if (SUCCEEDED(chain->QueryInterface(__uuidof(IDXGISwapChain1),reinterpret_cast<void**>(&modern)))) {
            present1Address = (*reinterpret_cast<void***>(modern))[22];
            modern->Release();
        }
    }
    cs2::release(context); cs2::release(device); cs2::release(chain);
    DestroyWindow(window); UnregisterClassW(className,self);
    return SUCCEEDED(hr) && presentAddress && setTargetsAddress && setTargetsAndUavsAddress;
}
DWORD WINAPI worker(void*) {
    std::array<wchar_t,32768> modulePath{};
    const auto length = GetModuleFileNameW(self,modulePath.data(),static_cast<DWORD>(modulePath.size()));
    directory = std::wstring(modulePath.data(),length);
    directory.resize(directory.find_last_of(L"\\/")+1);
    stopEvent = CreateEventW(nullptr,TRUE,FALSE,eventName(L"Stop").c_str());
    HANDLE ready = CreateEventW(nullptr,TRUE,FALSE,eventName(L"Ready").c_str());
    HANDLE failed = CreateEventW(nullptr,TRUE,FALSE,eventName(L"Failed").c_str());
    frameEvent = CreateEventW(nullptr,TRUE,FALSE,eventName(L"Frame").c_str());
    settingsEvent = CreateEventW(nullptr,FALSE,FALSE,eventName(L"Settings").c_str());
    reloadEvent = CreateEventW(nullptr,FALSE,FALSE,eventName(L"Reload").c_str());
    menuEvent = CreateEventW(nullptr,FALSE,FALSE,eventName(L"Menu").c_str());
    statusMapping = CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(SharedStatus),eventName(L"Status").c_str());
    if (statusMapping) {
        sharedStatus = static_cast<SharedStatus*>(MapViewOfFile(statusMapping,FILE_MAP_WRITE,0,0,sizeof(SharedStatus)));
        if (sharedStatus) { std::memset(sharedStatus,0,sizeof(SharedStatus)); sharedStatus->version = 2; }
    }
    bool initialized = false, hooked = false;
    QueryPerformanceFrequency(&clockFrequency);
    keys.fill(true);
    if (stopEvent && ready && failed && frameEvent && settingsEvent && reloadEvent && menuEvent) {
        ResetEvent(stopEvent); ResetEvent(ready); ResetEvent(failed);
        ResetEvent(frameEvent);
        try {
            settings = cs2::loadSettings(directory+L"settings.ini");
            reload();
            if (configured && targets() && MH_Initialize() == MH_OK) {
                initialized = true;
                if (menuInput.installSdl() && MH_CreateHook(presentAddress,reinterpret_cast<void*>(&onPresent),reinterpret_cast<void**>(&originalPresent)) == MH_OK) {
                    bool second = true;
                    if (present1Address && present1Address != presentAddress)
                        second = MH_CreateHook(present1Address,reinterpret_cast<void*>(&onPresent1),reinterpret_cast<void**>(&originalPresent1)) == MH_OK;
                    bool depth = second &&
                        MH_CreateHook(setTargetsAddress,reinterpret_cast<void*>(&onSetTargets),reinterpret_cast<void**>(&originalSetTargets)) == MH_OK &&
                        MH_CreateHook(setTargetsAndUavsAddress,reinterpret_cast<void*>(&onSetTargetsAndUavs),reinterpret_cast<void**>(&originalSetTargetsAndUavs)) == MH_OK;
                    if (depth && deferredTargetsAddress && deferredTargetsAddress != setTargetsAddress)
                        depth = MH_CreateHook(deferredTargetsAddress,reinterpret_cast<void*>(&onDeferredTargets),reinterpret_cast<void**>(&originalDeferredTargets)) == MH_OK;
                    if (depth && deferredTargetsAndUavsAddress && deferredTargetsAndUavsAddress != setTargetsAndUavsAddress)
                        depth = MH_CreateHook(deferredTargetsAndUavsAddress,reinterpret_cast<void*>(&onDeferredTargetsAndUavs),reinterpret_cast<void**>(&originalDeferredTargetsAndUavs)) == MH_OK;
                    hooked = depth && MH_EnableHook(MH_ALL_HOOKS) == MH_OK;
                }
            }
        } catch (const std::exception& ex) { log(ex.what()); }
    }
    if (hooked) {
        log("Internal D3D11 hooks ready. End unloads.");
        SetEvent(ready);
        WaitForSingleObject(stopEvent,INFINITE);
    } else {
        log("Internal startup failed. Check offsets and the Direct3D 11 renderer.");
        if (failed) SetEvent(failed);
    }
    stopping.store(true);
    menuInput.capture(false);
    if (initialized && MH_DisableHook(MH_ALL_HOOKS) != MH_OK) {
        log("Hook disable failed. Module retained to avoid dangling callbacks; restart CS2 to release it.");
        return 1;
    }
    while (callbacks.load() != 0) Sleep(5);
    if (!menuInput.detach()) { log("Window input was subclassed again. Module retained with input disabled; restart CS2 to release it."); return 1; }
    while (menuInput.callbacks() != 0) Sleep(5);
    bool clear = false;
    for (int attempt = 0; attempt < 20; ++attempt) {
        if (callbacksOutsideModule()) { clear = true; break; }
        Sleep(5);
    }
    if (!clear) {
        log("Unload could not verify idle callback epilogues. Module retained with hooks disabled; restart CS2 to release it.");
        return 1;
    }
    AcquireSRWLockExclusive(&renderLock);
    resetAim(); sceneDepth.reset();
    renderer.reset();
    ReleaseSRWLockExclusive(&renderLock);
    if (initialized) { MH_RemoveHook(MH_ALL_HOOKS); MH_Uninitialize(); }
    log("Internal detached.");
    if (sharedStatus) UnmapViewOfFile(sharedStatus);
    sharedStatus = nullptr;
    for (HANDLE handle : {ready,failed,stopEvent,frameEvent,settingsEvent,reloadEvent,menuEvent,statusMapping}) if (handle) CloseHandle(handle);
    FreeLibraryAndExitThread(self,0);
}
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        self = module;
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr,0,worker,nullptr,0,nullptr);
        if (!thread) return FALSE;
        CloseHandle(thread);
    }
    return TRUE;
}
