// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#include "Common.h"
#include "Aim.h"
#include "Menu.h"
#include <d3d11.h>
#include <dxgi.h>

namespace cs2 {
struct Color { float r{}, g{}, b{}, a{1}; };
struct Vertex { float x{}, y{}, u{}, v{}, r{}, g{}, b{}, a{}; };
class Renderer {
    struct Glyph { float u0{}, v0{}, u1{}, v1{}, width{}, height{}, advance{}; };
    struct BodySurface {
        std::array<std::array<float,4>,JointCount> joints{};
        Color tint;
        std::array<float,4> shape{};
    };
    struct BodyDraw { BodySurface surface; std::size_t firstVertex{}; };
    ID3D11Device* device_{};
    ID3D11DeviceContext* context_{};
    ID3D11VertexShader* vertexShader_{};
    ID3D11PixelShader* pixelShader_{};
    ID3D11PixelShader* bodyShader_{};
    ID3D11Buffer* bodyConstants_{};
    ID3D11InputLayout* layout_{};
    ID3D11Buffer* vertices_{};
    ID3D11ShaderResourceView* atlas_{};
    ID3D11SamplerState* sampler_{};
    ID3D11BlendState* blend_{};
    ID3D11DepthStencilState* depth_{};
    ID3D11RasterizerState* raster_{};
    std::array<Glyph,225> glyphs_{};
    std::vector<Vertex> batch_;
    std::vector<BodyDraw> bodies_;
    std::size_t capacity_{};
    float width_{}, height_{};
    bool font();
    void triangle(Point a, Point b, Point c, Color color);
    void circle(Point centre, float radius, Color color);
    void body(const Player& player, const Frame& frame, Color color);
    float textWidth(const std::string& value) const;
public:
    ~Renderer() { reset(); }
    bool initialize(IDXGISwapChain* chain);
    void reset();
    void begin(float width, float height);
    bool empty() const { return batch_.empty(); }
    bool clear(IDXGISwapChain* chain);
    void rect(float x, float y, float width, float height, Color color);
    void line(Point a, Point b, float thickness, Color color);
    void text(float x, float y, const std::string& value, Color color, bool centre = false, float scale = 1);
    void frame(const Frame& frame, const Settings& settings);
    void menu(const Settings& settings, const MenuState& state, const std::string& status,
        const std::string& aimStatus = "", const MenuPointer& pointer = {}, const std::string& streamerStatus = "");
    void aimGuide(const Settings& settings, const AimTarget* target);
    bool flush(IDXGISwapChain* chain);
};
}
