// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "Game.h"
#include "Renderer.h"
#include "Aim.h"
#include "SceneDepth.h"
#include "Visibility.h"
#include "MenuInput.h"
#include "StreamerOverlay.h"
#include "MinHook.h"
#include <dxgi1_2.h>
#include <d3d11_1.h>
#include <atomic>
#include <exception>
#include <tlhelp32.h>

namespace {
using Present = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT);
using Present1 = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain1*,UINT,UINT,const DXGI_PRESENT_PARAMETERS*);
using SetTargets = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,ID3D11RenderTargetView* const*,ID3D11DepthStencilView*);
using SetTargetsAndUavs = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,ID3D11RenderTargetView* const*,ID3D11DepthStencilView*,UINT,UINT,ID3D11UnorderedAccessView* const*,const UINT*);
using ClearDepth = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11DepthStencilView*,UINT,FLOAT,UINT8);
using ClearView = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext1*,ID3D11View*,const FLOAT*,const D3D11_RECT*,UINT);
Present originalPresent{};
Present1 originalPresent1{};
SetTargets originalSetTargets{};
SetTargetsAndUavs originalSetTargetsAndUavs{};
SetTargets originalDeferredTargets{};
SetTargetsAndUavs originalDeferredTargetsAndUavs{};
ClearDepth originalClearDepth{}, originalDeferredClearDepth{};
ClearView originalClearView{}, originalDeferredClearView{};
struct DrawHooks {
    using Indexed = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT,INT);
    using Plain = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT);
    using IndexedInstances = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT,UINT,INT,UINT);
    using Instances = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT,UINT,UINT);
    using Auto = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*);
    using Indirect = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Buffer*,UINT);
    using Viewports = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,const D3D11_VIEWPORT*);
    using DepthState = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11DepthStencilState*,UINT);
    std::array<void*,9> addresses{};
    Indexed indexed{}; Plain plain{}; IndexedInstances indexedInstances{}; Instances instances{};
    Auto automatic{}; Indirect indexedIndirect{}, indirect{};
    Viewports viewports{}; DepthState depthState{};
} immediateDraw, deferredDraw;
void* presentAddress{};
void* present1Address{};
void* setTargetsAddress{};
void* setTargetsAndUavsAddress{};
void* deferredTargetsAddress{};
void* deferredTargetsAndUavsAddress{};
void* clearDepthAddress{};
void* deferredClearDepthAddress{};
void* clearViewAddress{};
void* deferredClearViewAddress{};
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
cs2::StreamerOverlay streamerOverlay;
cs2::Game game;
cs2::Settings settings;
cs2::SceneDepth sceneDepth;
std::uintptr_t smokeModule{};
cs2::SmokeDensityQuery smokeQuery{};
cs2::AimActivation aimActivation;
cs2::AimMotion aimMotion;
cs2::MenuController menu;
cs2::MenuInput menuInput;
cs2::MenuPointer menuPointer;
bool configured{};
std::string status{"Waiting for a map."};
std::string aimStatus{"Aim helper disabled."};
std::string lastDepthStatus;
ULONGLONG lastDepthLogTick{};
ULONGLONG lastAimDepthLogTick{};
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
    smokeModule = 0; smokeQuery = nullptr;
    cs2::Offsets offsets;
    configured = cs2::loadOffsets(directory+L"offsets.ini",offsets,status);
    if (configured) { game.configure(std::move(offsets)); status = "Offsets loaded."; }
    else log(status);
}
bool pressed(int key) {
    return edges[static_cast<std::size_t>(key)];
}
void clearAimMotion();
void pauseAim();
void menuResult(const cs2::MenuResult& result) {
    if (result.changed) {
        clearAimMotion();
        if (!cs2::saveSettings(directory+L"settings.ini",settings)) status = "Settings could not be saved.";
    }
    if (result.reload) { reload(); clearAimMotion(); }
    if (result.unload) { stopping.store(true); SetEvent(stopEvent); }
}
void input() {
    for (std::size_t key = 1; key < 255; ++key) {
        const bool down = (GetAsyncKeyState(static_cast<int>(key))&0x8000) != 0;
        edges[key] = down && !keys[key]; keys[key] = down;
    }
    bool changed = false;
    if (pressed(VK_END)) { stopping.store(true); SetEvent(stopEvent); return; }
    if (pressed(VK_INSERT)) { menu.toggle(); pauseAim(); }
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
void clearAimMotion() {
    aimMotion.reset(); aimClock = {}; targetPawn = 0; targetJoint = 0;
}
void pauseAim() {
    aimActivation.suspend(); clearAimMotion();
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
void assist(std::uintptr_t client, const cs2::Frame& frame, const cs2::VisibilityEffects& effects,
    float width, float height, bool foreground, HWND window, bool active, cs2::Renderer& guideRenderer) {
    const auto& a = settings.aim;
    if (!active || !frame.localAlive) {
        clearAimMotion();
        aimStatus = !a.enabled ? "Aim helper disabled." : !foreground ? "Aim paused / focus CS2." : menu.state().visible ? "Aim paused / close the menu." :
            !frame.localAlive ? "Aim paused / spawn first." :
            "Ready / "+cs2::aimKeyName(a.key)+(a.toggle ? " toggles aim." : " held to aim.");
        if (a.enabled && foreground && !menu.state().visible) guideRenderer.aimGuide(settings,nullptr);
        return;
    }
    if (effects.flash() != cs2::FlashState::Clear || !effects.available()) {
        clearAimMotion();
        aimStatus = effects.flash() == cs2::FlashState::Blinded ? "Aim paused / fully flashed." :
            effects.flash() == cs2::FlashState::Unknown ? "Flash data unavailable / aim paused." : "Smoke visibility unavailable / aim paused.";
        guideRenderer.aimGuide(settings,nullptr);
        return;
    }
    auto candidates = cs2::aimTrackingCandidates(frame,settings,width,height);
    cs2::AimTarget target;
    bool found = false;
    cs2::AimTracking tracking = cs2::AimTracking::None;
    if (candidates.empty()) aimStatus = a.parts ? "No target inside aim radius." : "Enable at least one body part.";
    else {
        tracking = cs2::chooseTrackingTarget(candidates,a.wallCheck,sceneDepth.available(),[&](cs2::AimTarget& candidate) {
            cs2::AimTarget exposed;
            if (!sceneDepth.findTrackable(candidate,exposed,&effects) || exposed.score > static_cast<float>(a.fov*a.fov)) return false;
            candidate = exposed; return true;
        },target,[&](const cs2::AimTarget& candidate) { return effects.clear(candidate.world); });
        found = tracking != cs2::AimTracking::None;
        if (!found) aimStatus = a.wallCheck ? (!sceneDepth.available() ? sceneDepth.status()+" / aim paused." :
            "No exposed enemy part inside aim radius / cover or smoke.") : "Selected body parts obscured by smoke / aim paused.";
        if (!found && a.wallCheck && sceneDepth.available()) {
            const auto tick = GetTickCount64();
            if (!lastAimDepthLogTick || tick-lastAimDepthLogTick >= 2000) {
                lastAimDepthLogTick = tick; log(sceneDepth.describe(candidates.front()));
            }
        }
    }
    guideRenderer.aimGuide(settings,found ? &target : nullptr);
    if (!found) {
        clearAimMotion();
        return;
    }
    LARGE_INTEGER now{}; QueryPerformanceCounter(&now);
    const double seconds = aimClock.QuadPart && clockFrequency.QuadPart > 0 ?
        static_cast<double>(now.QuadPart-aimClock.QuadPart)/static_cast<double>(clockFrequency.QuadPart) : 1.0/120.0;
    aimClock = now;
    if (targetPawn != target.pawn || targetJoint != target.joint) aimMotion.reset();
    targetPawn = target.pawn; targetJoint = target.joint;
    if (!game.assist(client,frame,target,aimMotion,width,height,a.smoothing,seconds,window,aimStatus,&SendInput,&effects)) clearAimMotion();
    else {
        const char* mode = tracking == cs2::AimTracking::Visible ?
            (target.preferred ? "Tracking visible selected part" : "Tracking exposed body part") : "Tracking selected part";
        aimStatus = std::string(mode)+" / "+cs2::aimKeyName(a.key);
    }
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
    if (lastFrameTick && frameTick-lastFrameTick > 250) { pauseAim(); keys.fill(true); menu.suspend(); }
    lastFrameTick = frameTick;
    if (settingsEvent && WaitForSingleObject(settingsEvent,0) == WAIT_OBJECT_0) {
        settings = cs2::loadSettings(directory+L"settings.ini"); clearAimMotion();
    }
    if (reloadEvent && WaitForSingleObject(reloadEvent,0) == WAIT_OBJECT_0) { reload(); clearAimMotion(); }
    if (menuEvent && WaitForSingleObject(menuEvent,0) == WAIT_OBJECT_0) { menu.open(); pauseAim(); }
    // Hotkeys and the separate composition window follow the game foreground state.
    const bool foreground = GetAncestor(GetForegroundWindow(),GA_ROOT) == GetAncestor(desc.OutputWindow,GA_ROOT);
    if (foreground) input();
    else { keys.fill(true); edges.fill(false); menu.suspend(); pauseAim(); }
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
    // Poll activation even without usable game data, so the key can always turn a latch off.
    const auto& aim = settings.aim;
    const bool aimDown = aim.key > 0 && aim.key < 255 && keys[static_cast<std::size_t>(aim.key)];
    const bool aimActive = aimActivation.update(aim,aimDown,foreground && !menu.state().visible);
    if (!menu.state().visible || stopping.load()) menuInput.capture(false);
    if (stopping.load()) return;
    const bool streamerActive = settings.streamerMode &&
        streamerOverlay.begin(chain,desc.OutputWindow,buffer.Width,buffer.Height,foreground);
    if (!settings.streamerMode) streamerOverlay.reset();
    ID3D11Device* device{};
    ID3D11DeviceContext* context{};
    if (FAILED(chain->GetDevice(__uuidof(ID3D11Device),reinterpret_cast<void**>(&device)))) return;
    device->GetImmediateContext(&context);
    sceneDepth.expect(device,buffer.Width,buffer.Height);
    cs2::release(device);
    struct ReleaseContext { ID3D11DeviceContext*& value; ~ReleaseContext() { cs2::release(value); } } releaseContext{context};
    renderer.begin(static_cast<float>(buffer.Width),static_cast<float>(buffer.Height));
    cs2::Renderer& visualRenderer = streamerActive ? streamerOverlay.renderer() : renderer;
    if (configured && (settings.enabled || settings.aim.enabled)) {
        cs2::Frame frame;
        const auto client = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"client.dll"));
        if (client && game.capture(client,frame,status) && game.refreshCamera(client,frame)) {
            if (smokeModule != client) {
                smokeModule = client; smokeQuery = cs2::resolveSmokeQuery(client);
                log(smokeQuery ? "Smoke visibility query resolved." : "Smoke visibility query unavailable / aim paused.");
            }
            const cs2::VisibilityEffects effects(frame,smokeQuery);
            if (settings.enabled ||
                (settings.aim.enabled && settings.aim.wallCheck)) {
                sceneDepth.snapshot(context,frame.matrix);
                const auto depthTick = GetTickCount64();
                if (sceneDepth.status() != lastDepthStatus && (!lastDepthLogTick || depthTick-lastDepthLogTick >= 1000)) {
                    lastDepthLogTick = depthTick; lastDepthStatus = sceneDepth.status(); log(lastDepthStatus);
                }
            }
            if (settings.enabled) sceneDepth.classify(frame,settings,&effects);
            visualRenderer.frame(frame,settings);
            assist(client,frame,effects,static_cast<float>(buffer.Width),static_cast<float>(buffer.Height),foreground,
                desc.OutputWindow,aimActive,visualRenderer);
        } else { clearAimMotion(); aimStatus = "Game data unavailable / aim paused."; }
    } else if (configured) { status = "ESP paused / F6 resumes."; clearAimMotion(); aimStatus = "Aim helper disabled."; }
    else { clearAimMotion(); aimStatus = "Offsets unavailable / aim paused."; }
    if (settings.aim.enabled && settings.aim.toggle)
        aimStatus = std::string(aimActivation.latched() ? "Toggle ON / " : "Toggle OFF / ")+aimStatus;
    if (!menu.state().visible) {
        visualRenderer.text(12,10,"Matictf / Insert menu / End unload",{0.8f,0.8f,0.8f,1});
        if (settings.aim.enabled) visualRenderer.text(12,32,aimStatus,{0.7f,0.85f,0.9f,1});
    }
    bool streamerPresented = streamerActive;
    if (streamerActive && !streamerOverlay.present()) {
        // Both renderers use the game device, so a failed excluded pass can retain local visuals.
        if (!streamerOverlay.renderer().empty()) streamerOverlay.renderer().flush(chain);
        streamerPresented = false;
    }
    const bool streamerFailed = settings.streamerMode && !streamerPresented;
    const std::string streamerStatus = !settings.streamerMode ? "Off" : streamerPresented ? "Active / Windows capture exclusion" :
        "Inactive / "+streamerOverlay.error();
    if (streamerFailed) status = "Streamer Mode INACTIVE / visuals may be recorded. "+streamerOverlay.error();
    publishStatus();
    if (menu.state().visible) renderer.menu(settings,menu.state(),status,aimStatus,menuPointer,streamerStatus);
    if (streamerFailed && !menu.state().visible)
        renderer.text(12,54,"Streamer Mode INACTIVE / visuals may be recorded / "+streamerOverlay.error(),{1,0.3f,0.25f,1});
    if (!renderer.empty() && !renderer.flush(chain)) status = "Direct3D drawing failed.";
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
template<bool Deferred> DrawHooks& drawHooks() { return Deferred ? deferredDraw : immediateDraw; }
template<bool Deferred> void STDMETHODCALLTYPE onDrawIndexed(ID3D11DeviceContext* context, UINT count, UINT start, INT base) {
    Callback active;
    if (count && !stopping.load() && !insidePresent) sceneDepth.draw(context);
    drawHooks<Deferred>().indexed(context,count,start,base);
}
template<bool Deferred> void STDMETHODCALLTYPE onDraw(ID3D11DeviceContext* context, UINT count, UINT start) {
    Callback active;
    if (count && !stopping.load() && !insidePresent) sceneDepth.draw(context);
    drawHooks<Deferred>().plain(context,count,start);
}
template<bool Deferred> void STDMETHODCALLTYPE onDrawIndexedInstances(ID3D11DeviceContext* context, UINT indices, UINT instances,
    UINT start, INT base, UINT first) {
    Callback active;
    if (indices && instances && !stopping.load() && !insidePresent) sceneDepth.draw(context);
    drawHooks<Deferred>().indexedInstances(context,indices,instances,start,base,first);
}
template<bool Deferred> void STDMETHODCALLTYPE onDrawInstances(ID3D11DeviceContext* context, UINT vertices, UINT instances,
    UINT start, UINT first) {
    Callback active;
    if (vertices && instances && !stopping.load() && !insidePresent) sceneDepth.draw(context);
    drawHooks<Deferred>().instances(context,vertices,instances,start,first);
}
template<bool Deferred> void STDMETHODCALLTYPE onDrawAuto(ID3D11DeviceContext* context) {
    Callback active;
    if (!stopping.load() && !insidePresent) sceneDepth.draw(context);
    drawHooks<Deferred>().automatic(context);
}
template<bool Deferred, bool Indexed> void STDMETHODCALLTYPE onDrawIndirect(ID3D11DeviceContext* context, ID3D11Buffer* arguments, UINT offset) {
    Callback active;
    if (arguments && !stopping.load() && !insidePresent) sceneDepth.draw(context);
    const auto original = Indexed ? drawHooks<Deferred>().indexedIndirect : drawHooks<Deferred>().indirect;
    original(context,arguments,offset);
}
template<bool Deferred> void STDMETHODCALLTYPE onViewports(ID3D11DeviceContext* context, UINT count, const D3D11_VIEWPORT* values) {
    Callback active;
    if (!stopping.load() && !insidePresent) sceneDepth.viewport(context,count,values);
    drawHooks<Deferred>().viewports(context,count,values);
}
template<bool Deferred> void STDMETHODCALLTYPE onDepthState(ID3D11DeviceContext* context, ID3D11DepthStencilState* state, UINT reference) {
    Callback active;
    if (!stopping.load() && !insidePresent) sceneDepth.depthState(context,state);
    drawHooks<Deferred>().depthState(context,state,reference);
}
template<bool Deferred> bool installDrawHooks() {
    auto& hooks = drawHooks<Deferred>();
    const std::array<void*,9> callbacks{{reinterpret_cast<void*>(&onDrawIndexed<Deferred>),reinterpret_cast<void*>(&onDraw<Deferred>),
        reinterpret_cast<void*>(&onDrawIndexedInstances<Deferred>),reinterpret_cast<void*>(&onDrawInstances<Deferred>),
        reinterpret_cast<void*>(&onDrawAuto<Deferred>),reinterpret_cast<void*>(&onDrawIndirect<Deferred,true>),
        reinterpret_cast<void*>(&onDrawIndirect<Deferred,false>),reinterpret_cast<void*>(&onViewports<Deferred>),
        reinterpret_cast<void*>(&onDepthState<Deferred>)}};
    const std::array<void**,9> originals{{reinterpret_cast<void**>(&hooks.indexed),reinterpret_cast<void**>(&hooks.plain),
        reinterpret_cast<void**>(&hooks.indexedInstances),reinterpret_cast<void**>(&hooks.instances),
        reinterpret_cast<void**>(&hooks.automatic),reinterpret_cast<void**>(&hooks.indexedIndirect),reinterpret_cast<void**>(&hooks.indirect),
        reinterpret_cast<void**>(&hooks.viewports),reinterpret_cast<void**>(&hooks.depthState)}};
    for (std::size_t i = 0; i < callbacks.size(); ++i) {
        if (Deferred && (!hooks.addresses[i] || hooks.addresses[i] == immediateDraw.addresses[i])) continue;
        if (!hooks.addresses[i] || MH_CreateHook(hooks.addresses[i],callbacks[i],originals[i]) != MH_OK) return false;
    }
    return true;
}
bool hasColourTarget(UINT count, ID3D11RenderTargetView* const* targets) {
    if (!targets || count > D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT) return false;
    for (UINT i = 0; i < count; ++i) if (targets[i]) return true;
    return false;
}
void STDMETHODCALLTYPE onSetTargets(ID3D11DeviceContext* context, UINT count, ID3D11RenderTargetView* const* targets, ID3D11DepthStencilView* depth) {
    Callback active;
    if (!stopping.load() && !insidePresent) sceneDepth.observe(context,depth,hasColourTarget(count,targets));
    originalSetTargets(context,count,targets,depth);
}
void STDMETHODCALLTYPE onSetTargetsAndUavs(ID3D11DeviceContext* context, UINT count, ID3D11RenderTargetView* const* targets,
    ID3D11DepthStencilView* depth, UINT start, UINT uavCount, ID3D11UnorderedAccessView* const* uavs, const UINT* initial) {
    Callback active;
    if (!stopping.load() && !insidePresent) sceneDepth.observe(context,depth,hasColourTarget(count,targets));
    originalSetTargetsAndUavs(context,count,targets,depth,start,uavCount,uavs,initial);
}
void STDMETHODCALLTYPE onDeferredTargets(ID3D11DeviceContext* context, UINT count, ID3D11RenderTargetView* const* targets, ID3D11DepthStencilView* depth) {
    Callback active;
    if (!stopping.load() && !insidePresent) sceneDepth.observe(context,depth,hasColourTarget(count,targets));
    originalDeferredTargets(context,count,targets,depth);
}
void STDMETHODCALLTYPE onDeferredTargetsAndUavs(ID3D11DeviceContext* context, UINT count, ID3D11RenderTargetView* const* targets,
    ID3D11DepthStencilView* depth, UINT start, UINT uavCount, ID3D11UnorderedAccessView* const* uavs, const UINT* initial) {
    Callback active;
    if (!stopping.load() && !insidePresent) sceneDepth.observe(context,depth,hasColourTarget(count,targets));
    originalDeferredTargetsAndUavs(context,count,targets,depth,start,uavCount,uavs,initial);
}
void STDMETHODCALLTYPE onClearDepth(ID3D11DeviceContext* context, ID3D11DepthStencilView* view, UINT flags, FLOAT depth, UINT8 stencil) {
    Callback active;
    if (!stopping.load() && !insidePresent) sceneDepth.cleared(view,flags,depth,context);
    originalClearDepth(context,view,flags,depth,stencil);
}
void STDMETHODCALLTYPE onDeferredClearDepth(ID3D11DeviceContext* context, ID3D11DepthStencilView* view, UINT flags, FLOAT depth, UINT8 stencil) {
    Callback active;
    if (!stopping.load() && !insidePresent) sceneDepth.cleared(view,flags,depth,context);
    originalDeferredClearDepth(context,view,flags,depth,stencil);
}
void recordClearView(ID3D11DeviceContext* context, ID3D11View* view, const FLOAT* color, const D3D11_RECT* rectangles, UINT count) {
    if (!view || !color) return;
    ID3D11DepthStencilView* depth{};
    if (FAILED(view->QueryInterface(__uuidof(ID3D11DepthStencilView),reinterpret_cast<void**>(&depth)))) return;
    bool full = !rectangles || !count;
    if (!full && count == 1) {
        ID3D11Resource* resource{}; depth->GetResource(&resource);
        ID3D11Texture2D* texture{};
        if (resource && SUCCEEDED(resource->QueryInterface(__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&texture)))) {
            D3D11_TEXTURE2D_DESC desc{}; texture->GetDesc(&desc);
            full = rectangles[0].left <= 0 && rectangles[0].top <= 0 &&
                rectangles[0].right >= static_cast<LONG>(desc.Width) && rectangles[0].bottom >= static_cast<LONG>(desc.Height);
        }
        cs2::release(texture); cs2::release(resource);
    }
    if (full) sceneDepth.cleared(depth,D3D11_CLEAR_DEPTH,color[0],context);
    cs2::release(depth);
}
void STDMETHODCALLTYPE onClearView(ID3D11DeviceContext1* context, ID3D11View* view, const FLOAT* color, const D3D11_RECT* rectangles, UINT count) {
    Callback active;
    if (!stopping.load() && !insidePresent) recordClearView(context,view,color,rectangles,count);
    originalClearView(context,view,color,rectangles,count);
}
void STDMETHODCALLTYPE onDeferredClearView(ID3D11DeviceContext1* context, ID3D11View* view, const FLOAT* color, const D3D11_RECT* rectangles, UINT count) {
    Callback active;
    if (!stopping.load() && !insidePresent) recordClearView(context,view,color,rectangles,count);
    originalDeferredClearView(context,view,color,rectangles,count);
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
        constexpr std::array<unsigned,9> drawIndices{12,13,20,21,38,39,40,44,36};
        for (std::size_t i = 0; i < drawIndices.size(); ++i) immediateDraw.addresses[i] = contextTable[drawIndices[i]];
        setTargetsAddress = contextTable[33]; setTargetsAndUavsAddress = contextTable[34];
        clearDepthAddress = contextTable[53];
        ID3D11DeviceContext1* modernContext{};
        if (SUCCEEDED(context->QueryInterface(__uuidof(ID3D11DeviceContext1),reinterpret_cast<void**>(&modernContext)))) {
            clearViewAddress = (*reinterpret_cast<void***>(modernContext))[132];
            modernContext->Release();
        }
        ID3D11DeviceContext* deferred{};
        if (SUCCEEDED(device->CreateDeferredContext(0,&deferred))) {
            auto** deferredTable = *reinterpret_cast<void***>(deferred);
            for (std::size_t i = 0; i < drawIndices.size(); ++i) deferredDraw.addresses[i] = deferredTable[drawIndices[i]];
            deferredTargetsAddress = deferredTable[33]; deferredTargetsAndUavsAddress = deferredTable[34];
            deferredClearDepthAddress = deferredTable[53];
            ID3D11DeviceContext1* modernDeferred{};
            if (SUCCEEDED(deferred->QueryInterface(__uuidof(ID3D11DeviceContext1),reinterpret_cast<void**>(&modernDeferred)))) {
                deferredClearViewAddress = (*reinterpret_cast<void***>(modernDeferred))[132];
                modernDeferred->Release();
            }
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
    return SUCCEEDED(hr) && presentAddress && setTargetsAddress && setTargetsAndUavsAddress && clearDepthAddress;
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
                        MH_CreateHook(setTargetsAndUavsAddress,reinterpret_cast<void*>(&onSetTargetsAndUavs),reinterpret_cast<void**>(&originalSetTargetsAndUavs)) == MH_OK &&
                        MH_CreateHook(clearDepthAddress,reinterpret_cast<void*>(&onClearDepth),reinterpret_cast<void**>(&originalClearDepth)) == MH_OK;
                    if (depth && deferredTargetsAddress && deferredTargetsAddress != setTargetsAddress)
                        depth = MH_CreateHook(deferredTargetsAddress,reinterpret_cast<void*>(&onDeferredTargets),reinterpret_cast<void**>(&originalDeferredTargets)) == MH_OK;
                    if (depth && deferredTargetsAndUavsAddress && deferredTargetsAndUavsAddress != setTargetsAndUavsAddress)
                        depth = MH_CreateHook(deferredTargetsAndUavsAddress,reinterpret_cast<void*>(&onDeferredTargetsAndUavs),reinterpret_cast<void**>(&originalDeferredTargetsAndUavs)) == MH_OK;
                    if (depth && deferredClearDepthAddress && deferredClearDepthAddress != clearDepthAddress)
                        depth = MH_CreateHook(deferredClearDepthAddress,reinterpret_cast<void*>(&onDeferredClearDepth),reinterpret_cast<void**>(&originalDeferredClearDepth)) == MH_OK;
                    if (depth && clearViewAddress)
                        depth = MH_CreateHook(clearViewAddress,reinterpret_cast<void*>(&onClearView),reinterpret_cast<void**>(&originalClearView)) == MH_OK;
                    if (depth && deferredClearViewAddress && deferredClearViewAddress != clearViewAddress)
                        depth = MH_CreateHook(deferredClearViewAddress,reinterpret_cast<void*>(&onDeferredClearView),reinterpret_cast<void**>(&originalDeferredClearView)) == MH_OK;
                    hooked = depth && installDrawHooks<false>() && installDrawHooks<true>() && MH_EnableHook(MH_ALL_HOOKS) == MH_OK;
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
    streamerOverlay.reset();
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
    aimActivation.reset(); clearAimMotion(); sceneDepth.reset();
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
