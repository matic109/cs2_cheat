// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "../internal/Game.h"
#include "../internal/Renderer.h"
#include "../internal/DllLoader.h"
#include "../internal/Aim.h"
#include "../internal/SceneDepth.h"
#include "../internal/MenuInput.h"
#include "MinHook.h"
#include <dxgi1_2.h>
#include <d3d11_1.h>
#include <stdexcept>

namespace {
int checks{};
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
    ++checks;
}
std::wstring join(const std::wstring& root, const wchar_t* name) { return root+L"\\"+name; }
template<class T> void put(std::uintptr_t base, std::uint32_t offset, const T& value) {
    std::memcpy(reinterpret_cast<void*>(base+offset),&value,sizeof(value));
}
struct Fixture {
    cs2::Offsets offsets{};
    std::vector<std::vector<std::uint8_t>> storage;
    std::uintptr_t client{}, list{}, controllers{}, localController{}, enemyController{}, localPawn{}, enemyPawn{}, scene{}, hull{}, bones{};
    std::uintptr_t allocate(std::size_t count) {
        storage.emplace_back(count,0);
        return reinterpret_cast<std::uintptr_t>(storage.back().data());
    }
    void pose(bool crouched) {
        std::array<cs2::Vec3,cs2::JointCount> points{{{0,0,66},{0,0,60},{0,0,52},{0,0,36},
            {-8,0,55},{-14,0,44},{-12,0,34},{8,0,55},{14,0,44},{12,0,34},
            {-5,0,34},{-5,0,18},{-5,0,2},{5,0,34},{5,0,18},{5,0,2}}};
        for (std::size_t i = 0; i < points.size(); ++i) {
            auto p = points[i];
            if (crouched) p.z *= 0.67f;
            p.x += 50;
            put(bones,offsets.joints[i]*offsets.boneStride,p);
        }
    }
    explicit Fixture(std::uint32_t stride = 0x70, std::uint32_t localIndex = 1) {
        offsets.entityList = 0x40; offsets.localPawn = 0x48; offsets.localController = 0x50; offsets.viewMatrix = 0x80;
        offsets.viewAngles = 0xC0;
        offsets.playerPawn = offsets.controller = 0x10; offsets.health = 0x20; offsets.maxHealth = 0x24;
        offsets.team = 0x28; offsets.life = 0x29; offsets.scene = 0x30; offsets.collision = 0x38;
        offsets.name = 0x80; offsets.origin = 0x20; offsets.dormant = 0x2C; offsets.mins = 0x10; offsets.maxs = 0x20;
        offsets.modelState = 0x40; offsets.boneArray = 0x10; offsets.boneStride = 32;
        offsets.spotted = 0x50; offsets.spottedBy = 4; offsets.chunkOffset = 0x10; offsets.maxPlayers = 64;
        offsets.strides = {0x70,0x78}; offsets.joints = {7,6,4,1,9,10,11,13,14,15,17,18,19,20,21,22};
        client = allocate(512); list = allocate(256); controllers = allocate(stride*512);
        const auto pawns = allocate(stride*512);
        localController = allocate(256); enemyController = allocate(256);
        localPawn = allocate(256); enemyPawn = allocate(256); const auto localScene = allocate(128);
        scene = allocate(128); hull = allocate(128); bones = allocate(28*32);
        put(client,offsets.entityList,list); put(client,offsets.localPawn,localPawn); put(client,offsets.localController,localController);
        put(list,0x10,controllers); put(list,0x18,pawns);
        put(controllers,stride*localIndex,localController); put(controllers,stride*2,enemyController);
        put(pawns,stride,localPawn); put(pawns,stride*2,enemyPawn);
        put(localController,offsets.playerPawn,static_cast<std::uint32_t>(0x18000|513));
        put(enemyController,offsets.playerPawn,static_cast<std::uint32_t>(0x20000|514));
        put(localPawn,offsets.controller,localIndex); put(enemyPawn,offsets.controller,static_cast<std::uint32_t>(2));
        put(localPawn,offsets.team,static_cast<std::uint8_t>(2)); put(enemyPawn,offsets.team,static_cast<std::uint8_t>(3));
        put(localPawn,offsets.health,100);
        put(localPawn,offsets.scene,localScene); put(enemyPawn,offsets.scene,scene);
        put(enemyPawn,offsets.collision,hull); put(enemyPawn,offsets.health,77); put(enemyPawn,offsets.maxHealth,100);
        put(scene,offsets.origin,cs2::Vec3{50,0,0}); put(hull,offsets.mins,cs2::Vec3{-16,-16,0});
        put(hull,offsets.maxs,cs2::Vec3{16,16,72}); put(scene,offsets.modelState+offsets.boneArray,bones);
        put(enemyPawn,offsets.spotted+offsets.spottedBy+4*((localIndex-1)>>5),1U<<((localIndex-1)&31));
        const char name[] = "Fixture enemy";
        std::memcpy(reinterpret_cast<void*>(enemyController+offsets.name),name,sizeof(name));
        const std::array<float,16> matrix{0.005f,0,0,0,0,0,0.01f,0,0,0,1,0,0,0,0,1};
        put(client,offsets.viewMatrix,matrix);
        pose(false);
    }
};
void configuration(const std::wstring& root) {
    cs2::Offsets offsets;
    std::string error;
    check(cs2::loadOffsets(join(root,L"offsets.ini"),offsets,error),"Native offset configuration failed.");
    check(offsets.joints[0] == 7 && offsets.joints[3] == 1,"Native joint configuration did not match AnimGraph 2.");
    const auto temp = join(root,L"build\\internal\\native-config-test.ini");
    cs2::Settings settings;
    settings.glow = false; settings.spottingColors = false; settings.maxDistance = 250;
    settings.aim.enabled = true; settings.aim.wallCheck = false; settings.aim.teamCheck = false;
    settings.aim.toggle = true; settings.aim.drawFov = false; settings.aim.parts = 5;
    settings.aim.key = VK_XBUTTON1; settings.aim.fov = 230; settings.aim.smoothing = 11;
    check(cs2::saveSettings(temp,settings),"Native settings save failed.");
    const auto loaded = cs2::loadSettings(temp);
    check(!loaded.glow && !loaded.spottingColors && loaded.maxDistance == 250,"Native settings did not round-trip.");
    check(loaded.aim.enabled && !loaded.aim.wallCheck && !loaded.aim.teamCheck && loaded.aim.toggle &&
        !loaded.aim.drawFov && loaded.aim.parts == 5 && loaded.aim.key == VK_XBUTTON1 && loaded.aim.fov == 230 &&
        loaded.aim.smoothing == 11,"Aim settings did not round-trip.");
    FILE* file = _wfopen(temp.c_str(),L"wb");
    check(file != nullptr,"Test config file could not be created.");
    const char* malformedAim = "aim_enabled=True\naim_key=45\naim_fov_px=NaN\naim_smoothing=0\naim_parts=4294967295\naim_wall_check=wrong\n";
    std::fwrite(malformedAim,1,std::strlen(malformedAim),file); std::fclose(file);
    const auto fallback = cs2::loadSettings(temp);
    check(fallback.aim.enabled && fallback.aim.wallCheck && fallback.aim.key == VK_RBUTTON && fallback.aim.fov == 120 &&
        fallback.aim.smoothing == 8 && fallback.aim.parts == 1,"Malformed aim settings bypassed bounds or reserved keys.");
    file = _wfopen(temp.c_str(),L"wb");
    check(file != nullptr,"Test config file could not be recreated.");
    const char* invalid = "dwEntityList=1\ndwEntityList=2\n";
    std::fwrite(invalid,1,std::strlen(invalid),file); std::fclose(file);
    cs2::Ini ini;
    check(!cs2::readIni(temp,ini,error),"Duplicate native config key accepted.");
    file = _wfopen(temp.c_str(),L"wb");
    const std::string big(65537,'x'); std::fwrite(big.data(),1,big.size(),file); std::fclose(file);
    check(!cs2::readIni(temp,ini,error),"Oversized native config accepted.");
    DeleteFileW(temp.c_str());
}
void memory() {
    for (const auto stride : {0x70U,0x78U}) for (const auto local : {1U,32U,33U,64U}) {
        Fixture fixture(stride,local);
        cs2::Game game; game.configure(fixture.offsets);
        cs2::Frame frame;
        std::string status;
        check(game.capture(fixture.client,frame,status),"Native fixture capture failed.");
        check(frame.players.size() == 1 && frame.players[0].health == 77 && frame.players[0].hasPose,
            "Native player fields or bones failed.");
        check(frame.players[0].visibility == cs2::Visibility::Unknown,"Network spotting was mistaken for scene visibility.");
        check(frame.localAlive && frame.players[0].pawn == fixture.enemyPawn,"Aim capture lost local life or target identity.");
        put(fixture.localPawn,fixture.offsets.health,0);
        check(game.capture(fixture.client,frame,status) && !frame.localAlive,"Dead local player could still aim.");
        put(fixture.localPawn,fixture.offsets.health,100);
        put(fixture.enemyPawn,fixture.offsets.spotted+fixture.offsets.spottedBy+4*((local-1)>>5),0U);
        check(game.capture(fixture.client,frame,status) && frame.players[0].visibility == cs2::Visibility::Unknown,
            "Visibility was inferred without a scene depth snapshot.");
        cs2::Box standing, crouched, shifted;
        check(cs2::playerBox(frame.players[0],frame.matrix,960,600,standing),"Native box projection failed.");
        fixture.pose(true);
        check(game.capture(fixture.client,frame,status) && cs2::playerBox(frame.players[0],frame.matrix,960,600,crouched) &&
            crouched.bottom-crouched.top < (standing.bottom-standing.top)*0.8f,"Native crouch box did not follow pose.");
        put(fixture.client,fixture.offsets.viewMatrix+12,0.2f);
        check(game.refreshCamera(fixture.client,frame) && cs2::playerBox(frame.players[0],frame.matrix,960,600,shifted) &&
            std::abs(shifted.left-crouched.left-96) < 0.1f,"Native camera refresh lagged.");
        put(fixture.controllers,stride*2,std::uintptr_t{});
        check(game.capture(fixture.client,frame,status) && frame.players.empty(),"Removed entity survived native cache.");
        put(fixture.controllers,stride*2,fixture.enemyController);
        put(fixture.enemyPawn,fixture.offsets.controller,7U);
        check(game.capture(fixture.client,frame,status) && frame.players.empty(),"Native stale handle accepted.");
        put(fixture.enemyPawn,fixture.offsets.controller,2U);
        put(fixture.scene,fixture.offsets.modelState+fixture.offsets.boneArray,std::uintptr_t{1});
        check(game.capture(fixture.client,frame,status) && frame.players.size() == 1 && !frame.players[0].hasPose,
            "Native invalid bones did not fall back to boxes.");
        put(fixture.client,fixture.offsets.localPawn,std::uintptr_t{});
        check(!game.capture(fixture.client,frame,status) && frame.players.empty(),"Native map unload retained players.");
    }
    std::uint32_t value{};
    check(!cs2::readBytes(1,&value,sizeof(value)),"Native invalid address accepted.");
    check(!cs2::readBytes(UINTPTR_MAX,&value,sizeof(value)),"Native overflowing address accepted.");
}
INPUT capturedMouseInput{};
unsigned mouseInputCalls{};
bool acceptMouseInput{true};
UINT WINAPI captureMouseInput(UINT count, LPINPUT inputs, int size) {
    ++mouseInputCalls;
    if (count != 1 || !inputs || size != static_cast<int>(sizeof(INPUT))) return 0;
    capturedMouseInput = inputs[0];
    return acceptMouseInput ? 1U : 0U;
}
void aiming() {
    cs2::Frame frame;
    frame.team = 2; frame.localAlive = true;
    frame.matrix = {0.01f,0,0,0,0,0.01f,0,0,0,0,1,0,0,0,0,1};
    cs2::Player enemy;
    enemy.pawn = 1; enemy.team = 3; enemy.health = enemy.maxHealth = 100; enemy.hasPose = true; enemy.metres = 40;
    enemy.pose[0] = {10,0,0.5f}; enemy.pose[2] = {2,0,0.5f};
    auto friendPlayer = enemy;
    friendPlayer.team = 2; friendPlayer.pawn = 2; friendPlayer.pose[0] = {0,0,0.5f};
    frame.players = {enemy,friendPlayer};
    cs2::Settings settings;
    settings.aim.enabled = true;
    auto targets = cs2::aimCandidates(frame,settings,640,480);
    check(targets.size() == 1 && targets[0].pawn == 1 && targets[0].joint == 0,"Head selection or teammate exclusion failed.");
    settings.aim.parts = 5;
    targets = cs2::aimCandidates(frame,settings,640,480);
    check(targets.size() == 2 && targets[0].joint == 2,"Nearest enabled body part was not selected.");
    cs2::AimTarget selected;
    check(cs2::chooseAimTarget(targets,true,[](const cs2::AimTarget& t) { return t.joint == 0; },selected) && selected.joint == 0,
        "Covered chest did not fall back to exposed enabled head.");
    check(!cs2::chooseAimTarget(targets,true,[](const cs2::AimTarget&) { return false; },selected),"Aim passed a blocked wall check.");
    check(!cs2::chooseAimTarget(targets,true,{},selected),"Unavailable wall data allowed aiming.");
    check(cs2::chooseAimTarget(targets,false,{},selected) && selected.joint == 2,"Disabling wall check did not take effect.");
    check(cs2::chooseAimTarget(targets,true,[](cs2::AimTarget& t) {
        t.score = t.joint == 0 ? 25.0f : 1000.0f; return true;
    },selected) && selected.joint == 0,"Aim ranked covered joint centres instead of resolved exposed points.");
    auto preferred = targets[0], fallbackPart = targets[1];
    preferred.score = 100; fallbackPart.score = 1; fallbackPart.preferred = false;
    check(cs2::chooseAimTarget({fallbackPart,preferred},true,[](cs2::AimTarget&) { return true; },selected) &&
        selected.preferred && selected.joint == preferred.joint,"A visible fallback part displaced a visible preferred part.");
    check(cs2::chooseAimTarget({preferred,fallbackPart},true,[](cs2::AimTarget& t) { return !t.preferred; },selected) &&
        !selected.preferred && selected.joint == fallbackPart.joint,"A covered preferred part prevented using an exposed fallback.");
    check(cs2::chooseTrackingTarget(targets,true,true,[](cs2::AimTarget& t) { return t.joint == 0; },selected) ==
        cs2::AimTracking::Visible && selected.joint == 0,"Wall check did not choose the exposed selected part.");
    check(cs2::chooseTrackingTarget(targets,true,true,[](cs2::AimTarget&) { return false; },selected) ==
        cs2::AimTracking::None && selected.pawn == 0 && selected.screen.x == 0 && selected.screen.y == 0,
        "A wall appearing in front of the tracked player retained a target.");
    unsigned visibilityCalls = 0;
    const auto unusedVisibility = [&](cs2::AimTarget&) { ++visibilityCalls; return false; };
    check(cs2::chooseTrackingTarget(targets,true,false,unusedVisibility,selected) == cs2::AimTracking::None &&
        selected.pawn == 0 && visibilityCalls == 0,"Unavailable depth retained a target or consulted stale depth.");
    check(cs2::chooseTrackingTarget(targets,false,true,unusedVisibility,selected) == cs2::AimTracking::Direct &&
        selected.joint == 2 && visibilityCalls == 0,"Disabling wall check still filtered covered targets.");
    check(cs2::chooseTrackingTarget(targets,true,true,{},selected) == cs2::AimTracking::None && selected.pawn == 0,
        "Missing visibility callback retained a tracking target.");
    check(cs2::chooseTrackingTarget(targets,true,true,[](cs2::AimTarget& t) {
        t.world = {}; t.score = 0; return false;
    },selected) == cs2::AimTracking::None && selected.pawn == 0 && selected.world.x == 0,
        "A rejected visibility probe leaked a covered aim point.");
    check(cs2::chooseTrackingTarget({},true,true,unusedVisibility,selected) == cs2::AimTracking::None && selected.pawn == 0,
        "Empty candidates retained a previous tracking target.");
    auto invalidTargets = targets;
    for (auto& t : invalidTargets) t.score = NAN;
    check(cs2::chooseTrackingTarget(invalidTargets,true,false,{},selected) == cs2::AimTracking::None,
        "Invalid target scores became valid tracking targets.");
    bool openLine = true;
    const auto changingVisibility = [&](cs2::AimTarget&) { return openLine; };
    for (const bool open : {true,false,false,true,false}) {
        openLine = open;
        const auto state = cs2::chooseTrackingTarget(targets,true,true,changingVisibility,selected);
        check(open ? state == cs2::AimTracking::Visible && selected.pawn == 1 :
            state == cs2::AimTracking::None && selected.pawn == 0,
            "Visibility transitions kept a blocked target or failed to reacquire a clear target.");
    }
    settings.aim.teamCheck = false;
    targets = cs2::aimCandidates(frame,settings,640,480);
    check(targets.size() == 4 && targets[0].pawn == 2,"Teammate setting was not independent from ESP.");
    settings.aim.teamCheck = true; settings.aim.parts = 1; settings.aim.fov = 10;
    check(cs2::aimCandidates(frame,settings,640,480).empty(),"Target outside aim radius was accepted.");
    settings.aim.fov = 120; settings.aim.parts = 0;
    check(cs2::aimCandidates(frame,settings,640,480).empty(),"Empty body selection aimed anyway.");
    settings.aim.parts = 1;
    frame.localAlive = false;
    check(cs2::aimCandidates(frame,settings,640,480).empty(),"Dead local player produced aim candidates.");
    frame.localAlive = true; frame.players[0].hasPose = false;
    check(cs2::aimCandidates(frame,settings,640,480).empty(),"Missing bones were guessed for aiming.");
    frame.players[0].hasPose = true; frame.players[0].health = 0;
    check(cs2::aimCandidates(frame,settings,640,480).empty(),"Dead target was accepted.");
    frame.players[0].health = 100; frame.players[0].metres = 301;
    check(cs2::aimCandidates(frame,settings,640,480).empty(),"Aim exceeded configured range.");
    frame.players[0].metres = 40; frame.matrix[15] = -1;
    check(cs2::aimCandidates(frame,settings,640,480).empty(),"Target behind the camera was accepted.");

    cs2::AimSettings activationSettings;
    activationSettings.enabled = true;
    cs2::AimActivation activation;
    check(!activation.update(activationSettings,true,true),"Hold activated before a fresh release.");
    check(!activation.update(activationSettings,false,true),"Release activated hold.");
    check(activation.update(activationSettings,true,true),"Hold press did not activate.");
    check(!activation.update(activationSettings,false,true),"Hold release did not stop aim.");
    activationSettings.toggle = true;
    check(!activation.update(activationSettings,false,true),"Mode change retained active aim.");
    check(activation.update(activationSettings,true,true),"Toggle press did not latch.");
    check(activation.update(activationSettings,true,true),"Held toggle key repeated its edge.");
    check(activation.update(activationSettings,false,true),"Toggle release lost its latch.");
    check(!activation.update(activationSettings,true,true),"Second toggle press did not stop aim.");
    activation.update(activationSettings,false,true); activation.update(activationSettings,true,true);
    check(!activation.update(activationSettings,true,false) && activation.latched(),"Focus/menu suspension changed the toggle choice.");
    check(activation.update(activationSettings,true,true),"Regaining focus did not resume a latched toggle.");
    check(activation.update(activationSettings,true,true),"A held key after a pause toggled aim off.");
    check(activation.update(activationSettings,false,true),"Releasing a key after a pause cleared the latch.");
    check(!activation.update(activationSettings,true,true) && !activation.latched(),"A fresh user press did not turn the resumed toggle off.");
    activation.update(activationSettings,false,true); activation.update(activationSettings,true,true);
    for (int i = 0; i < 8; ++i) {
        check(!activation.update(activationSettings,false,false) && activation.latched(),"A repeated pause cleared the toggle latch.");
        check(activation.update(activationSettings,false,true),"A toggle failed to resume automatically after a pause.");
    }
    activationSettings.fov = 80; activationSettings.smoothing = 12;
    check(activation.update(activationSettings,false,true),"Unrelated settings cleared the toggle latch.");
    activation.suspend();
    check(activation.latched() && activation.update(activationSettings,false,true),"Suspending motion cleared toggle activation.");
    activationSettings.key = VK_XBUTTON1;
    check(!activation.update(activationSettings,true,true),"Rebinding retained an active latch.");
    activation.update(activationSettings,false,true); activation.update(activationSettings,true,true);
    activationSettings.enabled = false;
    check(!activation.update(activationSettings,false,true) && !activation.latched(),"Explicitly disabling the helper retained activation.");
    activationSettings.enabled = true; activationSettings.toggle = false;
    check(!activation.update(activationSettings,false,true) && activation.update(activationSettings,true,true),"Hold mode did not activate after a release.");
    check(!activation.update(activationSettings,true,false) && !activation.update(activationSettings,true,true),
        "Hold mode resumed a key held across focus/menu suspension.");
    activation.update(activationSettings,false,true);
    check(activation.update(activationSettings,true,true),"Hold mode failed to rearm after a pause.");
    check(!cs2::aimKeyAllowed(VK_INSERT) && !cs2::aimKeyAllowed(VK_END) && !cs2::aimKeyAllowed(VK_TAB) && !cs2::aimKeyAllowed(VK_F6) &&
        cs2::aimKeyAllowed(VK_RBUTTON) && cs2::aimKeyAllowed('C'),"Aim key validation conflicted with menu controls.");
    check(cs2::aimKeyName(VK_XBUTTON1) == "Mouse 4" && cs2::aimKeyName('C') == "C","Binding labels were incorrect.");

    cs2::AimMotion motion;
    auto movement = motion.step({420,200},640,480,8,1.0/120);
    check(movement.x > 0 && movement.y < 0,"Aim movement went away from the target.");
    movement = motion.step({600,400},640,480,1,5);
    check(std::abs(movement.x) <= 80 && std::abs(movement.y) <= 80,"Aim movement exceeded its per-frame bound.");
    motion.reset();
    LONG accumulated{};
    for (int i = 0; i < 32; ++i) accumulated += motion.step({321,240},640,480,8,1.0/120).x;
    check(accumulated > 0 && accumulated < 5,"Subpixel movement was lost or amplified.");
    movement = motion.step({-1,240},640,480,8,1.0/120);
    check(movement.x == 0 && movement.y == 0,"Invalid screen input produced motion.");
    const auto simulate = [](int rate) {
        cs2::AimMotion timed;
        float error = 100;
        for (int i = 0; i < rate; ++i) error -= timed.step({320+error,240},640,480,8,1.0/rate).x;
        return error;
    };
    check(std::abs(simulate(60)-simulate(240)) <= 2,"Aim smoothing depended on frame rate.");
    const std::array<float,16> translated{0,-1,0,10,0,0,1,-64,0,0,0,1,1,0,0,-20};
    cs2::Vec3 eye;
    check(cs2::cameraOrigin(translated,eye) && cs2::distance(eye,{20,10,64}) < 0.001f,"Camera eye reconstruction failed.");
    check(!cs2::cameraOrigin({},eye),"A singular camera produced an eye position.");
    Fixture viewFixture;
    cs2::Game viewGame; viewGame.configure(viewFixture.offsets);
    cs2::Frame viewFrame;
    std::string viewError;
    check(viewGame.capture(viewFixture.client,viewFrame,viewError),"View-motion fixture capture failed.");
    viewFrame.matrix = {0,-1,0,0,0,0,1,-64,0,0,0,1,1,0,0,0};
    cs2::AimTarget viewTarget{{},{100,20,80},viewFixture.enemyPawn,0,0};
    check(cs2::project(viewTarget.world,viewFrame.matrix,640,480,viewTarget.screen),"Mouse-input target projection failed.");
    const HWND foreground = GetForegroundWindow();
    cs2::AimMotion inputMotion;
    const auto assist = [&](HWND window) {
        return viewGame.assist(viewFixture.client,viewFrame,viewTarget,inputMotion,640,480,8,1.0/60,
            window,viewError,&captureMouseInput);
    };
    check(foreground && assist(foreground),"The mouse-input path did not submit an event.");
    check(mouseInputCalls == 1 && capturedMouseInput.type == INPUT_MOUSE && capturedMouseInput.mi.dwFlags == MOUSEEVENTF_MOVE &&
        capturedMouseInput.mi.dx < 0 && capturedMouseInput.mi.dy < 0 && capturedMouseInput.mi.mouseData == 0,
        "Mouse input did not move toward the projected target without clicking.");
    std::array<float,2> unchanged{};
    check(cs2::read(viewFixture.client,viewFixture.offsets.viewAngles,unchanged) && unchanged[0] == 0 && unchanged[1] == 0,
        "Mouse assistance changed view-angle memory.");
    check(!assist(nullptr) && mouseInputCalls == 1,"Mouse input was submitted without foreground focus.");
    put(viewFixture.localPawn,viewFixture.offsets.health,0);
    check(!assist(foreground) && mouseInputCalls == 1,"A dying local player could submit mouse input.");
    put(viewFixture.localPawn,viewFixture.offsets.health,100);
    put(viewFixture.client,viewFixture.offsets.viewAngles,std::array<float,2>{0,90});
    check(!assist(foreground) && mouseInputCalls == 1,"Inconsistent camera data produced mouse input.");
    put(viewFixture.client,viewFixture.offsets.viewAngles,std::array<float,2>{0,0});
    viewTarget.screen.x += 10;
    check(!assist(foreground) && mouseInputCalls == 1,"A stale target projection produced mouse input.");
    viewTarget.screen.x -= 10;
    acceptMouseInput = false;
    check(!assist(foreground) && mouseInputCalls == 2 && viewError == "Mouse input blocked / aim paused.",
        "Rejected mouse input did not stop aiming.");
    check(cs2::read(viewFixture.client,viewFixture.offsets.viewAngles,unchanged) && unchanged[0] == 0 && unchanged[1] == 0,
        "Rejected mouse input fell back to a view-angle write.");
    acceptMouseInput = true;
    viewTarget.world = {100,0,64};
    check(cs2::project(viewTarget.world,viewFrame.matrix,640,480,viewTarget.screen),"Centered target projection failed.");
    check(assist(foreground) && mouseInputCalls == 2,"A centered target emitted unnecessary mouse input.");
    check(!viewGame.assist(viewFixture.client,viewFrame,viewTarget,inputMotion,640,480,8,NAN,foreground,viewError,&captureMouseInput) &&
        mouseInputCalls == 2,"Invalid timing produced mouse input.");
}
std::array<float,16> depthMatrix(bool reversed) {
    return {1,0,0,0,0,1,0,0,0,0,reversed ? -1.0f/99 : 100.0f/99,reversed ? 100.0f/99 : -100.0f/99,0,0,1,0};
}
void depthMath() {
    for (const bool reversed : {false,true}) {
        const auto matrix = depthMatrix(reversed);
        const auto sample = [&](float z) { return (matrix[10]*z+matrix[11])/z; };
        check(cs2::depthAllowsPoint({0,0,20},matrix,sample(19),4.5f),"Visible model surface was blocked by depth checking.");
        check(cs2::depthAllowsPoint({0,0,20},matrix,sample(60),4.5f),"Scenery behind a visible player incorrectly blocked its line of sight.");
        check(!cs2::depthAllowsPoint({0,0,20},matrix,sample(10),4.5f),"A wall before the target passed depth checking.");
        check(!cs2::depthAllowsPoint({0,0,20},matrix,0,4.5f) && !cs2::depthAllowsPoint({0,0,20},matrix,1,4.5f),
            "An empty depth buffer passed wall checking.");
        check(!cs2::depthAllowsPoint({0,0,-20},matrix,sample(19),4.5f),"Behind-camera depth was accepted.");
    }
    check(!cs2::depthAllowsPoint({0,0,20},{},0.5f,4.5f),"Invalid camera depth was accepted.");
    for (const bool cameraReversed : {false,true}) for (const bool renderReversed : {false,true}) {
        std::array<float,16> matched{};
        const auto rendered = depthMatrix(renderReversed);
        check(cs2::matchDepthProjection(depthMatrix(cameraReversed),renderReversed,matched),"Depth convention matching failed.");
        const auto sample = [&](float z) { return (rendered[10]*z+rendered[11])/z; };
        check(cs2::depthAllowsPoint({0,0,20},matched,sample(19),4.5f),"Different camera/render depth conventions blocked a visible target.");
        check(!cs2::depthAllowsPoint({0,0,20},matched,sample(10),4.5f),"Depth convention conversion allowed aiming through a wall.");
    }
    std::array<float,16> invalid{};
    check(!cs2::matchDepthProjection({},true,invalid),"Invalid depth projection was converted.");
}
void menuControls() {
    cs2::Settings settings;
    cs2::MenuController menu;
    const auto full = cs2::MenuLayout::fit(1920,1080), compact = cs2::MenuLayout::fit(640,480);
    check(full.scale == 1 && compact.scale > 0 && compact.scale < 1,"Native menu did not fit the available screen.");
    check(cs2::MenuLayout::fit(NAN,480).scale == 0,"Invalid screen dimensions produced a menu layout.");
    for (const bool aim : {true,false}) for (int row = 0; row < (aim ? cs2::AimRowCount : cs2::VisualRowCount); ++row) {
        const auto bounds = cs2::MenuLayout::row(aim,row);
        check(bounds.width > 0 && bounds.height > 0 && bounds.x >= 244 && bounds.x+bounds.width <= cs2::MenuLayout::Width &&
            bounds.y >= 81 && bounds.y+bounds.height <= 472,"A native settings row escaped its menu card.");
    }
    const auto click = [&](cs2::MenuBounds bounds, const cs2::MenuLayout& layout) {
        const auto position = layout.screen({bounds.x+bounds.width*0.5f,bounds.y+bounds.height*0.5f});
        return menu.pointer(settings,layout,{position,true,true,true,false});
    };
    check(menu.state().aimPage && menu.state().visible,"Native menu did not open on the existing aim page.");
    check(click(cs2::MenuLayout::row(true,0),compact).changed && settings.aim.enabled,"The native aim master switch was not connected.");
    check(!click(cs2::MenuLayout::navigation(false),compact).changed && !menu.state().aimPage,"Visuals navigation changed settings or did not switch pages.");
    check(click(cs2::MenuLayout::row(false,1),compact).changed && !settings.boxes,"Visual checkboxes did not update their original setting.");
    const auto range = cs2::MenuLayout::row(false,8);
    auto result = menu.pointer(settings,compact,{compact.screen({range.x,range.y+28}),true,true,true,false});
    check(result.changed && settings.maxDistance == 0,"Distance slider could not reach unlimited.");
    result = menu.pointer(settings,compact,{compact.screen({range.x+range.width+100,range.y+28}),true,true,false,false});
    check(result.changed && settings.maxDistance == 1000,"Dragging beyond a slider exceeded its upper bound.");
    menu.pointer(settings,compact,{compact.screen({range.x,range.y}),true,false,false,true});
    check(menu.state().dragging == -1 && settings.maxDistance == 0,"Releasing a slider retained its drag state.");
    click(cs2::MenuLayout::navigation(true),full);
    check(click(cs2::MenuLayout::row(true,9),full).changed && settings.aim.parts == 3,"Body-part checkboxes changed the wrong bit.");
    const auto fov = cs2::MenuLayout::row(true,5);
    menu.pointer(settings,full,{full.screen({fov.x+fov.width-0.01f,fov.y+26}),true,true,true,false});
    check(settings.aim.fov == 600,"Aim radius did not preserve its original upper bound.");
    menu.suspend();
    click(cs2::MenuLayout::row(true,1),full);
    check(menu.state().binding && !menu.bind(settings,VK_INSERT) && menu.state().binding,"Reserved keys were accepted by native key binding.");
    check(!menu.bind(settings,VK_ESCAPE) && !menu.state().binding,"Escape did not cancel native key binding.");
    click(cs2::MenuLayout::row(true,1),full);
    check(menu.bind(settings,VK_XBUTTON1) && settings.aim.key == VK_XBUTTON1,"Native mouse binding was not saved.");
    menu.key(settings,cs2::MenuKey::Tab);
    check(!menu.state().aimPage,"Keyboard page navigation failed.");
    menu.key(settings,cs2::MenuKey::Up);
    check(menu.state().selected == cs2::VisualRowCount-1,"Keyboard row navigation did not wrap.");
    menu.key(settings,cs2::MenuKey::Right);
    check(settings.maxDistance == 25,"Keyboard distance changes lost their original step.");
    check(click(cs2::MenuLayout::action(0),full).reload && click(cs2::MenuLayout::action(1),full).unload,
        "Native reload and unload buttons did not return their actions.");
    click(cs2::MenuLayout::action(2),full);
    const bool wasEnabled = settings.enabled;
    check(!menu.state().visible && !click(cs2::MenuLayout::row(false,0),full).changed && settings.enabled == wasEnabled,
        "A hidden native menu accepted input.");
    menu.open();
    check(!menu.pointer(settings,full,{{NAN,5},true,true,true,false}).changed,"Invalid pointer data changed settings.");
    menu.key(settings,cs2::MenuKey::Escape);
    check(!menu.state().visible,"Escape did not close the native menu.");
}
unsigned forwardedMouse{}, forwardedKeys{};
LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM w,LPARAM l) {
    if (message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_MOUSEMOVE) ++forwardedMouse;
    if (message == WM_KEYDOWN) ++forwardedKeys;
    return DefWindowProcW(window,message,w,l);
}
struct Host {
    HWND window{};
    IDXGISwapChain* chain{};
    ID3D11Device* device{};
    ID3D11DeviceContext* context{};
    Host() {
        WNDCLASSW wc{}; wc.lpfnWndProc = procedure; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CS2Internal.TestHost";
        check(RegisterClassW(&wc) != 0,"Test window class failed.");
        window = CreateWindowExW(0,wc.lpszClassName,L"CS2 Internal renderer test",WS_OVERLAPPEDWINDOW,
            20,20,640,480,nullptr,nullptr,wc.hInstance,nullptr);
        check(window != nullptr,"Test window failed.");
        DXGI_SWAP_CHAIN_DESC desc{}; desc.BufferCount = 1; desc.BufferDesc.Width = 640; desc.BufferDesc.Height = 480;
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.SampleDesc.Count = 1; desc.OutputWindow = window; desc.Windowed = TRUE; desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
            &desc,&chain,&device,nullptr,&context);
        if (FAILED(hr)) hr = D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
            &desc,&chain,&device,nullptr,&context);
        check(SUCCEEDED(hr),"D3D11 test device failed.");
    }
    ~Host() {
        context->ClearState(); context->Flush();
        cs2::release(context); cs2::release(chain); cs2::release(device);
        DestroyWindow(window); UnregisterClassW(L"CS2Internal.TestHost",GetModuleHandleW(nullptr));
    }
    void pump() {
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
};
void menuInput(Host& host) {
    const auto original = GetWindowLongPtrW(host.window,GWLP_WNDPROC);
    cs2::MenuInput input;
    check(input.attach(host.window),"Native menu could not attach to its own test window.");
    struct Detach { cs2::MenuInput& input; ~Detach() { input.detach(); } } detach{input};
    input.capture(true);
    SendMessageW(host.window,WM_LBUTTONUP,0,MAKELPARAM(100,120));
    SendMessageW(host.window,WM_MOUSEMOVE,0,MAKELPARAM(100,120));
    auto beforeMouse = forwardedMouse, beforeKeys = forwardedKeys;
    SendMessageW(host.window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(100,120));
    SendMessageW(host.window,WM_LBUTTONUP,0,MAKELPARAM(100,120));
    SendMessageW(host.window,WM_KEYDOWN,'W',0);
    const auto pointer = input.snapshot(640,480);
    check(pointer.valid && pointer.pressed && pointer.released && !pointer.down && pointer.position.x > 0,
        "Native menu lost a mouse click between frames.");
    check(forwardedMouse == beforeMouse && forwardedKeys == beforeKeys,"Menu clicks or key presses reached the underlying game window.");
    const auto next = input.snapshot(640,480);
    check(!next.pressed && !next.released,"Menu input edges repeated on the next frame.");
    SendMessageW(host.window,WM_KILLFOCUS,0,0);
    check(!input.capturing() && !input.snapshot(640,480).valid,"Focus loss retained captured input.");
    SendMessageW(host.window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(100,120));
    SendMessageW(host.window,WM_KEYDOWN,'W',0);
    check(forwardedMouse > beforeMouse && forwardedKeys > beforeKeys,"Closing the menu did not return input to the game.");
    check(input.detach() && GetWindowLongPtrW(host.window,GWLP_WNDPROC) == original,"Unloading did not restore the original window procedure.");
}
unsigned sdlPreviousEvents{};
bool __cdecl sdlPreviousFilter(void* data, void*) {
    if (data == &sdlPreviousEvents) ++sdlPreviousEvents;
    return true;
}
bool focusTestWindow(HWND window) {
    const HWND foreground = GetForegroundWindow();
    const DWORD currentThread = GetCurrentThreadId();
    const DWORD foregroundThread = foreground ? GetWindowThreadProcessId(foreground,nullptr) : 0;
    const bool attached = foregroundThread && foregroundThread != currentThread &&
        AttachThreadInput(foregroundThread,currentThread,TRUE) != FALSE;
    ShowWindow(window,SW_RESTORE);
    SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE);
    SetWindowPos(window,HWND_NOTOPMOST,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE);
    SetForegroundWindow(window);
    if (attached) AttachThreadInput(foregroundThread,currentThread,FALSE);
    SetActiveWindow(window);
    SetFocus(window);
    if (GetForegroundWindow() == window) SendMessageW(window,WM_ACTIVATE,WA_ACTIVE,0);
    return GetForegroundWindow() == window;
}
template<class T> T sdlApi(HMODULE module, const char* name) {
    const auto address = GetProcAddress(module,name);
    static_assert(sizeof(T) == sizeof(address),"Windows function-pointer width changed.");
    T result{}; std::memcpy(&result,&address,sizeof(result)); return result;
}
DWORD WINAPI openMenuFromRenderThread(void* data) { static_cast<cs2::MenuInput*>(data)->capture(true); return 0; }
void sdlMenuInput() {
    std::array<wchar_t,32768> path{};
    if (!GetEnvironmentVariableW(L"MATICTF_SDL3_TEST_PATH",path.data(),static_cast<DWORD>(path.size()))) {
        const auto size = GetEnvironmentVariableW(L"ProgramFiles(x86)",path.data(),static_cast<DWORD>(path.size()));
        if (!size || size >= path.size()) { std::puts("SKIP: SDL3 integration fixture path unavailable."); return; }
        const auto file = std::wstring(path.data())+L"\\Steam\\steamapps\\common\\Counter-Strike Global Offensive\\game\\bin\\win64\\SDL3.dll";
        if (file.size() >= path.size()) return;
        std::copy(file.begin(),file.end(),path.begin()); path[file.size()] = 0;
    }
    if (GetFileAttributesW(path.data()) == INVALID_FILE_ATTRIBUTES) { std::puts("SKIP: SDL3 integration fixture is not installed."); return; }
    const HMODULE library = LoadLibraryExW(path.data(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    check(library != nullptr,"The installed SDL3 library could not be loaded into the isolated test process.");
    struct Library { HMODULE handle; ~Library() { FreeLibrary(handle); } } ownLibrary{library};
    const auto init = sdlApi<bool (__cdecl*)(std::uint32_t)>(library,"SDL_Init");
    const auto quit = sdlApi<void (__cdecl*)()>(library,"SDL_Quit");
    const auto create = sdlApi<void* (__cdecl*)(const char*,int,int,std::uint64_t)>(library,"SDL_CreateWindow");
    const auto destroy = sdlApi<void (__cdecl*)(void*)>(library,"SDL_DestroyWindow");
    const auto properties = sdlApi<std::uint32_t (__cdecl*)(void*)>(library,"SDL_GetWindowProperties");
    const auto property = sdlApi<void* (__cdecl*)(std::uint32_t,const char*,void*)>(library,"SDL_GetPointerProperty");
    const auto windowId = sdlApi<std::uint32_t (__cdecl*)(void*)>(library,"SDL_GetWindowID");
    using Mode = bool (__cdecl*)(void*,bool);
    using GetMode = bool (__cdecl*)(void*);
    using Filter = bool (__cdecl*)(void*,void*);
    const auto relative = sdlApi<Mode>(library,"SDL_SetWindowRelativeMouseMode");
    const auto getRelative = sdlApi<GetMode>(library,"SDL_GetWindowRelativeMouseMode");
    const auto grab = sdlApi<Mode>(library,"SDL_SetWindowMouseGrab");
    const auto getGrab = sdlApi<GetMode>(library,"SDL_GetWindowMouseGrab");
    const auto keyboard = sdlApi<const bool* (__cdecl*)(int*)>(library,"SDL_GetKeyboardState");
    const auto motion = sdlApi<std::uint32_t (__cdecl*)(float*,float*)>(library,"SDL_GetRelativeMouseState");
    const auto getFilter = sdlApi<bool (__cdecl*)(Filter*,void**)>(library,"SDL_GetEventFilter");
    const auto setFilter = sdlApi<void (__cdecl*)(Filter,void*)>(library,"SDL_SetEventFilter");
    const auto push = sdlApi<bool (__cdecl*)(void*)>(library,"SDL_PushEvent");
    const auto warp = sdlApi<void (__cdecl*)(void*,float,float)>(library,"SDL_WarpMouseInWindow");
    const auto show = sdlApi<bool (__cdecl*)(void*)>(library,"SDL_ShowWindow");
    const auto pump = sdlApi<void (__cdecl*)()>(library,"SDL_PumpEvents");
    const auto flags = sdlApi<std::uint64_t (__cdecl*)(void*)>(library,"SDL_GetWindowFlags");
    const auto error = sdlApi<const char* (__cdecl*)()>(library,"SDL_GetError");
    check(init && quit && create && destroy && properties && property && windowId && relative && getRelative && grab && getGrab &&
        keyboard && motion && getFilter && setFilter && push && warp && show && pump && flags && error,"The SDL3 integration fixture is missing a public API.");
    check(init(0x20),"SDL video initialization failed in the isolated fixture.");
    struct Quit { decltype(quit) quit; ~Quit() { quit(); } } quitSdl{quit};
    void* window = create("Matictf input fixture",640,480,0x8); // SDL_INIT_VIDEO and SDL_WINDOW_HIDDEN.
    check(window != nullptr,"The hidden SDL input fixture window could not be created.");
    const HWND previousFocus = GetForegroundWindow();
    struct Focus { HWND previous; ~Focus() { if (previous && IsWindow(previous)) SetForegroundWindow(previous); } } restoreFocus{previousFocus};
    struct Window { void* window; decltype(destroy) destroy; ~Window() { destroy(window); } } ownWindow{window,destroy};
    const auto native = static_cast<HWND>(property(properties(window),"SDL.window.win32.hwnd",nullptr));
    check(native && IsWindow(native),"SDL did not expose the fixture's native window.");
    // SDL_GetWindowMouseGrab deliberately reports false for a hidden/unfocused window.
    check(show(window),"The SDL input fixture could not be shown for the physical grab check.");
    focusTestWindow(native);
    for (int focus = 0; focus < 100; ++focus) {
        pump();
        if (flags(window)&0x200) break;
        Sleep(5);
    }
    check(MH_Initialize() == MH_OK,"SDL integration hooks could not initialize.");
    cs2::MenuInput input;
    struct Hooks {
        cs2::MenuInput& input; decltype(setFilter) setFilter;
        ~Hooks() { input.detach(); setFilter(nullptr,nullptr); MH_DisableHook(MH_ALL_HOOKS); MH_RemoveHook(MH_ALL_HOOKS); MH_Uninitialize(); }
    } hooks{input,setFilter};
    check(input.installSdl(library) && input.attach(native) && MH_EnableHook(MH_ALL_HOOKS) == MH_OK,"SDL menu input hooks could not be installed.");
    const bool requestedRelative = relative(window,true), requestedGrab = grab(window,true);
    if (!requestedRelative || !requestedGrab || !getRelative(window) || !getGrab(window))
        std::printf("SDL fixture diagnostic: set-relative=%d set-grab=%d relative=%d grab=%d flags=%llx foreground=%d error=%s\n",
            requestedRelative,requestedGrab,getRelative(window),getGrab(window),static_cast<unsigned long long>(flags(window)),GetForegroundWindow() == native,error());
    check(requestedRelative && requestedGrab && getRelative(window) && getGrab(window),"The SDL fixture could not request gameplay mouse capture.");
    int keyCount{}; const auto* gameKeys = keyboard(&keyCount);
    setFilter(&sdlPreviousFilter,&sdlPreviousEvents);
    cs2::loader::Handle renderThread(CreateThread(nullptr,0,&openMenuFromRenderThread,&input,0,nullptr));
    check(renderThread && WaitForSingleObject(renderThread.value,2000) == WAIT_OBJECT_0,"The render thread could not request menu input capture.");
    check(getRelative(window),"The render thread changed SDL mouse mode instead of handing it to the event thread.");
    MSG message{};
    for (int pending = 0; pending < 128 && PeekMessageW(&message,native,0,0,PM_REMOVE); ++pending) DispatchMessageW(&message);
    check(input.capturing() && !input.failed() && !getRelative(window) && !getGrab(window),
        "Opening the menu did not release SDL's relative mouse mode and grab.");
    const auto* menuKeys = keyboard(&keyCount);
    check(keyCount > 0 && keyCount <= 1024 && menuKeys != gameKeys && std::none_of(menuKeys,menuKeys+keyCount,[](bool key) { return key; }),
        "The game could read held keyboard state while the menu was open.");
    float x = 100, y = 100;
    check(motion(&x,&y) == 0 && x == 0 && y == 0,"The game could read mouse buttons or camera deltas while the menu was open.");
    check(relative(window,true) && grab(window,true) && !getRelative(window) && !getGrab(window),
        "The game recaptured the mouse while the menu was open.");
    const auto beforeWarp = sdlPreviousEvents;
    warp(window,200,200);
    check(sdlPreviousEvents == beforeWarp,"The game warped the menu cursor and emitted a motion event.");
    struct alignas(8) Event { std::uint32_t type{}, reserved{}; std::uint64_t timestamp{}; std::uint32_t window{}; std::array<std::uint8_t,108> padding{}; };
    static_assert(sizeof(Event) == 128,"SDL event fixture layout changed.");
    const auto eventsBefore = sdlPreviousEvents;
    for (const std::uint32_t type : {0x300U,0x302U,0x303U,0x400U,0x401U,0x403U}) {
        Event event; event.type = type; event.window = windowId(window);
        check(!push(&event),"A gameplay press, text event or mouse move passed the menu's SDL event filter.");
    }
    check(sdlPreviousEvents == eventsBefore,"Suppressed gameplay events reached the previous event filter.");
    Event release; release.type = 0x402; release.window = windowId(window); release.padding[4] = 1;
    check(push(&release),"The menu swallowed a release needed to stop an existing game action.");
    Event resize; resize.type = 0x206; resize.window = windowId(window);
    check(push(&resize) && sdlPreviousEvents >= eventsBefore+2,"The menu blocked window events or lost the previous event filter.");
    input.capture(false);
    Filter restored{}; void* restoredData{};
    const bool restoredRelative = getRelative(window), restoredGrab = getGrab(window), restoredKeys = keyboard(nullptr) == gameKeys;
    if (!restoredRelative || !restoredGrab || !restoredKeys)
        std::printf("SDL restore diagnostic: relative=%d grab=%d keyboard=%d failed=%d\n",restoredRelative,restoredGrab,restoredKeys,input.failed());
    check(restoredRelative && restoredGrab && restoredKeys,
        "Closing the menu did not restore gameplay mouse mode, grab and keyboard queries.");
    check(getFilter(&restored,&restoredData) && restored == &sdlPreviousFilter && restoredData == &sdlPreviousEvents,
        "Closing the menu did not restore the previous SDL event filter.");
    relative(window,false); grab(window,false);
    input.capture(true); input.capture(false);
    check(!getRelative(window) && !getGrab(window),"A menu cycle forced mouse capture that had previously been disabled.");
    relative(window,true); grab(window,true);
    input.capture(true);
    SendMessageW(native,WM_KILLFOCUS,0,0);
    check(!input.capturing() && getRelative(window),"Focus loss did not restore SDL mouse mode.");
    input.capture(true);
    check(input.detach() && getRelative(window),"Unloading with an open menu did not restore SDL input.");
    relative(window,false); grab(window,false);
    std::puts("PASS: installed SDL3 integration; free cursor, blocked events/state, recapture prevention, filter preservation and mode restoration.");
}
void depthReading(Host& host) {
    struct Format { DXGI_FORMAT texture, view; };
    const Format formats[] = {{DXGI_FORMAT_R32_TYPELESS,DXGI_FORMAT_D32_FLOAT},
        {DXGI_FORMAT_R24G8_TYPELESS,DXGI_FORMAT_D24_UNORM_S8_UINT},
        {DXGI_FORMAT_R16_TYPELESS,DXGI_FORMAT_D16_UNORM},
        {DXGI_FORMAT_R32G8X24_TYPELESS,DXGI_FORMAT_D32_FLOAT_S8X24_UINT}};
    for (const auto format : formats) {
        cs2::SceneDepth depth;
        depth.expect(host.device,640,480);
        D3D11_TEXTURE2D_DESC desc{}; desc.Width = 640; desc.Height = 480; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = format.texture; desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ID3D11Texture2D* texture{};
        check(SUCCEEDED(host.device->CreateTexture2D(&desc,nullptr,&texture)),"Depth fixture texture creation failed.");
        D3D11_DEPTH_STENCIL_VIEW_DESC viewDesc{}; viewDesc.Format = format.view; viewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        ID3D11DepthStencilView* view{};
        check(SUCCEEDED(host.device->CreateDepthStencilView(texture,&viewDesc,&view)),"Depth fixture view creation failed.");
        const cs2::AimTarget target{{320,240},{0,0,20},1,0,0};
        check(!depth.snapshot(host.context,depthMatrix(true)),"Missing scene depth reused an old frame.");
        host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,0.05f,0);
        depth.observe(host.context,view);
        check(depth.snapshot(host.context,depthMatrix(true)) && depth.visible(target),"GPU depth readback rejected a visible body point.");
        depth.finish();
        check(!depth.visible(target) && !depth.snapshot(host.context,depthMatrix(true)),"Finished depth remained available to a later frame.");
        host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,0.5f,0);
        depth.observe(host.context,view);
        check(depth.snapshot(host.context,depthMatrix(true)) && !depth.visible(target),"GPU wall depth did not block the target.");
        depth.finish();
        depth.expect(host.device,1280,960);
        host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,0.05f,0);
        depth.observe(host.context,view);
        const cs2::AimTarget scaledTarget{{640,480},{0,0,20},1,0,0};
        check(depth.snapshot(host.context,depthMatrix(true)) && depth.visible(scaledTarget),"Scaled scene depth was not mapped to screen coordinates.");
        depth.finish();
        ID3D11DeviceContext* deferred{};
        check(SUCCEEDED(host.device->CreateDeferredContext(0,&deferred)),"Deferred depth test context failed.");
        deferred->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,0.05f,0);
        depth.observe(deferred,view);
        ID3D11CommandList* commands{};
        check(SUCCEEDED(deferred->FinishCommandList(FALSE,&commands)),"Deferred depth command list failed.");
        host.context->ExecuteCommandList(commands,TRUE);
        check(depth.snapshot(host.context,depthMatrix(true)) && depth.visible(scaledTarget),"Depth from deferred rendering was rejected.");
        depth.finish(); cs2::release(commands); cs2::release(deferred);
        depth.expect(host.device,800,500);
        depth.observe(host.context,view);
        check(!depth.snapshot(host.context,depthMatrix(true)),"Wrong-sized scene depth was used after resize.");
        depth.reset(); cs2::release(view); cs2::release(texture);
    }
    for (const bool reversed : {false,true}) for (const unsigned samples : {2U,4U}) {
        UINT quality{};
        check(SUCCEEDED(host.device->CheckMultisampleQualityLevels(DXGI_FORMAT_D32_FLOAT,samples,&quality)) && quality > 0,
            "Test GPU does not support the required MSAA depth fixture.");
        D3D11_TEXTURE2D_DESC desc{}; desc.Width = 320; desc.Height = 240; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R32_TYPELESS; desc.SampleDesc.Count = samples; desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ID3D11Texture2D* texture{};
        check(SUCCEEDED(host.device->CreateTexture2D(&desc,nullptr,&texture)),"MSAA depth texture failed.");
        D3D11_DEPTH_STENCIL_VIEW_DESC vd{}; vd.Format = DXGI_FORMAT_D32_FLOAT; vd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
        ID3D11DepthStencilView* view{};
        check(SUCCEEDED(host.device->CreateDepthStencilView(texture,&vd,&view)),"MSAA depth view failed.");
        D3D11_BUFFER_DESC cb{}; cb.ByteWidth = 16; cb.Usage = D3D11_USAGE_DEFAULT; cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        ID3D11Buffer* previousConstants{};
        check(SUCCEEDED(host.device->CreateBuffer(&cb,nullptr,&previousConstants)),"MSAA state fixture failed.");
        host.context->CSSetConstantBuffers(0,1,&previousConstants);
        cs2::SceneDepth depth;
        depth.expect(host.device,640,480);
        const auto matrix = depthMatrix(reversed);
        const auto sampleAt = [&](float z) { return (matrix[10]*z+matrix[11])/z; };
        host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,sampleAt(19),0);
        depth.observe(host.context,view);
        const cs2::AimTarget target{{320,240},{0,0,20},1,0,0};
        check(depth.snapshot(host.context,matrix) && depth.visible(target),"MSAA resolve blocked a visible target.");
        ID3D11Buffer* restoredConstants{}; host.context->CSGetConstantBuffers(0,1,&restoredConstants);
        check(restoredConstants == previousConstants,"MSAA resolve did not restore the game's compute constants.");
        cs2::release(restoredConstants); depth.finish();
        host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,sampleAt(10),0); depth.observe(host.context,view);
        check(depth.snapshot(host.context,matrix) && !depth.visible(target),"MSAA wall checking did not reject cover.");
        depth.reset();
        ID3D11Buffer* none{}; host.context->CSSetConstantBuffers(0,1,&none);
        cs2::release(previousConstants); cs2::release(view); cs2::release(texture);
    }
}
void depthConventions(Host& host) {
    for (const bool cameraReversed : {false,true}) for (const bool renderReversed : {false,true}) for (const unsigned samples : {1U,2U,4U}) {
        D3D11_TEXTURE2D_DESC desc{}; desc.Width = 640; desc.Height = 480; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R32_TYPELESS; desc.SampleDesc.Count = samples; desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ID3D11Texture2D* texture{};
        check(SUCCEEDED(host.device->CreateTexture2D(&desc,nullptr,&texture)),"Mixed-convention depth fixture failed.");
        D3D11_DEPTH_STENCIL_VIEW_DESC vd{}; vd.Format = DXGI_FORMAT_D32_FLOAT;
        vd.ViewDimension = samples == 1 ? D3D11_DSV_DIMENSION_TEXTURE2D : D3D11_DSV_DIMENSION_TEXTURE2DMS;
        ID3D11DepthStencilView* view{};
        check(SUCCEEDED(host.device->CreateDepthStencilView(texture,&vd,&view)),"Mixed-convention depth view failed.");
        cs2::SceneDepth depth; depth.expect(host.device,640,480);
        const auto camera = depthMatrix(cameraReversed), rendered = depthMatrix(renderReversed);
        const auto sampleAt = [&](float z) { return (rendered[10]*z+rendered[11])/z; };
        const cs2::AimTarget target{{320,240},{0,0,20},1,0,0};
        // Binding may precede clearing. Metadata must be read at snapshot, not at bind time.
        depth.observe(host.context,view);
        depth.cleared(view,D3D11_CLEAR_DEPTH,renderReversed ? 0.0f : 1.0f);
        depth.cleared(view,D3D11_CLEAR_STENCIL,0.5f);
        host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,sampleAt(19),0);
        check(depth.snapshot(host.context,camera) && depth.visible(target),"CPU/GPU depth mismatch blocked an exposed selected part.");
        check(depth.status().find(renderReversed ? "reversed Z" : "normal Z") != std::string::npos,
            "Depth diagnostics did not identify the actual render convention.");
        depth.finish();
        host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,sampleAt(10),0); depth.observe(host.context,view);
        check(depth.snapshot(host.context,camera) && !depth.visible(target),"Mixed-convention MSAA checking passed a wall.");
        depth.finish(); depth.cleared(view,D3D11_CLEAR_DEPTH,0.5f); depth.observe(host.context,view);
        check(!depth.snapshot(host.context,camera) && !depth.available(),"Unsupported depth clearing silently enabled assistance.");
        depth.reset(); cs2::release(view); cs2::release(texture);
    }
}
void partialCoverReading(Host& host) {
    for (const bool reversed : {false,true}) {
        const auto matrix = depthMatrix(reversed);
        const auto sampleAt = [&](float z) { return (matrix[10]*z+matrix[11])/z; };
        std::vector<float> pixels(640*480,sampleAt(20));
        // Only the right edge of the head is exposed; its centre and entire chest stay covered.
        for (unsigned y = 228; y < 252; ++y) for (unsigned x = 340; x < 360; ++x) pixels[y*640+x] = sampleAt(38);
        D3D11_TEXTURE2D_DESC desc{}; desc.Width = 640; desc.Height = 480; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R32_TYPELESS; desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        const D3D11_SUBRESOURCE_DATA data{pixels.data(),640*sizeof(float),0};
        ID3D11Texture2D* texture{};
        check(SUCCEEDED(host.device->CreateTexture2D(&desc,&data,&texture)),"Partial-cover depth texture failed.");
        D3D11_DEPTH_STENCIL_VIEW_DESC vd{}; vd.Format = DXGI_FORMAT_D32_FLOAT; vd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        ID3D11DepthStencilView* view{};
        check(SUCCEEDED(host.device->CreateDepthStencilView(texture,&vd,&view)),"Partial-cover depth view failed.");
        cs2::SceneDepth depth; depth.expect(host.device,640,480); depth.observe(host.context,view);

        auto lowDesc = desc; lowDesc.Width = 320; lowDesc.Height = 240;
        ID3D11Texture2D* lowTexture{}; ID3D11DepthStencilView* lowView{};
        check(SUCCEEDED(host.device->CreateTexture2D(&lowDesc,nullptr,&lowTexture)) &&
            SUCCEEDED(host.device->CreateDepthStencilView(lowTexture,&vd,&lowView)),"Effect-pass depth fixture failed.");
        host.context->ClearDepthStencilView(lowView,D3D11_CLEAR_DEPTH,sampleAt(20),0);
        depth.observe(host.context,lowView);
        check(depth.snapshot(host.context,matrix),"Partial-cover depth snapshot failed.");
        const cs2::AimTarget head{{320,240},{0,0,40},1,0,0};
        cs2::AimTarget exposed;
        check(depth.findVisible(head,exposed) && exposed.joint == 0 && exposed.pawn == 1 && exposed.screen.x >= 340 &&
            exposed.screen.x < 360 && exposed.screen.y >= 228 && exposed.screen.y < 252 && exposed.world.x > 0,
            "An exposed selected head edge was rejected or replaced by a covered aim point/effect-pass depth.");
        cs2::Point projected;
        check(cs2::project(exposed.world,matrix,640,480,projected) && std::abs(projected.x-exposed.screen.x) < 0.01f &&
            std::abs(projected.y-exposed.screen.y) < 0.01f,"Resolved aim world and screen points disagree.");
        cs2::Frame frame; frame.matrix = matrix; frame.team = 2; frame.localAlive = true;
        cs2::Player player; player.pawn = 1; player.team = 3; player.health = player.maxHealth = 100;
        player.metres = 10; player.hasPose = true; player.pose.fill({0,-12,40}); player.pose[0] = head.world;
        frame.players.push_back(player);
        cs2::Settings settings; settings.aim.enabled = true;
        const auto resolve = [&](cs2::AimTarget& candidate) {
            cs2::AimTarget point;
            if (!depth.findTrackable(candidate,point) || point.score > static_cast<float>(settings.aim.fov*settings.aim.fov)) return false;
            candidate = point; return true;
        };
        cs2::AimTarget selected;
        check(cs2::chooseAimTarget(cs2::aimCandidates(frame,settings,640,480),true,resolve,selected) &&
            selected.joint == 0 && selected.screen.x >= 340,"Head-only selection did not aim at the exposed head edge.");
        check(cs2::chooseTrackingTarget(cs2::aimCandidates(frame,settings,640,480),true,depth.available(),resolve,selected) ==
            cs2::AimTracking::Visible && selected.joint == 0 && selected.screen.x >= 340,
            "Tracking preference did not preserve the resolved visible edge.");
        settings.aim.fov = 10;
        check(!cs2::chooseAimTarget(cs2::aimCandidates(frame,settings,640,480),true,resolve,selected),
            "Resolving an exposed edge moved assistance outside its configured aim radius.");
        settings.aim.fov = 120; settings.aim.parts = 4;
        check(!cs2::chooseAimTarget(cs2::aimCandidates(frame,settings,640,480),true,resolve,selected),
            "An exposed unselected head allowed aiming at a covered selected chest.");
        check(cs2::chooseTrackingTarget(cs2::aimCandidates(frame,settings,640,480),true,depth.available(),resolve,selected) ==
            cs2::AimTracking::None && selected.pawn == 0,
            "A covered selected chest kept tracking because an unselected head was exposed.");
        check(cs2::chooseTrackingTarget(cs2::aimTrackingCandidates(frame,settings,640,480),true,depth.available(),resolve,selected) ==
            cs2::AimTracking::Visible && selected.pawn == player.pawn && selected.joint == 0 && !selected.preferred && selected.screen.x >= 340,
            "A covered preferred chest stopped tracking a partially exposed enemy instead of using its visible head.");
        depth.classify(frame,settings);
        check(frame.players[0].visibility == cs2::Visibility::Visible,
            "ESP visibility incorrectly depended on aim body selection or activation.");
        settings.aim.parts = 5;
        check(cs2::chooseAimTarget(cs2::aimCandidates(frame,settings,640,480),true,resolve,selected) && selected.joint == 0,
            "Multiple body selections did not skip the covered chest.");
        depth.finish(); depth.classify(frame,settings);
        check(frame.players[0].visibility == cs2::Visibility::Unknown && !depth.available(),
            "Missing current-frame depth reused an old visibility color.");
        check(cs2::chooseTrackingTarget(cs2::aimCandidates(frame,settings,640,480),true,depth.available(),resolve,selected) ==
            cs2::AimTracking::None && selected.pawn == 0,"Losing current-frame depth retained a target.");
        host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,sampleAt(20),0); depth.observe(host.context,view);
        check(depth.snapshot(host.context,matrix),"Covered scene snapshot failed.");
        depth.classify(frame,settings);
        check(frame.players[0].visibility == cs2::Visibility::Occluded &&
            !cs2::chooseAimTarget(cs2::aimCandidates(frame,settings,640,480),true,resolve,selected),
            "A fully covered enemy was visible or aimable.");
        check(cs2::chooseTrackingTarget(cs2::aimCandidates(frame,settings,640,480),true,depth.available(),resolve,selected) ==
            cs2::AimTracking::None && selected.pawn == 0,
            "A fully covered selected head was still tracked.");
        check(cs2::chooseTrackingTarget(cs2::aimTrackingCandidates(frame,settings,640,480),true,depth.available(),resolve,selected) ==
            cs2::AimTracking::None && selected.pawn == 0,"Whole-body fallback tracked an enemy with no exposed body surface.");
        settings.aim.parts = 1;
        for (const bool limbOnly : {false,true}) {
            depth.finish();
            std::fill(pixels.begin(),pixels.end(),sampleAt(20));
            if (limbOnly) {
                frame.players[0].pose[7] = {8,0,40}; frame.players[0].pose[8] = {16,0,40}; frame.players[0].pose[9] = {16,-8,40};
                for (unsigned y = 238; y < 242; ++y) for (unsigned x = 414; x < 418; ++x) pixels[y*640+x] = sampleAt(38);
            } else pixels[240*640+355] = sampleAt(39.5f);
            const D3D11_SUBRESOURCE_DATA partial{pixels.data(),640*sizeof(float),0};
            ID3D11Texture2D* content{};
            check(SUCCEEDED(host.device->CreateTexture2D(&desc,&partial,&content)),"Small exposed-surface fixture failed.");
            host.context->CopyResource(texture,content); cs2::release(content); depth.observe(host.context,view);
            check(depth.snapshot(host.context,matrix),"Small exposed-surface snapshot failed.");
            check(cs2::chooseTrackingTarget(cs2::aimTrackingCandidates(frame,settings,640,480),true,depth.available(),resolve,selected) ==
                cs2::AimTracking::Visible && selected.pawn == player.pawn &&
                (limbOnly ? !selected.preferred && selected.joint == 8 && selected.screen.x >= 414 && selected.screen.x < 418 :
                    selected.preferred && selected.joint == 0 && selected.screen.x >= 355 && selected.screen.x < 356),
                 "A thin head edge or exposed limb between covered joints did not keep the partially visible enemy trackable.");
            depth.classify(frame,settings);
             check(frame.players[0].visibility == cs2::Visibility::Visible,
                 "An exposed head edge or mid-limb surface was not classified as visible.");
        }
        for (const float clear : {0.0f,1.0f}) {
            depth.finish(); host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,clear,0); depth.observe(host.context,view);
            check(depth.snapshot(host.context,matrix),"Empty depth fixture could not be read.");
            depth.classify(frame,settings);
            check(frame.players[0].visibility == cs2::Visibility::Unknown && !depth.visible(head),
                "An empty depth sample guessed visibility instead of leaving it unknown.");
        }
        frame.players[0].pose.fill({1000,0,40}); depth.classify(frame,settings);
        check(frame.players[0].visibility == cs2::Visibility::Unknown,"Off-screen body samples were marked visible.");
        frame.players[0].hasPose = false; depth.classify(frame,settings);
        check(frame.players[0].visibility == cs2::Visibility::Unknown,"Missing pose data guessed scene visibility.");
        depth.reset(); cs2::release(lowView); cs2::release(lowTexture); cs2::release(view); cs2::release(texture);
    }
}
void partialPlayerTracking(Host& host) {
    ID3D11DeviceContext1* modern{};
    check(SUCCEEDED(host.context->QueryInterface(__uuidof(ID3D11DeviceContext1),reinterpret_cast<void**>(&modern))),
        "Crosshair-path depth fixtures require Direct3D 11.1 rectangular clears.");
    Fixture fixture;
    cs2::Game game; game.configure(fixture.offsets);
    std::string error;
    put(fixture.client,fixture.offsets.viewAngles,std::array<float,2>{-90,0});
    const HWND foreground = GetForegroundWindow();
    check(foreground != nullptr,"Crosshair-path input fixture has no foreground window.");
    enum class Cover { None, Crosshair, Between, Behind, Player, Background, Sky, Partial };
    const Cover sequence[] = {Cover::None,Cover::Crosshair,Cover::Partial,Cover::Between,Cover::Partial,
        Cover::Behind,Cover::Player,Cover::Partial,Cover::Background,Cover::Sky,Cover::None};
    for (const bool reversed : {false,true}) for (const unsigned width : {320U,640U}) for (const unsigned samples : {1U,4U}) {
        const unsigned height = width*3/4;
        const auto matrix = depthMatrix(reversed);
        const auto sampleAt = [&](float z) { return (matrix[10]*z+matrix[11])/z; };
        D3D11_TEXTURE2D_DESC desc{}; desc.Width = width; desc.Height = height; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R32_TYPELESS; desc.SampleDesc.Count = samples; desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ID3D11Texture2D* texture{}, *effect{};
        check(SUCCEEDED(host.device->CreateTexture2D(&desc,nullptr,&texture)) &&
            SUCCEEDED(host.device->CreateTexture2D(&desc,nullptr,&effect)),"Crosshair-path textures failed.");
        D3D11_DEPTH_STENCIL_VIEW_DESC vd{}; vd.Format = DXGI_FORMAT_D32_FLOAT;
        vd.ViewDimension = samples == 1 ? D3D11_DSV_DIMENSION_TEXTURE2D : D3D11_DSV_DIMENSION_TEXTURE2DMS;
        ID3D11DepthStencilView* view{}, *effectView{};
        check(SUCCEEDED(host.device->CreateDepthStencilView(texture,&vd,&view)) &&
            SUCCEEDED(host.device->CreateDepthStencilView(effect,&vd,&effectView)),"Crosshair-path depth views failed.");
        cs2::SceneDepth depth; depth.expect(host.device,640,480);
        depth.cleared(view,D3D11_CLEAR_DEPTH,reversed ? 0.0f : 1.0f);
        const auto rectangle = [&](const D3D11_RECT& area, float value) {
            const FLOAT color[] = {value,0,0,0};
            modern->ClearView(view,color,&area,1);
        };
        for (const cs2::Point direction : {cs2::Point{12,0},{-12,0},{0,12},{0,-12},{12,12},{12,-12},{-12,12},{-12,-12}}) {
            cs2::Frame frame; frame.matrix = matrix; frame.localAlive = true; frame.localPawn = fixture.localPawn;
            cs2::AimTarget target{{},{direction.x,direction.y,40},fixture.enemyPawn,0,0};
            check(cs2::project(target.world,matrix,640,480,target.screen),"Crosshair-path target projection failed.");
            const float dx = target.screen.x-320, dy = target.screen.y-240;
            target.score = dx*dx+dy*dy;
            const LONG targetX = static_cast<LONG>(target.screen.x*width/640), targetY = static_cast<LONG>(target.screen.y*height/480);
            const LONG centreX = static_cast<LONG>(width/2), centreY = static_cast<LONG>(height/2);
            // Cover the whole 4.5-unit head volume, including its outer visibility probes.
            const LONG pad = static_cast<LONG>(width/16);
            const D3D11_RECT player{targetX-pad,targetY-pad,targetX+pad+1,targetY+pad+1};
            const D3D11_RECT crosshair{centreX-2,centreY-2,centreX+3,centreY+3};
            const LONG middleX = (centreX+targetX)/2, middleY = (centreY+targetY)/2;
            const D3D11_RECT between = std::abs(dx) >= std::abs(dy) ?
                D3D11_RECT{middleX,0,middleX+1,static_cast<LONG>(height)} :
                D3D11_RECT{0,middleY,static_cast<LONG>(width),middleY+1};
            cs2::AimSettings settings; settings.enabled = settings.toggle = true;
            cs2::AimActivation activation;
            activation.update(settings,false,true);
            check(activation.update(settings,true,true),"Crosshair-path fixture failed to latch Toggle mode.");
            cs2::AimMotion motion;
            for (const auto cover : sequence) {
                depth.finish();
                host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,sampleAt(70),0);
                if (cover != Cover::Background) rectangle(player,sampleAt(38));
                if (cover == Cover::Crosshair) rectangle(crosshair,sampleAt(20));
                if (cover == Cover::Between) rectangle(between,sampleAt(20));
                if (cover == Cover::Behind) rectangle(between,sampleAt(60));
                if (cover == Cover::Player) rectangle(player,sampleAt(20));
                if (cover == Cover::Partial) {
                    rectangle({player.left,player.top,targetX+1,player.bottom},sampleAt(20));
                    rectangle(crosshair,sampleAt(20));
                }
                if (cover == Cover::Sky) rectangle(crosshair,reversed ? 0.0f : 1.0f);
                // A later equal-sized effect includes the player but omits every wall.
                host.context->ClearDepthStencilView(effectView,D3D11_CLEAR_DEPTH,sampleAt(38),0);
                depth.observe(host.context,view); depth.observe(host.context,effectView);
                check(depth.snapshot(host.context,matrix),"Crosshair-path scene snapshot failed.");
                const bool expected = cover != Cover::Player;
                cs2::AimTarget selected;
                const auto tracking = cs2::chooseTrackingTarget({target},true,depth.available(),[&](cs2::AimTarget& candidate) {
                    cs2::AimTarget exposed;
                    if (!depth.findTrackable(candidate,exposed)) return false;
                    candidate = exposed; return true;
                },selected);
                const bool correct = expected ? tracking == cs2::AimTracking::Visible && selected.pawn == fixture.enemyPawn :
                    tracking == cs2::AimTracking::None && selected.pawn == 0;
                if (!correct) {
                    cs2::AimTarget body;
                    std::fprintf(stderr,"Crosshair fixture: reversed=%d width=%u samples=%u direction=(%.0f,%.0f) cover=%u expected=%d tracking=%u bodyVisible=%d\n",
                        reversed,width,samples,direction.x,direction.y,static_cast<unsigned>(cover),expected,
                        static_cast<unsigned>(tracking),depth.findVisible(target,body));
                }
                check(correct,
                    "Partial cover or farther scenery stopped tracking an exposed enemy, or full cover allowed tracking.");
                const auto before = mouseInputCalls;
                check(activation.update(settings,false,true) && activation.latched(),"Cover or a missing target cleared Toggle mode.");
                if (tracking != cs2::AimTracking::None) {
                    check(game.assist(fixture.client,frame,selected,motion,640,480,3,1.0/120,foreground,
                        error,&captureMouseInput),"An exposed enemy surface failed to submit mouse input.");
                } else motion.reset();
                check(mouseInputCalls == before+(expected ? 1U : 0U),"Covered tracking submitted input, or clear tracking did not resume.");
                if (cover == Cover::Crosshair || cover == Cover::Between) {
                    cs2::AimTarget exposed;
                    check(depth.findVisible(target,exposed),"Crosshair cover incorrectly changed the exposed player's ESP visibility.");
                }
            }
            depth.finish();
            check(!depth.snapshot(host.context,matrix) && activation.update(settings,false,true),
                "Missing scene depth changed Toggle mode or reused a previous frame.");
            cs2::AimTarget absent;
            check(!depth.findTrackable(target,absent) && absent.pawn == 0,"Missing scene depth retained a trackable target.");
            check(!activation.update(settings,true,true) && !activation.latched(),"User input could not turn Toggle mode off while tracking was paused.");
        }
        depth.reset(); cs2::release(effectView); cs2::release(view); cs2::release(effect); cs2::release(texture);
    }
    cs2::release(modern);
}
void sceneDepthReuse(Host& host) {
    // Read from the running client's camera: near 6.5, far approximately 25,737, translated/rotated view.
    const std::array<float,16> camera{0.592655957f,-0.459629357f,-1.239224E-9f,236.251129f,
        -0.0308872722f,-0.0398267172f,1.33238077f,-82.258194f,
        0.612555742f,0.789842546f,0.03780977f,-69.52537f,
        0.612401068f,0.789643049f,0.0378002226f,-63.0078125f};
    cs2::Vec3 eye;
    check(cs2::cameraOrigin(camera,eye),"The live-camera regression fixture could not reconstruct its eye.");
    const cs2::Vec3 forward{camera[12],camera[13],camera[14]};
    const auto world = [&](float units) { return cs2::Vec3{eye.x+forward.x*units,eye.y+forward.y*units,eye.z+forward.z*units}; };
    const D3D11_VIEWPORT viewport{64,48,512,384,0.15f,0.85f};
    D3D11_DEPTH_STENCIL_DESC disabledDesc{}; disabledDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    ID3D11DepthStencilState* disabled{};
    check(SUCCEEDED(host.device->CreateDepthStencilState(&disabledDesc,&disabled)),"Depth-write-disabled effect fixture failed.");
    for (const bool deferred : {false,true}) for (const bool reversed : {false,true}) for (const unsigned samples : {1U,4U})
        for (const bool unbindFirst : {false,true}) {
        ID3D11DeviceContext* context = host.context;
        if (deferred) check(SUCCEEDED(host.device->CreateDeferredContext(0,&context)),"Depth-reuse deferred context failed.");
        ID3D11DeviceContext1* modern{};
        check(SUCCEEDED(context->QueryInterface(__uuidof(ID3D11DeviceContext1),reinterpret_cast<void**>(&modern))),
            "Depth-reuse rectangular clear context failed.");
        D3D11_TEXTURE2D_DESC desc{}; desc.Width = 640; desc.Height = 480; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R32_TYPELESS; desc.SampleDesc.Count = samples; desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ID3D11Texture2D* texture{};
        check(SUCCEEDED(host.device->CreateTexture2D(&desc,nullptr,&texture)),"Depth-reuse source texture failed.");
        D3D11_DEPTH_STENCIL_VIEW_DESC vd{}; vd.Format = DXGI_FORMAT_D32_FLOAT;
        vd.ViewDimension = samples == 1 ? D3D11_DSV_DIMENSION_TEXTURE2D : D3D11_DSV_DIMENSION_TEXTURE2DMS;
        ID3D11DepthStencilView* view{};
        check(SUCCEEDED(host.device->CreateDepthStencilView(texture,&vd,&view)),"Depth-reuse source view failed.");
        cs2::SceneDepth depth; depth.expect(host.device,640,480);
        cs2::AimSettings activationSettings; activationSettings.enabled = activationSettings.toggle = true;
        cs2::AimActivation activation; activation.update(activationSettings,false,true); activation.update(activationSettings,true,true);
        const auto sampleAt = [&](float units) {
            const auto point = world(units);
            const float w = camera[12]*point.x+camera[13]*point.y+camera[14]*point.z+camera[15];
            const float z = camera[8]*point.x+camera[9]*point.y+camera[10]*point.z+camera[11];
            return viewport.MinDepth+(viewport.MaxDepth-viewport.MinDepth)*(reversed ? 1-z/w : z/w);
        };
        const auto rectangle = [&](const D3D11_RECT& area, float value) {
            const FLOAT color[] = {value,0,0,0}; modern->ClearView(view,color,&area,1);
        };
        const cs2::AimTarget target{{320,240},world(600),1,0,0};
        for (const bool covered : {false,true,false}) {
            depth.finish();
            context->RSSetViewports(1,&viewport); depth.viewport(context,1,&viewport);
            context->OMSetDepthStencilState(nullptr,0); depth.depthState(context,nullptr);
            depth.observe(context,view);
            // The initial clear follows binding; it must not preserve unrendered or stale data.
            depth.cleared(view,D3D11_CLEAR_DEPTH,reversed ? 0.0f : 1.0f,context);
            context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,reversed ? 0.0f : 1.0f,0);
            rectangle({64,48,576,432},sampleAt(1200));
            rectangle({64,280,576,432},sampleAt(80)); // Foreground wall below the exposed enemy.
            if (covered) rectangle({304,224,336,256},sampleAt(80));
            for (int i = 0; i < 4; ++i) depth.draw(context);
            auto effectViewport = viewport; effectViewport.MinDepth = 0; effectViewport.MaxDepth = 1;
            context->RSSetViewports(1,&effectViewport); depth.viewport(context,1,&effectViewport);
            depth.draw(context);
            if (unbindFirst) depth.observe(context,nullptr,false);
            // Later weapon/effect work reuses the exact same texture with a different depth convention.
            depth.cleared(view,D3D11_CLEAR_DEPTH,reversed ? 1.0f : 0.0f,context);
            context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,reversed ? 1.0f : 0.0f,0);
            if (unbindFirst) depth.observe(context,view);
            rectangle({0,0,640,480},sampleAt(80));
            context->OMSetDepthStencilState(samples == 1 ? disabled : nullptr,0);
            depth.depthState(context,samples == 1 ? disabled : nullptr);
            for (unsigned i = 0; i < (samples == 1 ? 8U : 1U); ++i) depth.draw(context);
            depth.observe(context,nullptr,false);
            ID3D11CommandList* commands{};
            if (deferred) {
                check(SUCCEEDED(context->FinishCommandList(FALSE,&commands)),"Depth-reuse deferred command list failed.");
                host.context->ExecuteCommandList(commands,TRUE);
            }
            check(depth.snapshot(host.context,camera),"Preserved scene depth could not be read after reuse.");
            check(depth.status().find("preserved (5 draws)") != std::string::npos &&
                depth.status().find(reversed ? "reversed Z" : "normal Z") != std::string::npos,
                "A later effect or its depth convention replaced the completed world pass.");
            cs2::AimTarget selected;
            check(covered ? !depth.findTrackable(target,selected) && selected.pawn == 0 :
                depth.findTrackable(target,selected) && selected.pawn == 1,
                "A foreground wall away from the target, deeper scenery, a reused buffer or viewport range incorrectly changed visibility.");
            check(activation.update(activationSettings,false,true) && activation.latched(),"A depth-reuse or full-cover pause cleared Toggle mode.");
            cs2::release(commands);
        }
        depth.reset(); cs2::release(view); cs2::release(texture); cs2::release(modern);
        if (deferred) cs2::release(context);
    }
    cs2::release(disabled);
    host.context->OMSetDepthStencilState(nullptr,0);
    const D3D11_VIEWPORT full{0,0,640,480,0,1}; host.context->RSSetViewports(1,&full);
}
void saveBodyPreview(const std::wstring& path, const D3D11_MAPPED_SUBRESOURCE& mapped) {
    FILE* file = _wfopen(path.c_str(),L"wb");
    check(file != nullptr,"Body preview file could not be opened.");
    BITMAPFILEHEADER header{}; header.bfType = 0x4D42; header.bfOffBits = sizeof(header)+sizeof(BITMAPINFOHEADER);
    header.bfSize = header.bfOffBits+640*480*4;
    BITMAPINFOHEADER info{}; info.biSize = sizeof(info); info.biWidth = 640; info.biHeight = -480;
    info.biPlanes = 1; info.biBitCount = 32; info.biCompression = BI_RGB;
    std::fwrite(&header,1,sizeof(header),file); std::fwrite(&info,1,sizeof(info),file);
    std::array<std::uint8_t,640*4> row{};
    for (unsigned y = 0; y < 480; ++y) {
        std::memcpy(row.data(),static_cast<const std::uint8_t*>(mapped.pData)+y*mapped.RowPitch,row.size());
        for (unsigned x = 0; x < 640; ++x) std::swap(row[x*4],row[x*4+2]);
        std::fwrite(row.data(),1,row.size(),file);
    }
    std::fclose(file);
}
void rendering(Host& host, const std::wstring& root) {
    cs2::Renderer renderer;
    check(renderer.initialize(host.chain),"D3D11 overlay shader/font initialization failed.");
    ID3D11Texture2D* buffer{};
    check(SUCCEEDED(host.chain->GetBuffer(0,__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&buffer))),"Test backbuffer failed.");
    ID3D11RenderTargetView* target{};
    check(SUCCEEDED(host.device->CreateRenderTargetView(buffer,nullptr,&target)),"Test render target failed.");
    const FLOAT black[] = {0,0,0,1}; host.context->ClearRenderTargetView(target,black);
    ID3D11Buffer* outputBuffer{};
    D3D11_BUFFER_DESC outputDesc{}; outputDesc.ByteWidth = 256; outputDesc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    check(SUCCEEDED(host.device->CreateBuffer(&outputDesc,nullptr,&outputBuffer)),"Test output buffer failed.");
    ID3D11UnorderedAccessView* unordered{};
    D3D11_UNORDERED_ACCESS_VIEW_DESC view{}; view.Format = DXGI_FORMAT_R32_UINT;
    view.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; view.Buffer.NumElements = 64;
    check(SUCCEEDED(host.device->CreateUnorderedAccessView(outputBuffer,&view,&unordered)),"Test output view failed.");
    const UINT initial = UINT(-1);
    host.context->OMSetRenderTargetsAndUnorderedAccessViews(1,&target,nullptr,1,1,&unordered,&initial);
    ID3D11Predicate* predicate{};
    const D3D11_QUERY_DESC query{D3D11_QUERY_OCCLUSION_PREDICATE,0};
    check(SUCCEEDED(host.device->CreatePredicate(&query,&predicate)),"Test predicate failed.");
    host.context->SetPredication(predicate,FALSE);
    ID3D11Buffer* gameConstants{};
    D3D11_BUFFER_DESC constantDesc{};
    constantDesc.ByteWidth = 32; constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    check(SUCCEEDED(host.device->CreateBuffer(&constantDesc,nullptr,&gameConstants)),"Test pixel constants failed.");
    host.context->PSSetConstantBuffers(0,1,&gameConstants);
    host.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    const D3D11_VIEWPORT viewport{4,6,400,300,0,1}; host.context->RSSetViewports(1,&viewport);
    renderer.begin(640,480); renderer.rect(100,100,100,80,{1,0,0,1}); renderer.text(30,30,"Native font / Built by Olivia",{1,1,1,1});
    check(renderer.flush(host.chain),"D3D11 overlay draw failed.");
    D3D11_PRIMITIVE_TOPOLOGY topology{}; host.context->IAGetPrimitiveTopology(&topology);
    check(topology == D3D11_PRIMITIVE_TOPOLOGY_LINELIST,"Game topology was not restored.");
    UINT count = 1; D3D11_VIEWPORT restored{}; host.context->RSGetViewports(&count,&restored);
    check(count == 1 && restored.TopLeftX == 4 && restored.Width == 400,"Game viewport was not restored.");
    ID3D11RenderTargetView* restoredTarget{}; host.context->OMGetRenderTargets(1,&restoredTarget,nullptr);
    check(restoredTarget == target,"Game render target was not restored."); cs2::release(restoredTarget);
    ID3D11UnorderedAccessView* restoredOutput{};
    host.context->OMGetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,1,1,&restoredOutput);
    check(restoredOutput == unordered,"Game output UAV was not restored."); cs2::release(restoredOutput);
    ID3D11Predicate* restoredPredicate{}; BOOL predicateValue{};
    host.context->GetPredication(&restoredPredicate,&predicateValue);
    check(restoredPredicate == predicate && predicateValue == FALSE,"Game draw predicate was not restored.");
    cs2::release(restoredPredicate); host.context->SetPredication(nullptr,FALSE);
    cs2::release(predicate);
    D3D11_TEXTURE2D_DESC desc{}; buffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* staging{};
    check(SUCCEEDED(host.device->CreateTexture2D(&desc,nullptr,&staging)),"Readback texture failed.");
    host.context->CopyResource(staging,buffer);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check(SUCCEEDED(host.context->Map(staging,0,D3D11_MAP_READ,0,&mapped)),"Overlay GPU readback failed.");
    const auto* pixel = static_cast<std::uint8_t*>(mapped.pData)+120*mapped.RowPitch+120*4;
    check(pixel[0] > 240 && pixel[1] < 10 && pixel[2] < 10,"Overlay pixels were not drawn into the game's buffer.");
    host.context->Unmap(staging,0);
    const cs2::Frame glowFrame{std::array<float,16>{0.005f,0,0,0,0,0,0.01f,0,0,0,1,0,0,0,0,1},2,{}};
    cs2::Player glowPlayer;
    glowPlayer.team = 3; glowPlayer.origin = {0,0,0}; glowPlayer.mins = {-16,-16,0}; glowPlayer.maxs = {16,16,72};
    glowPlayer.hasPose = true;
    glowPlayer.pose = {{{0,0,66},{0,0,60},{0,0,52},{0,0,36},{-8,0,55},{-14,0,44},{-12,0,34},
        {8,0,55},{14,0,44},{12,0,34},{-5,0,34},{-5,0,18},{-5,0,2},{5,0,34},{5,0,18},{5,0,2}}};
    auto visibleFrame = glowFrame;
    visibleFrame.players.push_back(glowPlayer);
    visibleFrame.players[0].visibility = cs2::Visibility::Occluded;
    cs2::Settings glowSettings;
    glowSettings.boxes = glowSettings.names = glowSettings.health = glowSettings.distances = false;
    glowSettings.spottingColors = false; glowSettings.maxDistance = 0;
    host.context->ClearRenderTargetView(target,black);
    renderer.begin(640,480); renderer.frame(visibleFrame,glowSettings);
    check(renderer.flush(host.chain),"Layered body glow draw failed.");
    host.context->CopyResource(staging,buffer);
    check(SUCCEEDED(host.context->Map(staging,0,D3D11_MAP_READ,0,&mapped)),"Body glow readback failed.");
    std::size_t bodyPixels{}, coloredHaloPixels{}, whiteSkeletonPixels{}, shadedPixels{}, brightPixels{};
    for (int y = 35; y < 280; ++y) for (int x = 240; x < 400; ++x) {
        const auto* sample = static_cast<const std::uint8_t*>(mapped.pData)+static_cast<std::size_t>(y)*mapped.RowPitch+x*4;
        if (sample[0] > 95 && sample[1] < sample[0]/2 && sample[2] < sample[0]/2) ++bodyPixels;
        if (sample[0] > 8 && sample[0] < 95 && sample[0] > sample[1]*2 && sample[0] > sample[2]*2) ++coloredHaloPixels;
        if (sample[0] > 110 && sample[1] > 110 && sample[2] > 110) ++whiteSkeletonPixels;
        if (sample[0] > 110 && sample[0] < 175) ++shadedPixels;
        if (sample[0] > 200 && sample[1] < 90 && sample[2] < 90) ++brightPixels;
    }
    check(bodyPixels > 100,"Body glow lost its saturated body fill.");
    check(shadedPixels > 100 && brightPixels > 100,"Body glow lost its surface shading or bright highlights.");
    check(coloredHaloPixels > 100,"Body glow lost its tinted outer bloom.");
    check(whiteSkeletonPixels == 0,"Body glow still draws a white skeleton over the body fill.");
    for (int y = 122; y < 146; ++y) for (int x = 316; x <= 324; ++x) {
        const auto* sample = static_cast<const std::uint8_t*>(mapped.pData)+static_cast<std::size_t>(y)*mapped.RowPitch+x*4;
        check(sample[0] > 70,"Body glow has a gap through the filled torso silhouette.");
    }
    saveBodyPreview(join(root,L"build\\internal\\body-glow-covered-preview.bmp"),mapped);
    host.context->Unmap(staging,0);
    ID3D11Buffer* restoredConstants{};
    host.context->PSGetConstantBuffers(0,1,&restoredConstants);
    check(restoredConstants == gameConstants,"Body shader did not restore the game's pixel constants.");
    cs2::release(restoredConstants);
    glowSettings.spottingColors = true;
    for (const auto visibility : {cs2::Visibility::Visible,cs2::Visibility::Occluded,cs2::Visibility::Unknown}) {
        visibleFrame.players[0].visibility = visibility;
        host.context->ClearRenderTargetView(target,black);
        renderer.begin(640,480); renderer.frame(visibleFrame,glowSettings);
        check(renderer.flush(host.chain),"Visibility-colored glow did not draw.");
        host.context->CopyResource(staging,buffer);
        check(SUCCEEDED(host.context->Map(staging,0,D3D11_MAP_READ,0,&mapped)),"Visibility-colored glow readback failed.");
        const auto* centre = static_cast<const std::uint8_t*>(mapped.pData)+82*mapped.RowPitch+320*4;
        const auto* side = centre+4*4;
        check(std::abs(static_cast<int>(centre[0])-side[0]) < 65 && std::abs(static_cast<int>(centre[1])-side[1]) < 65,
            "Overlapping silhouette parts draw an abrupt skeleton stripe.");
        if (visibility == cs2::Visibility::Visible) {
            check(centre[1] > centre[0]*2 && centre[1] > centre[2],"Exposed enemy glow was not green.");
            saveBodyPreview(join(root,L"build\\internal\\body-glow-visible-preview.bmp"),mapped);
        } else if (visibility == cs2::Visibility::Occluded)
            check(centre[0] > centre[1]*2 && centre[0] > centre[2]*2,"Covered enemy glow was not red.");
        else check(std::abs(static_cast<int>(centre[0])-centre[1]) < 15 && std::abs(static_cast<int>(centre[1])-centre[2]) < 15,
            "Unavailable scene visibility was not neutral grey.");
        host.context->Unmap(staging,0);
    }
    glowSettings.spottingColors = false;
    for (const auto visibility : {cs2::Visibility::Visible,cs2::Visibility::Occluded}) {
        visibleFrame.players[0].visibility = visibility;
        host.context->ClearRenderTargetView(target,black);
        renderer.begin(640,480); renderer.frame(visibleFrame,glowSettings);
        check(renderer.flush(host.chain),"Visibility-only body glow draw failed.");
        host.context->CopyResource(staging,buffer);
        check(SUCCEEDED(host.context->Map(staging,0,D3D11_MAP_READ,0,&mapped)),"Visibility-only body glow readback failed.");
        const auto* centre = static_cast<const std::uint8_t*>(mapped.pData)+82*mapped.RowPitch+320*4;
        if (visibility == cs2::Visibility::Visible)
            check(centre[1] > centre[0]*2 && centre[1] > centre[2],"Visible body glow lost green when ESP visibility colors were off.");
        else check(centre[0] > centre[1]*2 && centre[0] > centre[2]*2,"Occluded body glow lost red when ESP visibility colors were off.");
        host.context->Unmap(staging,0);
    }
    glowSettings = cs2::Settings{}; glowSettings.maxDistance = 0; glowSettings.aim.enabled = true;
    visibleFrame.players[0].health = visibleFrame.players[0].maxHealth = 100;
    visibleFrame.players[0].name = "Wall check fixture"; visibleFrame.players[0].metres = 10;
    for (const bool colors : {false,true}) for (const bool teammate : {false,true}) {
        glowSettings.spottingColors = colors; glowSettings.teammates = true;
        visibleFrame.players[0].team = teammate ? visibleFrame.team : 3;
        for (const cs2::Visibility visibility : {cs2::Visibility::Visible,cs2::Visibility::Occluded,
            cs2::Visibility::Unknown,cs2::Visibility::Visible}) for (unsigned mode = 0; mode < 3; ++mode) {
            visibleFrame.players[0].visibility = visibility;
            glowSettings.aim.enabled = mode != 2; glowSettings.aim.wallCheck = mode != 1;
            host.context->ClearRenderTargetView(target,black);
            renderer.begin(640,480); renderer.frame(visibleFrame,glowSettings);
            // An invisible marker keeps flush valid when wall check suppresses the whole player.
            renderer.rect(0,0,1,1,{0,0,0,1});
            check(renderer.flush(host.chain),"Wall-check overlay draw failed.");
            host.context->CopyResource(staging,buffer);
            check(SUCCEEDED(host.context->Map(staging,0,D3D11_MAP_READ,0,&mapped)),"Wall-check overlay readback failed.");
            std::size_t drawnPixels = 0;
            for (unsigned y = 0; y < 480; ++y) for (unsigned x = 0; x < 640; ++x) {
                const auto* sample = static_cast<const std::uint8_t*>(mapped.pData)+y*mapped.RowPitch+x*4;
                if (sample[0] || sample[1] || sample[2]) ++drawnPixels;
            }
            host.context->Unmap(staging,0);
             check(drawnPixels > 100,
                 "Aim Helper wall check incorrectly changed ESP rendering.");
        }
    }
    cs2::release(staging); cs2::release(buffer);
    ID3D11UnorderedAccessView* noOutput{};
    host.context->OMSetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,1,1,&noOutput,&initial);
    cs2::release(unordered); cs2::release(outputBuffer); cs2::release(target);
    ID3D11Buffer* noConstants{};
    host.context->PSSetConstantBuffers(0,1,&noConstants);
    cs2::release(gameConstants);
    check(SUCCEEDED(host.chain->ResizeBuffers(0,800,600,DXGI_FORMAT_UNKNOWN,0)),"Overlay retained a backbuffer across resize.");
    renderer.begin(800,600); renderer.menu(cs2::Settings{},cs2::MenuState{},"Native fixture ready","Aim paused / close the menu.");
    check(renderer.flush(host.chain),"Overlay draw after resize failed.");
    renderer.reset();
}
void menuPreview(Host& host, const std::wstring& root) {
    check(SUCCEEDED(host.chain->ResizeBuffers(0,960,640,DXGI_FORMAT_UNKNOWN,0)),"Native preview resize failed.");
    cs2::Renderer renderer;
    check(renderer.initialize(host.chain),"Native preview renderer failed.");
    ID3D11Texture2D* buffer{};
    check(SUCCEEDED(host.chain->GetBuffer(0,__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&buffer))),"Native preview backbuffer failed.");
    ID3D11RenderTargetView* target{};
    check(SUCCEEDED(host.device->CreateRenderTargetView(buffer,nullptr,&target)),"Native preview target failed.");
    D3D11_TEXTURE2D_DESC description{}; buffer->GetDesc(&description);
    description.Usage = D3D11_USAGE_STAGING; description.BindFlags = 0; description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* staging{};
    check(SUCCEEDED(host.device->CreateTexture2D(&description,nullptr,&staging)),"Native preview readback failed.");
    cs2::Settings settings; settings.aim.enabled = true;
    for (const bool aim : {true,false}) {
        const FLOAT clear[] = {0.11f,0.13f,0.14f,1}; host.context->ClearRenderTargetView(target,clear);
        cs2::MenuState state; state.aimPage = aim;
        renderer.begin(960,640); renderer.menu(settings,state,"Matictf / local fixture","Aim paused / close the menu.");
        check(renderer.flush(host.chain),"Native menu preview did not draw into the backbuffer.");
        host.context->CopyResource(staging,buffer);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(SUCCEEDED(host.context->Map(staging,0,D3D11_MAP_READ,0,&mapped)),"Native menu preview could not map its pixels.");
        const auto layout = cs2::MenuLayout::fit(960,640);
        const auto enabled = layout.screen({530,98});
        const auto* sample = static_cast<const std::uint8_t*>(mapped.pData)+static_cast<unsigned>(enabled.y)*mapped.RowPitch+static_cast<unsigned>(enabled.x)*4;
        check(sample[0] > 220 && sample[1] < 75,"Native menu did not draw its active red switch into the game frame.");
        const auto* bottom = static_cast<const std::uint8_t*>(mapped.pData)+639*mapped.RowPitch+400*4;
        check(bottom[0] < 50 && bottom[1] < 50 && bottom[2] < 50,"Native menu added a screen-wide bottom watermark.");
        const auto path = join(root,aim ? L"build\\internal\\native-aim-preview.bmp" : L"build\\internal\\native-visuals-preview.bmp");
        FILE* file = _wfopen(path.c_str(),L"wb");
        check(file != nullptr,"Native menu preview file could not be opened.");
        BITMAPFILEHEADER header{}; header.bfType = 0x4D42; header.bfOffBits = sizeof(header)+sizeof(BITMAPINFOHEADER);
        header.bfSize = header.bfOffBits+960*640*4;
        BITMAPINFOHEADER info{}; info.biSize = sizeof(info); info.biWidth = 960; info.biHeight = -640;
        info.biPlanes = 1; info.biBitCount = 32; info.biCompression = BI_RGB;
        std::fwrite(&header,1,sizeof(header),file); std::fwrite(&info,1,sizeof(info),file);
        std::vector<std::uint8_t> row(960*4);
        for (unsigned y = 0; y < 640; ++y) {
            std::memcpy(row.data(),static_cast<const std::uint8_t*>(mapped.pData)+y*mapped.RowPitch,row.size());
            for (unsigned x = 0; x < 960; ++x) std::swap(row[x*4],row[x*4+2]);
            std::fwrite(row.data(),1,row.size(),file);
        }
        std::fclose(file); host.context->Unmap(staging,0);
    }
    cs2::release(staging); cs2::release(target); cs2::release(buffer); renderer.reset();
    check(SUCCEEDED(host.chain->ResizeBuffers(0,640,480,DXGI_FORMAT_UNKNOWN,0)),"Preview retained backbuffer resources.");
}
std::wstring eventName(const wchar_t* kind) {
    return L"Local\\CS2Internal.Olivia."+std::wstring(kind)+L"."+std::to_wstring(GetCurrentProcessId());
}
void lifecycle(Host& host, const std::wstring& runtimeDirectory) {
    const auto dll = join(runtimeDirectory,L"CS2Internal.dll");
    HANDLE ready = CreateEventW(nullptr,TRUE,FALSE,eventName(L"Ready").c_str());
    HANDLE failed = CreateEventW(nullptr,TRUE,FALSE,eventName(L"Failed").c_str());
    check(ready && failed,"DLL handshake events failed.");
    const auto originalWindowProcedure = GetWindowLongPtrW(host.window,GWLP_WNDPROC);
    // The test host loads normally in its own process. It never injects or writes into CS2.
    HMODULE library = LoadLibraryW(dll.c_str());
    check(library != nullptr,"Internal DLL LoadLibrary failed.");
    HANDLE events[] = {ready,failed};
    check(WaitForMultipleObjects(2,events,FALSE,20000) == WAIT_OBJECT_0,"Internal hooks did not initialize in the isolated host.");
    {
        D3D11_TEXTURE2D_DESC desc{}; desc.Width = 640; desc.Height = 480; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R32_TYPELESS; desc.SampleDesc.Count = 1; desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        std::vector<float> pixels(640*480,(depthMatrix(true)[10]*19+depthMatrix(true)[11])/19);
        const D3D11_SUBRESOURCE_DATA data{pixels.data(),640*sizeof(float),0};
        ID3D11Texture2D* content{}, *texture{}; ID3D11DepthStencilView* view{};
        check(SUCCEEDED(host.device->CreateTexture2D(&desc,&data,&content)) && SUCCEEDED(host.device->CreateTexture2D(&desc,nullptr,&texture)),
            "Hooked-clear depth fixture failed.");
        D3D11_DEPTH_STENCIL_VIEW_DESC vd{}; vd.Format = DXGI_FORMAT_D32_FLOAT; vd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        check(SUCCEEDED(host.device->CreateDepthStencilView(texture,&vd,&view)),"Hooked-clear depth view failed.");
        cs2::SceneDepth depth; depth.expect(host.device,640,480);
        const cs2::AimTarget target{{320,240},{0,0,20},1,0,0};
        host.context->ClearDepthStencilView(view,D3D11_CLEAR_DEPTH,0,0);
        host.context->CopyResource(texture,content); depth.observe(host.context,view);
        check(depth.snapshot(host.context,depthMatrix(false)) && depth.visible(target) && depth.status().find("reversed Z") != std::string::npos,
            "The installed ClearDepthStencilView hook did not fix the camera/render convention mismatch.");
        depth.finish();
        ID3D11DeviceContext1* modern{};
        if (SUCCEEDED(host.context->QueryInterface(__uuidof(ID3D11DeviceContext1),reinterpret_cast<void**>(&modern)))) {
            depth.cleared(view,D3D11_CLEAR_DEPTH,1.0f);
            const FLOAT clear[] = {0,0,0,0}; modern->ClearView(view,clear,nullptr,0);
            host.context->CopyResource(texture,content); depth.observe(host.context,view);
            check(depth.snapshot(host.context,depthMatrix(false)) && depth.visible(target) && depth.status().find("reversed Z") != std::string::npos,
                "The installed ClearView hook did not preserve the actual depth convention.");
            depth.finish(); depth.cleared(view,D3D11_CLEAR_DEPTH,1.0f);
            const D3D11_RECT full{0,0,640,480}; modern->ClearView(view,clear,&full,1);
            host.context->CopyResource(texture,content); depth.observe(host.context,view);
            check(depth.snapshot(host.context,depthMatrix(false)) && depth.visible(target) && depth.status().find("reversed Z") != std::string::npos,
                "A full-size ClearView rectangle did not establish the render depth convention.");
            depth.finish();
            const D3D11_RECT partial{0,0,20,20}; const FLOAT otherClear[] = {1,1,1,1};
            modern->ClearView(view,otherClear,&partial,1);
            depth.observe(host.context,view);
            check(depth.snapshot(host.context,depthMatrix(false)) && depth.visible(target) && depth.status().find("reversed Z") != std::string::npos,
                "A partial effect clear replaced the scene's depth convention.");
        }
        depth.reset(); cs2::release(modern); cs2::release(view); cs2::release(content); cs2::release(texture);
    }
    ShowWindow(host.window,SW_SHOWNOACTIVATE);
    SetForegroundWindow(host.window); host.pump();
    for (int i = 0; i < 3; ++i) { host.chain->Present(0,0); host.pump(); }
    HANDLE settings = OpenEventW(EVENT_MODIFY_STATE|SYNCHRONIZE,FALSE,eventName(L"Settings").c_str());
    check(settings && SetEvent(settings),"Control-panel settings event was not available.");
    host.chain->Present(0,0);
    check(WaitForSingleObject(settings,0) == WAIT_TIMEOUT,"Control-panel settings were not consumed by the frame callback.");
    CloseHandle(settings);
    HANDLE menu = OpenEventW(EVENT_MODIFY_STATE|SYNCHRONIZE,FALSE,eventName(L"Menu").c_str());
    check(menu && SetEvent(menu),"The launcher could not request the menu inside the game.");
    host.chain->Present(0,0);
    check(WaitForSingleObject(menu,0) == WAIT_TIMEOUT,"The in-game menu request was not consumed.");
    CloseHandle(menu);
    HANDLE map = OpenFileMappingW(FILE_MAP_READ,FALSE,eventName(L"Status").c_str());
    check(map != nullptr,"Control-panel status mapping was not available.");
    auto* mapped = static_cast<const std::uint8_t*>(MapViewOfFile(map,FILE_MAP_READ,0,0,528));
    check(mapped && *reinterpret_cast<const DWORD*>(mapped+4) == 2 && mapped[16] != 0,"Control-panel live status was not published.");
    if (mapped) UnmapViewOfFile(mapped);
    CloseHandle(map);
    HANDLE rendered = OpenEventW(SYNCHRONIZE,FALSE,eventName(L"Frame").c_str());
    check(rendered && WaitForSingleObject(rendered,1000) == WAIT_OBJECT_0,"The hooked Present callback did not draw an internal frame.");
    check(SUCCEEDED(host.chain->ResizeBuffers(0,640,480,DXGI_FORMAT_UNKNOWN,0)),"Internal hook blocked swap-chain resize.");
    host.chain->Present(0,0);
    HANDLE stop = OpenEventW(EVENT_MODIFY_STATE,FALSE,eventName(L"Stop").c_str());
    check(stop && SetEvent(stop),"DLL unload event was unavailable.");
    const ULONGLONG deadline = GetTickCount64()+10000;
    while (GetModuleHandleW(L"CS2Internal.dll") && GetTickCount64() < deadline) {
        host.chain->Present(0,0); host.pump(); Sleep(5);
    }
    check(GetModuleHandleW(L"CS2Internal.dll") == nullptr,"Internal DLL did not unload from the isolated host.");
    check(GetWindowLongPtrW(host.window,GWLP_WNDPROC) == originalWindowProcedure,"DLL unload retained its menu input procedure.");
    check(SUCCEEDED(host.chain->Present(0,0)),"Present was not usable after DLL unload.");
    CloseHandle(stop); CloseHandle(ready); CloseHandle(failed); CloseHandle(rendered);
    ShowWindow(host.window,SW_HIDE);
}
void loaderDiagnostics() {
    std::wstring commandLine;
    check(cs2::loader::processCommandLine(GetCurrentProcess(),commandLine) && !commandLine.empty(),
        "Loader could not read the process launch arguments.");
    check(cs2::loader::hasLaunchOption(L"\"C:\\Program Files\\CS2\\cs2.exe\" -steam -insecure",L"-insecure"),
        "Loader missed the local-practice launch option.");
    check(cs2::loader::hasLaunchOption(L"cs2.exe\t\"-ALLOW_THIRD_PARTY_SOFTWARE\" -dx11",L"-allow_third_party_software"),
        "Loader missed a quoted or uppercase third-party launch option.");
    check(!cs2::loader::hasLaunchOption(L"cs2.exe -insecure_extra",L"-insecure") &&
        !cs2::loader::hasLaunchOption(L"\"C:\\-insecure\\cs2.exe\" -steam",L"-insecure") &&
        !cs2::loader::hasLaunchOption(L"cs2.exe \"value -insecure\"",L"-insecure"),
        "Loader mistook a filename, suffix or quoted value for a launch option.");
    std::wstring error;
    check(!cs2::loader::load(GetCurrentProcessId(),L"",error) && error.find(L"path") != std::wstring::npos,
        "Loader did not reject an empty DLL path before creating a thread.");
    check(!cs2::loader::load(GetCurrentProcessId(),std::wstring(L"bad\0path",8),error),
        "Loader accepted a DLL path with an embedded null.");
}
int childHost() {
    Host host;
    const auto pid = GetCurrentProcessId();
    const auto name = std::to_wstring(pid);
    cs2::loader::Handle exit(CreateEventW(nullptr,TRUE,FALSE,(L"Local\\CS2Internal.Test.Exit."+name).c_str()));
    cs2::loader::Handle ready(CreateEventW(nullptr,TRUE,FALSE,(L"Local\\CS2Internal.Test.Ready."+name).c_str()));
    if (!exit || !ready) return 2;
    ShowWindow(host.window,SW_SHOWNOACTIVATE);
    SetEvent(ready.value);
    const auto deadline = GetTickCount64()+60000;
    while (GetTickCount64() < deadline && WaitForSingleObject(exit.value,0) != WAIT_OBJECT_0) {
        host.chain->Present(0,0); host.pump(); Sleep(5);
    }
    return 0;
}
void remoteLoading(const std::wstring& runtimeDirectory) {
    std::array<wchar_t,32768> executable{};
    GetModuleFileNameW(nullptr,executable.data(),static_cast<DWORD>(executable.size()));
    std::wstring command = L"\""+std::wstring(executable.data())+L"\" --child-host";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    check(CreateProcessW(executable.data(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process) != FALSE,
        "Disposable child test host failed to launch.");
    cs2::loader::Handle child(process.hProcess), thread(process.hThread);
    struct Finish {
        HANDLE process;
        ~Finish() { if (WaitForSingleObject(process,0) == WAIT_TIMEOUT) { TerminateProcess(process,99); WaitForSingleObject(process,2000); } }
    } finish{child.value};
    const auto id = std::to_wstring(process.dwProcessId);
    cs2::loader::Handle childReady(CreateEventW(nullptr,TRUE,FALSE,(L"Local\\CS2Internal.Test.Ready."+id).c_str()));
    cs2::loader::Handle childExit(CreateEventW(nullptr,TRUE,FALSE,(L"Local\\CS2Internal.Test.Exit."+id).c_str()));
    check(childReady && childExit && WaitForSingleObject(childReady.value,10000) == WAIT_OBJECT_0,"Child host did not become ready.");
    const auto dll = join(runtimeDirectory,L"CS2Internal.dll");
    cs2::loader::Handle ready(CreateEventW(nullptr,TRUE,FALSE,cs2::loader::eventName(L"Ready",process.dwProcessId).c_str()));
    cs2::loader::Handle failed(CreateEventW(nullptr,TRUE,FALSE,cs2::loader::eventName(L"Failed",process.dwProcessId).c_str()));
    check(ready && failed,"Child loader handshake failed.");
    std::wstring error;
    std::wstring childCommand;
    check(cs2::loader::processCommandLine(child.value,childCommand) &&
        cs2::loader::hasLaunchOption(childCommand,L"--child-host"),"Loader could not inspect the child launch mode.");
    std::array<wchar_t,MAX_PATH> invalidPath{};
    check(GetTempFileNameW(runtimeDirectory.c_str(),L"ldr",0,invalidPath.data()) != 0,
        "Invalid-DLL fixture could not be created.");
    struct RemoveFixture {
        const wchar_t* path;
        ~RemoveFixture() { DeleteFileW(path); }
    } removeFixture{invalidPath.data()};
    check(!cs2::loader::load(process.dwProcessId,invalidPath.data(),error) &&
        error.find(L"Loader thread return: 0x00000000") != std::wstring::npos &&
        error.find(invalidPath.data()) != std::wstring::npos,
        "Rejected DLL diagnostics omitted the loader return or exact DLL path.");
    check(WaitForSingleObject(ready.value,0) == WAIT_TIMEOUT && WaitForSingleObject(child.value,0) == WAIT_TIMEOUT,
        "A rejected DLL initialized the helper or terminated the host.");
    const bool loaded = cs2::loader::load(process.dwProcessId,dll,error);
    if (!loaded) std::fwprintf(stderr,L"Loader diagnostic: %ls\n",error.c_str());
    check(loaded,"The production DLL-loading path failed in the child host.");
    check(error.empty(),"A successful DLL load retained an earlier failure diagnostic.");
    HANDLE events[] = {ready.value,failed.value};
    check(WaitForMultipleObjects(2,events,FALSE,20000) == WAIT_OBJECT_0,"Remotely loaded DLL did not initialize.");
    cs2::loader::Handle rendered(OpenEventW(SYNCHRONIZE,FALSE,cs2::loader::eventName(L"Frame",process.dwProcessId).c_str()));
    check(rendered && WaitForSingleObject(rendered.value,3000) == WAIT_OBJECT_0,"Remotely loaded DLL did not draw.");
    cs2::loader::Handle stop(OpenEventW(EVENT_MODIFY_STATE,FALSE,cs2::loader::eventName(L"Stop",process.dwProcessId).c_str()));
    check(stop && SetEvent(stop.value),"Remote DLL unload request failed.");
    const auto deadline = GetTickCount64()+10000;
    while (cs2::loader::module(process.dwProcessId,L"CS2Internal.dll") && GetTickCount64() < deadline) Sleep(5);
    check(!cs2::loader::module(process.dwProcessId,L"CS2Internal.dll"),"Remote DLL did not detach from the child host.");
    SetEvent(childExit.value);
    check(WaitForSingleObject(child.value,5000) == WAIT_OBJECT_0,"Child host did not exit after unload.");
    DWORD exitCode{};
    check(GetExitCodeProcess(child.value,&exitCode) && exitCode == 0,"Child host crashed after DLL unload.");
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc == 2 && std::wstring(argv[1]) == L"--child-host") return childHost();
        if (argc == 2 && std::wstring(argv[1]) == L"--sdl-input-check") { sdlMenuInput(); return 0; }
        check(argc == 2 || argc == 3,"Supply the project root and optional runtime directory.");
        const std::wstring root = argv[1];
        const std::wstring runtimeDirectory = argc == 3 ? argv[2] : join(root,L"bin\\internal");
        configuration(root); memory(); aiming(); depthMath(); menuControls(); loaderDiagnostics();
        Host host;
        menuInput(host); sdlMenuInput(); rendering(host,root); menuPreview(host,root); depthReading(host); depthConventions(host); partialCoverReading(host); partialPlayerTracking(host); sceneDepthReuse(host); lifecycle(host,runtimeDirectory); lifecycle(host,runtimeDirectory); remoteLoading(runtimeDirectory);
        std::printf("PASS: %d native checks; aim selection/activation/motion, GPU wall checks, config, poses, D3D11 state, resize, unload and child loader.\n",checks);
        return 0;
    } catch (const std::exception& ex) { std::fprintf(stderr,"FAIL: %s\n",ex.what()); return 1; }
}
