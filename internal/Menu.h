#pragma once
#include "Common.h"
#include "Aim.h"

namespace cs2 {
struct MenuBounds {
    float x{}, y{}, width{}, height{};
    bool contains(Point p) const {
        return std::isfinite(p.x) && std::isfinite(p.y) && p.x >= x && p.y >= y && p.x < x+width && p.y < y+height;
    }
};
struct MenuPointer {
    Point position{};
    bool valid{}, down{}, pressed{}, released{};
};
struct MenuLayout {
    static constexpr float Width = 920, Height = 578;
    float x{}, y{}, scale{};
    static MenuLayout fit(float width, float height);
    Point local(Point screen) const;
    Point screen(Point local) const;
    static int rowCount(int page);
    static MenuBounds row(int page, int index);
    static MenuBounds navigation(int page);
    static MenuBounds row(bool aimPage, int index);
    static MenuBounds navigation(bool aimPage);
    static MenuBounds action(int index);
};
struct MenuState {
    bool visible{true}, aimPage{true}, binding{};
    bool streamerPage{};
    int selected{}, dragging{-1};
    int page() const { return aimPage ? 0 : streamerPage ? 2 : 1; }
    void page(int value) { aimPage = value == 0; streamerPage = value == 2; }
};
struct MenuResult {
    bool changed{}, reload{}, unload{};
};
enum class MenuKey { Up, Down, Left, Right, Enter, Tab, Escape };
class MenuController {
    MenuState state_;
    bool change(Settings& settings, int direction);
    bool slide(Settings& settings, float x);
public:
    const MenuState& state() const { return state_; }
    void visible(bool value);
    void suspend();
    void open() { visible(true); }
    void toggle() { visible(!state_.visible); }
    MenuResult key(Settings& settings, MenuKey key);
    MenuResult pointer(Settings& settings, const MenuLayout& layout, const MenuPointer& pointer);
    bool bind(Settings& settings, int key);
};
}
