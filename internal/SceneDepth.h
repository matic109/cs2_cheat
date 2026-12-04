// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#include "Aim.h"
#include <d3d11.h>

namespace cs2 {
bool depthAllowsPoint(Vec3 world, const std::array<float,16>& matrix, float sample, float radius);

class SceneDepth {
    SRWLOCK lock_ = SRWLOCK_INIT;
    ID3D11Device* device_{};
    ID3D11Texture2D* pending_{}, *staging_{};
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
    void releaseBuffers();
    bool resolve(ID3D11DeviceContext* context, ID3D11Texture2D* source, const D3D11_TEXTURE2D_DESC& desc,
        const std::array<float,16>& matrix);
public:
    ~SceneDepth() { reset(); }
    void expect(ID3D11Device* device, unsigned width, unsigned height);
    void observe(ID3D11DeviceContext* context, ID3D11DepthStencilView* view);
    bool snapshot(ID3D11DeviceContext* context, const std::array<float,16>& matrix);
    bool visible(const AimTarget& target) const;
    void finish();
    void reset();
};
}
