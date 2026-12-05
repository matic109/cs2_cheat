// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "Game.h"
#include "Visibility.h"
#include <cfloat>

namespace cs2 {
bool pointer(std::uintptr_t address) { return address >= 0x10000 && address <= 0x00007FFFFFFFFFFFULL; }
bool readBytes(std::uintptr_t address, void* output, std::size_t bytes) {
    if (!output || bytes == 0 || bytes > 262144 || !pointer(address) ||
        bytes > 0x00007FFFFFFFFFFFULL - address) return false;
    SIZE_T received{};
    // A self-process read returns a failure for racing/unmapped pages without crashing CS2.
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), output, bytes, &received) && received == bytes;
}
bool plausible(const std::array<Vec3, JointCount>& pose) {
    for (const auto point : pose) if (!point.finite()) return false;
    const float height = pose[0].z - std::min(pose[12].z, pose[15].z);
    if (height < 16 || height > 110) return false;
    for (const auto& link : Links) {
        const float length = distance(pose[link[0]], pose[link[1]]);
        if (!std::isfinite(length) || length < 0.3f || length > 55) return false;
    }
    return true;
}
bool project(Vec3 point, const std::array<float,16>& m, float width, float height, Point& result) {
    if (!point.finite() || width <= 0 || height <= 0) return false;
    const float w = m[12]*point.x + m[13]*point.y + m[14]*point.z + m[15];
    if (!std::isfinite(w) || w < 0.01f) return false;
    const float x = m[0]*point.x + m[1]*point.y + m[2]*point.z + m[3];
    const float y = m[4]*point.x + m[5]*point.y + m[6]*point.z + m[7];
    result = {(x/w + 1)*width*0.5f, (1 - y/w)*height*0.5f};
    return std::isfinite(result.x) && std::isfinite(result.y);
}
bool playerBox(const Player& p, const std::array<float,16>& matrix, float width, float height, Box& result) {
    Box box{FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX};
    const auto extend = [&](Vec3 world) {
        Point screen;
        if (!project(world, matrix, width, height, screen)) return false;
        box.left = std::min(box.left, screen.x); box.top = std::min(box.top, screen.y);
        box.right = std::max(box.right, screen.x); box.bottom = std::max(box.bottom, screen.y);
        return true;
    };
    for (int corner = 0; corner < 8; ++corner) {
        if (p.hasPose) {
            for (const auto joint : p.pose)
                if (!extend(joint + Vec3{(corner&1) ? 4.0f : -4.0f, (corner&2) ? 4.0f : -4.0f, (corner&4) ? 4.0f : -4.0f})) return false;
        } else if (!extend(p.origin + Vec3{(corner&1) ? p.maxs.x : p.mins.x,
            (corner&2) ? p.maxs.y : p.mins.y, (corner&4) ? p.maxs.z : p.mins.z})) return false;
    }
    if (box.right < 0 || box.bottom < 0 || box.left > width || box.top > height ||
        box.right - box.left < 2 || box.bottom - box.top < 2 ||
        box.right - box.left > width*4 || box.bottom - box.top > height*4) return false;
    result = box;
    return true;
}
bool hitboxBox(const Player& p, const std::array<float,16>& matrix, float width, float height, Box& result) {
    Box box{FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX};
    const auto extend = [&](Vec3 world) {
        Point screen;
        if (!project(world, matrix, width, height, screen)) return false;
        box.left = std::min(box.left, screen.x); box.top = std::min(box.top, screen.y);
        box.right = std::max(box.right, screen.x); box.bottom = std::max(box.bottom, screen.y);
        return true;
    };
    for (int corner = 0; corner < 8; ++corner) {
        if (!extend(p.origin + Vec3{(corner&1) ? p.maxs.x : p.mins.x,
            (corner&2) ? p.maxs.y : p.mins.y, (corner&4) ? p.maxs.z : p.mins.z})) return false;
    }
    if (box.right < 0 || box.bottom < 0 || box.left > width || box.top > height ||
        box.right - box.left < 2 || box.bottom - box.top < 2 ||
        box.right - box.left > width*4 || box.bottom - box.top > height*4) return false;
    result = box;
    return true;
}
bool Game::entity(std::uintptr_t list, std::uint32_t index, std::uint32_t stride, std::uintptr_t& result) {
    index &= 0x7FFF;
    if (!index) return false;
    const auto key = (stride << 16) | (index >> 9);
    auto& chunk = chunks_[key];
    if (chunk.generation != generation_) {
        chunk.generation = generation_;
        chunk.bytes.resize(stride*512);
        std::uintptr_t address{};
        chunk.readable = read(list, offsets_.chunkOffset + 8*(index >> 9), address) &&
            readBytes(address, chunk.bytes.data(), chunk.bytes.size());
    }
    if (!chunk.readable) return false;
    std::memcpy(&result, chunk.bytes.data() + stride*(index&511), sizeof(result));
    return pointer(result);
}
bool Game::layout(std::uintptr_t list, std::uintptr_t controller, std::uintptr_t pawn) {
    const auto matches = [&](std::uint32_t candidate, std::uint32_t index) {
        std::uintptr_t resolved{}, resolvedPawn{};
        std::uint32_t handle{};
        return entity(list,index,candidate,resolved) && resolved == controller &&
            read(controller,offsets_.playerPawn,handle) && handle != UINT32_MAX &&
            entity(list,handle,candidate,resolvedPawn) && resolvedPawn == pawn;
    };
    if (stride_ && matches(stride_,localIndex_)) return true;
    for (const auto candidate : offsets_.strides) {
        for (std::uint32_t index = 1; index <= static_cast<std::uint32_t>(offsets_.maxPlayers); ++index) {
            if (!matches(candidate,index)) continue;
            stride_ = candidate; localIndex_ = index;
            return true;
        }
    }
    stride_ = 0;
    return false;
}
std::string Game::name(std::uintptr_t controller, std::uint32_t handle) {
    const auto now = GetTickCount64();
    const auto found = names_.find(controller);
    if (found != names_.end() && found->second.handle == handle && now < found->second.expires) return found->second.value;
    std::array<char,128> raw{};
    std::string value;
    if (read(controller,offsets_.name,raw) && std::find(raw.begin(),raw.end(),'\0') != raw.end()) {
        for (const unsigned char ch : raw) {
            if (!ch) break;
            if (ch >= 32 && ch != 127) value.push_back(static_cast<char>(ch));
        }
    }
    if (names_.size() >= 128) names_.clear();
    names_[controller] = {value,handle,now+500};
    return value;
}
bool Game::refreshCamera(std::uintptr_t client, Frame& frame) const {
    std::array<float,16> next{};
    if (!read(client,offsets_.viewMatrix,next)) return false;
    for (const float value : next) if (!std::isfinite(value)) return false;
    if (next[12] == 0 && next[13] == 0 && next[14] == 0 && next[15] == 0) return false;
    frame.matrix = next;
    return true;
}
bool Game::capture(std::uintptr_t client, Frame& frame, std::string& status) {
    frame = {};
    status = "Game data unavailable; refresh offsets.";
    if (++generation_ == 0) { chunks_.clear(); generation_ = 1; }
    if (chunks_.size() > 256) chunks_.clear();
    std::uintptr_t list{}, localPawn{}, localController{}, localScene{};
    Vec3 localOrigin;
    if (!read(client,offsets_.entityList,list) || !read(client,offsets_.localPawn,localPawn) ||
        !read(client,offsets_.localController,localController)) return false;
    if (!list || !localPawn || !localController) { status = "Join a map and spawn."; return false; }
    if (!read(localPawn,offsets_.team,frame.team) || (frame.team != 2 && frame.team != 3) ||
        !read(localPawn,offsets_.scene,localScene) || !read(localScene,offsets_.origin,localOrigin) || !localOrigin.finite()) return false;
    if (!layout(list,localController,localPawn)) { status = "Entity layout mismatch."; return false; }
    Frame next;
    next.team = frame.team;
    next.localPawn = localPawn;
    next.flash = readFlashState(localPawn,offsets_);
    int localHealth{};
    std::uint8_t localLife{};
    next.localAlive = read(localPawn,offsets_.health,localHealth) && localHealth > 0 && localHealth <= 10000 &&
        read(localPawn,offsets_.life,localLife) && localLife == 0;
    next.players.reserve(64);
    for (std::uint32_t index = 1; index <= static_cast<std::uint32_t>(offsets_.maxPlayers); ++index) {
        std::uintptr_t controller{}, pawn{}, owner{}, scene{}, hull{}, boneArray{};
        std::uint32_t pawnHandle{}, ownerHandle{};
        std::uint8_t life{}, dormant{};
        Player player;
        if (!entity(list,index,stride_,controller) || controller == localController ||
            !read(controller,offsets_.playerPawn,pawnHandle) || pawnHandle == UINT32_MAX ||
            !entity(list,pawnHandle,stride_,pawn) || pawn == localPawn ||
            !read(pawn,offsets_.controller,ownerHandle) || !entity(list,ownerHandle,stride_,owner) || owner != controller ||
            !read(pawn,offsets_.life,life) || life != 0 ||
            !read(pawn,offsets_.health,player.health) || player.health <= 0 || player.health > 10000 ||
            !read(pawn,offsets_.maxHealth,player.maxHealth) || player.maxHealth <= 0 || player.maxHealth > 10000 ||
            !read(pawn,offsets_.team,player.team) || (player.team != 2 && player.team != 3) ||
            !read(pawn,offsets_.scene,scene) || !read(scene,offsets_.dormant,dormant) || dormant != 0 ||
            !read(scene,offsets_.origin,player.origin) || !player.origin.finite() ||
            !read(pawn,offsets_.collision,hull) || !read(hull,offsets_.mins,player.mins) || !read(hull,offsets_.maxs,player.maxs) ||
            !player.mins.finite() || !player.maxs.finite()) continue;
        const auto& a = player.mins;
        const auto& b = player.maxs;
        if (b.x <= a.x || b.y <= a.y || b.z <= a.z || b.x-a.x > 256 || b.y-a.y > 256 || b.z-a.z > 256) continue;
        player.metres = distance(player.origin,localOrigin)*0.0254f;
        player.pawn = pawn;
        if (!std::isfinite(player.metres)) continue;
        if (read(scene,offsets_.modelState+offsets_.boneArray,boneArray)) {
            const auto largest = *std::max_element(offsets_.joints.begin(),offsets_.joints.end());
            std::array<std::uint8_t,8192> bones{};
            const std::size_t bytes = largest*offsets_.boneStride+sizeof(Vec3);
            bool valid = bytes <= bones.size() && readBytes(boneArray,bones.data(),bytes);
            if (valid) for (std::size_t i = 0; i < JointCount; ++i) {
                std::memcpy(&player.pose[i],bones.data()+offsets_.joints[i]*offsets_.boneStride,sizeof(Vec3));
                if (!player.pose[i].finite() || distance(player.pose[i],player.origin) > 200) { valid = false; break; }
            }
            player.hasPose = valid && plausible(player.pose);
        }
        // Network spotting persists behind cover; only this frame's scene depth establishes visibility.
        player.name = name(controller,pawnHandle);
        next.players.push_back(std::move(player));
    }
    std::uintptr_t finalList{}, finalPawn{}, finalController{};
    if (!read(client,offsets_.entityList,finalList) || finalList != list ||
        !read(client,offsets_.localPawn,finalPawn) || finalPawn != localPawn ||
        !read(client,offsets_.localController,finalController) || finalController != localController ||
        !refreshCamera(client,next)) return false;
    frame = std::move(next);
    status = "Internal / " + std::to_string(frame.players.size()) + " players";
    return true;
}
bool Game::assist(std::uintptr_t client, const Frame& frame, const AimTarget& target, AimMotion& motion,
    float width, float height, int smoothing, double seconds, HWND window, std::string& error,
    AimInputSender sendInput, const VisibilityEffects* effects) const {
    const auto fail = [&](const char* reason) { motion.reset(); error = reason; return false; };
    Vec3 eye;
    std::array<float,2> current{};
    Point projected;
    std::uintptr_t pawn{};
    int health{};
    std::uint8_t life{};
    if (!sendInput || !std::isfinite(seconds) || seconds <= 0 || smoothing < 1 || smoothing > 30 ||
        !std::isfinite(width) || !std::isfinite(height) || width < 1 || height < 1 || width > 32768 || height > 32768 ||
        !target.pawn || !target.world.finite() || !std::isfinite(target.screen.x) || !std::isfinite(target.screen.y) ||
        !project(target.world,frame.matrix,width,height,projected) || projected.x < 0 || projected.y < 0 ||
        projected.x >= width || projected.y >= height || std::abs(projected.x-target.screen.x) > 1 ||
        std::abs(projected.y-target.screen.y) > 1) return fail("Aim input unavailable / invalid target or timing.");
    if (!offsets_.viewAngles || !frame.localAlive || !frame.localPawn || !cameraOrigin(frame.matrix,eye) ||
        !read(client,offsets_.localPawn,pawn) || pawn != frame.localPawn ||
        !read(pawn,offsets_.health,health) || health <= 0 || !read(pawn,offsets_.life,life) || life != 0 ||
        !read(client,offsets_.viewAngles,current) || !std::isfinite(current[0]) || !std::isfinite(current[1]) ||
        std::abs(current[0]) > 90 || std::abs(current[1]) > 360) return fail("Aim input unavailable / check game data.");
    constexpr double degrees = 57.29577951308232;
    const double cameraPitch = -std::atan2(frame.matrix[14],std::hypot(frame.matrix[12],frame.matrix[13]))*degrees;
    const double cameraYaw = std::atan2(frame.matrix[13],frame.matrix[12])*degrees;
    if (std::abs(cameraPitch-current[0]) > 3 || std::abs(std::remainder(cameraYaw-current[1],360.0)) > 3) {
        return fail("View data changed / aim paused.");
    }
    const auto movement = motion.step(projected,width,height,smoothing,seconds);
    // Recheck focus after target selection and GPU synchronization, immediately before input.
    if (!window || GetAncestor(GetForegroundWindow(),GA_ROOT) != GetAncestor(window,GA_ROOT)) {
        return fail("Aim paused / focus CS2.");
    }
    if (effects && !effects->clear(target.world)) return fail("Aim paused / smoke obscures target or visibility data unavailable.");
    // Recheck after target selection and GPU synchronization, immediately before input.
    if (frame.flash != FlashState::Clear || readFlashState(pawn,offsets_) != FlashState::Clear)
        return fail("Aim paused / flash obscures vision or flash data unavailable.");
    if (movement.x || movement.y) {
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dx = movement.x; input.mi.dy = movement.y;
        input.mi.dwFlags = MOUSEEVENTF_MOVE;
        // Input failure stops assistance; game-memory writes are never a fallback.
        if (sendInput(1,&input,sizeof(input)) != 1) return fail("Mouse input blocked / aim paused.");
    }
    error.clear();
    return true;
}
}
