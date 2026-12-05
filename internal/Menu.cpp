#include "Menu.h"

namespace cs2 {
MenuLayout MenuLayout::fit(float width, float height) {
    if (!std::isfinite(width) || !std::isfinite(height) || width < 160 || height < 120) return {};
    const float scale = std::min({1.0f,(width-32)/Width,(height-32)/Height});
    return {(width-Width*scale)*0.5f,(height-Height*scale)*0.5f,scale};
}
Point MenuLayout::local(Point screen) const {
    if (!std::isfinite(scale) || scale <= 0) return {-1,-1};
    return {(screen.x-x)/scale,(screen.y-y)/scale};
}
Point MenuLayout::screen(Point local) const { return {x+local.x*scale,y+local.y*scale}; }
int MenuLayout::rowCount(int page) {
    return page == 0 ? AimRowCount : page == 1 ? VisualRowCount : page == 2 ? StreamerRowCount : 0;
}
MenuBounds MenuLayout::navigation(int page) {
    return page >= 0 && page < 3 ? MenuBounds{17,112.0f+48.0f*static_cast<float>(page),190,42} : MenuBounds{};
}
MenuBounds MenuLayout::navigation(bool aimPage) { return navigation(aimPage ? 0 : 1); }
MenuBounds MenuLayout::action(int index) {
    return index >= 0 && index < 3 ? MenuBounds{244+152.0f*static_cast<float>(index),524,140,34} : MenuBounds{};
}
MenuBounds MenuLayout::row(int page, int index) {
    if (index < 0 || index >= rowCount(page)) return {};
    if (index == 0) return {244,81,320,32};
    if (page == 1) {
        if (index == 8) return {594,126,292,65};
        return {258,126+35.0f*static_cast<float>(index-1),292,29};
    }
    if (page == 2) return {};
    switch (index) {
    case 1: return {258,125,292,29};
    case 2: return {258,165,292,27};
    case 3: return {258,205,292,27};
    case 4: return {258,241,292,27};
    case 5: return {258,349,292,38};
    case 6: return {258,391,292,38};
    case 7: return {258,434,292,27};
    case 14: return {594,427,292,36};
    default: return {594,123+26.0f*static_cast<float>(index-8),292,26};
    }
}
MenuBounds MenuLayout::row(bool aimPage, int index) { return row(aimPage ? 0 : 1,index); }
void MenuController::visible(bool value) {
    state_.visible = value; suspend();
}
void MenuController::suspend() { state_.dragging = -1; state_.binding = false; }
bool MenuController::change(Settings& settings, int direction) {
    const auto number = [&](int& value, int step, int low, int high) {
        const int next = std::clamp(value+direction*step,low,high);
        if (next == value) return false;
        value = next; return true;
    };
    if (state_.page() == 1) {
        bool* flags[] = {&settings.enabled,&settings.boxes,&settings.names,&settings.health,&settings.distances,
            &settings.teammates,&settings.glow,&settings.spottingColors};
        if (state_.selected < 8) { auto& value = *flags[state_.selected]; value = !value; return true; }
        return number(settings.maxDistance,25,0,1000);
    }
    if (state_.page() == 2) { settings.streamerMode = !settings.streamerMode; return true; }
    auto& aim = settings.aim;
    switch (state_.selected) {
    case 0: aim.enabled = !aim.enabled; break;
    case 1: state_.binding = true; return false;
    case 2: aim.toggle = !aim.toggle; break;
    case 3: aim.wallCheck = !aim.wallCheck; break;
    case 4: aim.teamCheck = !aim.teamCheck; break;
    case 5: return number(aim.fov,10,10,600);
    case 6: return number(aim.smoothing,1,1,30);
    case 7: aim.drawFov = !aim.drawFov; break;
    case 14: return number(settings.maxDistance,25,0,1000);
    default: aim.parts ^= 1U<<static_cast<unsigned>(state_.selected-8); break;
    }
    return true;
}
bool MenuController::slide(Settings& settings, float x) {
    const auto row = MenuLayout::row(state_.page(),state_.dragging);
    const bool fov = state_.page() == 0 && state_.dragging == 5;
    const bool smoothing = state_.page() == 0 && state_.dragging == 6;
    int& value = fov ? settings.aim.fov : smoothing ? settings.aim.smoothing : settings.maxDistance;
    const int low = fov ? 10 : smoothing ? 1 : 0, high = fov ? 600 : smoothing ? 30 : 1000;
    const int step = fov ? 10 : smoothing ? 1 : 25;
    const float fraction = std::clamp((x-row.x)/row.width,0.0f,1.0f);
    const int next = std::clamp(low+static_cast<int>(std::lround(fraction*static_cast<float>(high-low)/static_cast<float>(step)))*step,low,high);
    if (value == next) return false;
    value = next; return true;
}
MenuResult MenuController::key(Settings& settings, MenuKey key) {
    MenuResult result;
    if (!state_.visible) return result;
    if (key == MenuKey::Escape) {
        if (state_.binding) state_.binding = false;
        else visible(false);
        return result;
    }
    if (state_.binding) return result;
    state_.dragging = -1;
    const int count = MenuLayout::rowCount(state_.page());
    if (key == MenuKey::Tab) { state_.page((state_.page()+1)%3); state_.selected = 0; }
    else if (key == MenuKey::Up) state_.selected = (state_.selected+count-1)%count;
    else if (key == MenuKey::Down) state_.selected = (state_.selected+1)%count;
    else result.changed = change(settings,key == MenuKey::Left ? -1 : 1);
    return result;
}
MenuResult MenuController::pointer(Settings& settings, const MenuLayout& layout, const MenuPointer& pointer) {
    MenuResult result;
    if (!state_.visible || !pointer.valid || !std::isfinite(pointer.position.x) || !std::isfinite(pointer.position.y) ||
        !std::isfinite(layout.scale) || layout.scale <= 0) { state_.dragging = -1; return result; }
    const Point point = layout.local(pointer.position);
    if (state_.dragging >= 0) {
        if (pointer.down || pointer.released) result.changed = slide(settings,point.x);
        if (!pointer.down || pointer.released) state_.dragging = -1;
        return result;
    }
    if (!pointer.pressed || state_.binding) return result;
    for (int page = 0; page < 3; ++page) if (MenuLayout::navigation(page).contains(point)) {
        state_.page(page); state_.selected = 0; return result;
    }
    if (MenuBounds{878,19,26,26}.contains(point) || MenuLayout::action(2).contains(point)) { visible(false); return result; }
    if (MenuLayout::action(0).contains(point)) { result.reload = true; return result; }
    if (MenuLayout::action(1).contains(point)) { result.unload = true; return result; }
    const int count = MenuLayout::rowCount(state_.page());
    for (int row = 0; row < count; ++row) {
        if (!MenuLayout::row(state_.page(),row).contains(point)) continue;
        state_.selected = row;
        if ((state_.page() == 0 && (row == 5 || row == 6 || row == 14)) || (state_.page() == 1 && row == 8)) {
            state_.dragging = row; result.changed = slide(settings,point.x);
            if (!pointer.down || pointer.released) state_.dragging = -1;
        } else if (state_.page() == 0 && row == 2) {
            if (point.x < 388) return result;
            const bool toggle = point.x >= 471;
            result.changed = settings.aim.toggle != toggle; settings.aim.toggle = toggle;
        } else result.changed = change(settings,1);
        break;
    }
    return result;
}
bool MenuController::bind(Settings& settings, int key) {
    if (!state_.visible || !state_.binding) return false;
    if (key == VK_ESCAPE) { state_.binding = false; return false; }
    if (!aimKeyAllowed(key)) return false;
    state_.binding = false;
    if (settings.aim.key == key) return false;
    settings.aim.key = key; return true;
}
}
