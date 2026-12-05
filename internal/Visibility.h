// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#include "Aim.h"

namespace cs2 {
using SmokeDensityQuery = float (*)(const Vec3&, const Vec3&, Vec3*);
FlashState flashState(float overlayAlpha, float screenshotAlpha);
FlashState readFlashState(std::uintptr_t pawn, const Offsets& offsets);
SmokeDensityQuery resolveSmokeQuery(std::uintptr_t module);

class VisibilityEffects {
    Vec3 eye_{};
    FlashState flash_{FlashState::Unknown};
    SmokeDensityQuery smoke_{};
    bool camera_{};
public:
    VisibilityEffects(const Frame& frame, SmokeDensityQuery smoke)
        : flash_(frame.flash), smoke_(smoke), camera_(cameraOrigin(frame.matrix,eye_)) {}
    FlashState flash() const { return flash_; }
    bool available() const { return flash_ != FlashState::Unknown && camera_ && smoke_; }
    Obscuration point(Vec3 world) const;
    bool clear(Vec3 world) const { return point(world) == Obscuration::Clear; }
};
}
