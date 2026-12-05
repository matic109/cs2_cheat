// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#include "Aim.h"

namespace cs2 {
class VisibilityEffects;
using AimInputSender = decltype(&SendInput);
class Game {
    struct Chunk { std::vector<std::uint8_t> bytes; std::uint64_t generation{}; bool readable{}; };
    struct Name { std::string value; std::uint32_t handle{}; ULONGLONG expires{}; };
    Offsets offsets_{};
    std::uint32_t stride_{}, localIndex_{};
    std::uint64_t generation_{};
    std::unordered_map<std::uint32_t, Chunk> chunks_;
    std::unordered_map<std::uintptr_t, Name> names_;
    bool entity(std::uintptr_t list, std::uint32_t index, std::uint32_t stride, std::uintptr_t& result);
    bool layout(std::uintptr_t list, std::uintptr_t controller, std::uintptr_t pawn);
    std::string name(std::uintptr_t controller, std::uint32_t handle);
public:
    void configure(Offsets offsets) { offsets_ = std::move(offsets); stride_ = 0; chunks_.clear(); names_.clear(); }
    bool capture(std::uintptr_t client, Frame& frame, std::string& status);
    bool refreshCamera(std::uintptr_t client, Frame& frame) const;
    bool assist(std::uintptr_t client, const Frame& frame, const AimTarget& target, AimMotion& motion,
        float width, float height, int smoothing, double seconds, HWND window, std::string& error,
        AimInputSender sendInput = &SendInput, const VisibilityEffects* effects = nullptr) const;
};
}
