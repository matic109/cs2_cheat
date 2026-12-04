// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "Aim.h"

namespace cs2 {
const char* aimPartName(unsigned part) {
    static constexpr const char* names[] = {"Head", "Neck", "Chest", "Pelvis", "Arms", "Legs"};
    return part < AimPartCount ? names[part] : "Unknown";
}
bool aimKeyAllowed(int key) {
    if (key < 1 || key > 254) return false;
    switch (key) {
    case VK_INSERT: case VK_END: case VK_ESCAPE: case VK_TAB: case VK_UP: case VK_DOWN:
    case VK_LEFT: case VK_RIGHT: case VK_RETURN: case VK_F6: case VK_F7:
    case VK_F8: case VK_F9: case VK_F10: return false;
    default: break;
    }
    // Reject unassigned virtual-key values as well as menu/hotkey conflicts.
    return key == VK_LBUTTON || key == VK_RBUTTON || key == VK_MBUTTON ||
        key == VK_XBUTTON1 || key == VK_XBUTTON2 || MapVirtualKeyW(static_cast<UINT>(key), MAPVK_VK_TO_VSC) != 0;
}
std::string aimKeyName(int key) {
    switch (key) {
    case VK_LBUTTON: return "Mouse 1";
    case VK_RBUTTON: return "Mouse 2";
    case VK_MBUTTON: return "Mouse 3";
    case VK_XBUTTON1: return "Mouse 4";
    case VK_XBUTTON2: return "Mouse 5";
    default: break;
    }
    if (key >= 'A' && key <= 'Z') return std::string(1,static_cast<char>(key));
    if (key >= '0' && key <= '9') return std::string(1,static_cast<char>(key));
    char name[96]{};
    const UINT scan = MapVirtualKeyW(static_cast<UINT>(key),MAPVK_VK_TO_VSC_EX);
    const LONG bits = static_cast<LONG>((scan&0xFFU)<<16 | ((scan&0xFF00U) ? 1U<<24 : 0U));
    return GetKeyNameTextA(bits,name,static_cast<int>(sizeof(name))) > 0 ? name : "Unbound";
}
std::vector<AimTarget> aimCandidates(const Frame& frame, const Settings& settings, float width, float height) {
    std::vector<AimTarget> result;
    const auto& aim = settings.aim;
    if (!aim.enabled || !frame.localAlive || (frame.team != 2 && frame.team != 3) ||
        width < 1 || height < 1 || !std::isfinite(width) || !std::isfinite(height) ||
        aim.fov < 10 || aim.fov > 600 || !aim.parts || (aim.parts&~AimAllParts)) return result;
    const float radius = static_cast<float>(aim.fov);
    constexpr unsigned groups[JointCount] = {0,1,2,3,4,4,4,4,4,4,5,5,5,5,5,5};
    const auto count = std::min<std::size_t>(frame.players.size(),128);
    for (std::size_t p = 0; p < count; ++p) {
        const auto& player = frame.players[p];
        if (!player.pawn || !player.hasPose || player.health <= 0 || (player.team != 2 && player.team != 3) ||
            (aim.teamCheck && player.team == frame.team) || !std::isfinite(player.metres) || player.metres < 0 ||
            (settings.maxDistance > 0 && player.metres > settings.maxDistance)) continue;
        for (std::size_t joint = 0; joint < JointCount; ++joint) {
            if (!(aim.parts&(1U<<groups[joint]))) continue;
            Point point;
            if (!project(player.pose[joint],frame.matrix,width,height,point) ||
                point.x < 0 || point.y < 0 || point.x >= width || point.y >= height) continue;
            const float dx = point.x-width*0.5f, dy = point.y-height*0.5f;
            const float score = dx*dx+dy*dy;
            if (std::isfinite(score) && score <= radius*radius)
                result.push_back({point,player.pose[joint],player.pawn,joint,score});
        }
    }
    std::stable_sort(result.begin(),result.end(),[](const AimTarget& a, const AimTarget& b) { return a.score < b.score; });
    return result;
}
bool chooseAimTarget(const std::vector<AimTarget>& candidates, bool wallCheck,
    const std::function<bool(const AimTarget&)>& visible, AimTarget& result) {
    result = {};
    for (const auto& target : candidates) {
        if (!wallCheck || (visible && visible(target))) { result = target; return true; }
    }
    return false;
}
bool cameraOrigin(const std::array<float,16>& matrix, Vec3& result) {
    double a[3][4]{};
    constexpr int rows[] = {0,4,12};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) a[row][col] = matrix[rows[row]+col];
        a[row][3] = -matrix[rows[row]+3];
        for (const auto value : a[row]) if (!std::isfinite(value)) return false;
    }
    for (int col = 0; col < 3; ++col) {
        int pivot = col;
        for (int row = col+1; row < 3; ++row) if (std::abs(a[row][col]) > std::abs(a[pivot][col])) pivot = row;
        if (std::abs(a[pivot][col]) < 0.00000001) return false;
        for (int i = col; i < 4; ++i) std::swap(a[col][i],a[pivot][i]);
        const double divisor = a[col][col];
        for (int i = col; i < 4; ++i) a[col][i] /= divisor;
        for (int row = 0; row < 3; ++row) if (row != col) {
            const double factor = a[row][col];
            for (int i = col; i < 4; ++i) a[row][i] -= factor*a[col][i];
        }
    }
    result = {static_cast<float>(a[0][3]),static_cast<float>(a[1][3]),static_cast<float>(a[2][3])};
    return result.finite() && std::abs(result.x) < 1000000 && std::abs(result.y) < 1000000 && std::abs(result.z) < 1000000;
}
void AimActivation::reset() {
    previous_ = true; latched_ = false; armed_ = false; key_ = 0;
}
bool AimActivation::update(const AimSettings& settings, bool down, bool permitted) {
    if (!settings.enabled || !permitted || !aimKeyAllowed(settings.key)) { reset(); return false; }
    if (key_ != settings.key || toggle_ != settings.toggle) {
        reset(); key_ = settings.key; toggle_ = settings.toggle;
    }
    // A release after opening the menu, changing modes or regaining focus is required.
    if (!armed_) {
        previous_ = down;
        if (!down) armed_ = true;
        return false;
    }
    if (settings.toggle && down && !previous_) latched_ = !latched_;
    previous_ = down;
    return settings.toggle ? latched_ : down;
}
POINT AimMotion::step(Point target, float width, float height, int smoothing, double seconds) {
    POINT result{};
    if (!std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(seconds) || seconds <= 0 ||
        width <= 0 || height <= 0 || !std::isfinite(width) || !std::isfinite(height) ||
        target.x < 0 || target.y < 0 || target.x >= width || target.y >= height || smoothing < 1 || smoothing > 30) {
        reset(); return result;
    }
    // Time-based decay gives the same response at different display refresh rates.
    const double gain = 1.0-std::exp(-std::min(seconds,0.05)*60.0/static_cast<double>(smoothing));
    const double dx = (target.x-width*0.5)*gain+remainderX_, dy = (target.y-height*0.5)*gain+remainderY_;
    result.x = static_cast<LONG>(std::clamp(std::trunc(dx),-80.0,80.0));
    result.y = static_cast<LONG>(std::clamp(std::trunc(dy),-80.0,80.0));
    remainderX_ = std::abs(dx) > 80 ? 0 : dx-result.x;
    remainderY_ = std::abs(dy) > 80 ? 0 : dy-result.y;
    return result;
}
}
