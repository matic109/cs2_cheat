// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#include "Common.h"
#include <functional>

namespace cs2 {
struct AimTarget {
    Point screen;
    Vec3 world;
    std::uintptr_t pawn{};
    std::size_t joint{};
    float score{};
    bool preferred{true};
};
constexpr int VisualRowCount = 9;
constexpr int AimRowCount = 15;
constexpr int StreamerRowCount = 1;
const char* aimPartName(unsigned part);
bool aimKeyAllowed(int key);
std::string aimKeyName(int key);
std::vector<AimTarget> aimCandidates(const Frame& frame, const Settings& settings, float width, float height);
std::vector<AimTarget> aimTrackingCandidates(const Frame& frame, const Settings& settings, float width, float height);
bool chooseAimTarget(const std::vector<AimTarget>& candidates, bool wallCheck,
    const std::function<bool(AimTarget&)>& visible, AimTarget& result,
    const std::function<bool(const AimTarget&)>& unobscured = {});
enum class AimTracking { None, Direct, Visible };
AimTracking chooseTrackingTarget(const std::vector<AimTarget>& candidates, bool wallCheck, bool depthAvailable,
    const std::function<bool(AimTarget&)>& visible, AimTarget& result,
    const std::function<bool(const AimTarget&)>& unobscured = {});
bool cameraOrigin(const std::array<float,16>& matrix, Vec3& result);

class AimActivation {
    bool previous_{true}, latched_{}, armed_{};
    int key_{};
    bool toggle_{};
public:
    void reset();
    void suspend();
    bool latched() const { return latched_; }
    bool update(const AimSettings& settings, bool down, bool permitted);
};
class AimMotion {
    double remainderX_{}, remainderY_{};
public:
    void reset() { remainderX_ = remainderY_ = 0; }
    POINT step(Point target, float width, float height, int smoothing, double seconds);
};
}
