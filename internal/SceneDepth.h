// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#include "Aim.h"
#include <d3d11.h>

namespace cs2 {
class VisibilityEffects;
bool depthAllowsPoint(Vec3 world, const std::array<float,16>& matrix, float sample, float radius);
bool matchDepthProjection(const std::array<float,16>& matrix, bool reversed, std::array<float,16>& result);

class SceneDepth {
    SRWLOCK lock_ = SRWLOCK_INIT;
    ID3D11Device* device_{};
    ID3D11Texture2D* pending_{}, *staging_{};
    ID3D11Texture2D* captured_{};
    struct Pass { ID3D11Texture2D* texture{}; D3D11_VIEWPORT viewport{}; bool hasViewport{}; };
    std::unordered_map<ID3D11DeviceContext*,Pass> passes_;
    struct ContextState { D3D11_VIEWPORT viewport{}; bool hasViewport{}, hasDepthState{}, writesDepth{true}; };
    std::unordered_map<ID3D11DeviceContext*,ContextState> contextStates_;
    std::unordered_map<ID3D11Texture2D*,unsigned> drawCounts_;
    struct ViewportVotes { std::array<D3D11_VIEWPORT,8> values{}; std::array<unsigned,8> draws{}; };
    std::unordered_map<ID3D11Texture2D*,ViewportVotes> viewportVotes_;
    bool capturedReady_{}, sceneContent_{};
    unsigned capturedDraws_{};
    D3D11_VIEWPORT capturedViewport_{}, viewport_{};
    bool capturedHasViewport_{};
    ID3D11Texture2D* sourceCopy_{}, *resolved_{};
    ID3D11ShaderResourceView* sourceView_{};
    ID3D11UnorderedAccessView* resolvedView_{};
    ID3D11ComputeShader* resolveShader_{};
    ID3D11Buffer* resolveConstants_{};
    ID3D11DeviceContext* mappedContext_{};
    D3D11_MAPPED_SUBRESOURCE mapped_{};
    DXGI_FORMAT format_{DXGI_FORMAT_UNKNOWN};
    unsigned width_{}, height_{}, bytesPerPixel_{};
    unsigned readWidth_{}, readHeight_{}, samples_{};
    DXGI_FORMAT sourceFormat_{DXGI_FORMAT_UNKNOWN};
    std::array<float,16> matrix_{};
    std::string status_{"Waiting for rendered scene depth."};
    bool readSample(unsigned x, unsigned y, float& result) const;
    bool sample(Point screen, float& result) const;
    void preserve(ID3D11DeviceContext* context, const Pass& pass);
    void releasePasses();
    void releaseBuffers();
    bool resolve(ID3D11DeviceContext* context, ID3D11Texture2D* source, const D3D11_TEXTURE2D_DESC& desc,
        const std::array<float,16>& matrix);
public:
    ~SceneDepth() { reset(); }
    void expect(ID3D11Device* device, unsigned width, unsigned height);
    void observe(ID3D11DeviceContext* context, ID3D11DepthStencilView* view, bool colourTarget = true);
    void draw(ID3D11DeviceContext* context);
    void viewport(ID3D11DeviceContext* context, UINT count, const D3D11_VIEWPORT* values);
    void depthState(ID3D11DeviceContext* context, ID3D11DepthStencilState* state);
    void cleared(ID3D11DepthStencilView* view, UINT flags, float depth, ID3D11DeviceContext* context = nullptr);
    bool snapshot(ID3D11DeviceContext* context, const std::array<float,16>& matrix);
    bool available() const;
    const std::string& status() const { return status_; }
    std::string describe(const AimTarget& target) const;
    bool findVisible(const AimTarget& target, AimTarget& result, const VisibilityEffects* effects = nullptr,
        Obscuration* obstruction = nullptr) const;
    bool findTrackable(const AimTarget& target, AimTarget& result, const VisibilityEffects* effects = nullptr) const;
    bool visible(const AimTarget& target) const;
    void classify(Frame& frame, const Settings& settings, const VisibilityEffects* effects = nullptr) const;
    void finish();
    void reset();
};
}
