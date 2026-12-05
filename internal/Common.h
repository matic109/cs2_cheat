// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace cs2 {
constexpr std::size_t JointCount = 16;
struct Vec3 {
    float x{}, y{}, z{};
    Vec3 operator+(const Vec3& b) const { return {x + b.x, y + b.y, z + b.z}; }
    bool finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
};
inline float distance(Vec3 a, Vec3 b) {
    const double x = static_cast<double>(a.x) - b.x, y = static_cast<double>(a.y) - b.y,
        z = static_cast<double>(a.z) - b.z;
    return static_cast<float>(std::sqrt(x*x + y*y + z*z));
}
struct Point { float x{}, y{}; };
struct Box { float left{}, top{}, right{}, bottom{}; };
enum class Visibility { Unknown, Occluded, Visible };
enum class FlashState { Unknown, Clear, Blinded };
enum class Obscuration { Unknown, Clear, Smoke, Flash };
struct Player {
    int health{}, maxHealth{};
    std::uint8_t team{};
    Vec3 origin{}, mins{}, maxs{};
    float metres{};
    std::string name;
    std::array<Vec3, JointCount> pose{};
    bool hasPose{};
    Visibility visibility{Visibility::Unknown};
    std::uintptr_t pawn{};
    Obscuration obscuration{Obscuration::Clear};
};
struct Frame {
    std::array<float, 16> matrix{};
    std::uint8_t team{};
    std::vector<Player> players;
    bool localAlive{};
    std::uintptr_t localPawn{};
    FlashState flash{FlashState::Unknown};
};
struct Offsets {
    std::uint32_t entityList{}, localPawn{}, localController{}, viewMatrix{}, viewAngles{};
    std::uint32_t playerPawn{}, controller{}, health{}, maxHealth{}, team{}, life{};
    std::uint32_t scene{}, origin{}, dormant{}, name{}, collision{}, mins{}, maxs{};
    std::uint32_t modelState{}, boneArray{}, boneStride{}, spotted{}, spottedBy{};
    std::uint32_t flashOverlayAlpha{}, flashScreenshotAlpha{};
    std::uint32_t chunkOffset{};
    int maxPlayers{};
    std::vector<std::uint32_t> strides;
    std::array<std::uint32_t, JointCount> joints{};
};
constexpr unsigned AimPartCount = 6;
constexpr std::uint32_t AimAllParts = (1U << AimPartCount)-1;
struct AimSettings {
    bool enabled{}, wallCheck{true}, teamCheck{true}, toggle{}, drawFov{true};
    std::uint32_t parts{1};
    int key{VK_RBUTTON}, fov{120}, smoothing{8};
};
struct Settings {
    bool enabled{true}, boxes{true}, names{true}, health{true}, distances{true};
    bool teammates{false}, glow{true}, spottingColors{true}, streamerMode{false};
    int maxDistance{300};
    AimSettings aim;
};
using Ini = std::unordered_map<std::string, std::string>;
bool readIni(const std::wstring& path, Ini& values, std::string& error);
bool loadOffsets(const std::wstring& path, Offsets& result, std::string& error);
Settings loadSettings(const std::wstring& path);
bool saveSettings(const std::wstring& path, const Settings& settings);
bool pointer(std::uintptr_t address);
bool readBytes(std::uintptr_t address, void* output, std::size_t bytes);
template<class T> bool read(std::uintptr_t base, std::uint32_t offset, T& result) {
    if (!pointer(base) || offset > UINTPTR_MAX - base) return false;
    return readBytes(base + offset, &result, sizeof(result));
}
bool project(Vec3 point, const std::array<float, 16>& matrix, float width, float height, Point& result);
bool playerBox(const Player& player, const std::array<float, 16>& matrix, float width, float height, Box& result);
bool hitboxBox(const Player& player, const std::array<float, 16>& matrix, float width, float height, Box& result);
bool plausible(const std::array<Vec3, JointCount>& pose);
inline constexpr int Links[][2] = {
    {0,1},{1,2},{2,3},{2,4},{4,5},{5,6},{2,7},{7,8},{8,9},
    {3,10},{10,11},{11,12},{3,13},{13,14},{14,15}
};
template<class T> void release(T*& object) { if (object) { object->Release(); object = nullptr; } }
}
