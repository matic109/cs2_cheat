// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "SceneDepth.h"
#include <d3dcompiler.h>

namespace cs2 {
namespace {
unsigned pixelSize(DXGI_FORMAT format) {
    switch (format) {
    case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT: case DXGI_FORMAT_R32_FLOAT:
    case DXGI_FORMAT_R24G8_TYPELESS: case DXGI_FORMAT_D24_UNORM_S8_UINT: return 4;
    case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return 8;
    case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_D16_UNORM: return 2;
    default: return 0;
    }
}
DXGI_FORMAT typeless(DXGI_FORMAT format) {
    switch (format) {
    case DXGI_FORMAT_D32_FLOAT: return DXGI_FORMAT_R32_TYPELESS;
    case DXGI_FORMAT_D24_UNORM_S8_UINT: return DXGI_FORMAT_R24G8_TYPELESS;
    case DXGI_FORMAT_D16_UNORM: return DXGI_FORMAT_R16_TYPELESS;
    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return DXGI_FORMAT_R32G8X24_TYPELESS;
    default: return format;
    }
}
DXGI_FORMAT readable(DXGI_FORMAT format) {
    switch (typeless(format)) {
    case DXGI_FORMAT_R32_TYPELESS: return DXGI_FORMAT_R32_FLOAT;
    case DXGI_FORMAT_R24G8_TYPELESS: return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    case DXGI_FORMAT_R16_TYPELESS: return DXGI_FORMAT_R16_UNORM;
    case DXGI_FORMAT_R32G8X24_TYPELESS: return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}
struct ComputeState {
    ID3D11DeviceContext* context;
    ID3D11ComputeShader* shader{};
    std::array<ID3D11ClassInstance*,256> instances{};
    UINT instanceCount{256};
    ID3D11ShaderResourceView* source{};
    ID3D11UnorderedAccessView* output{};
    ID3D11Buffer* constants{};
    ID3D11Predicate* predicate{};
    BOOL predicateValue{};
    explicit ComputeState(ID3D11DeviceContext* value) : context(value) {
        context->CSGetShader(&shader,instances.data(),&instanceCount);
        context->CSGetShaderResources(0,1,&source); context->CSGetUnorderedAccessViews(0,1,&output);
        context->CSGetConstantBuffers(0,1,&constants); context->GetPredication(&predicate,&predicateValue);
    }
    ~ComputeState() {
        ID3D11ShaderResourceView* noSource{}; ID3D11UnorderedAccessView* noOutput{};
        context->CSSetShaderResources(0,1,&noSource); context->CSSetUnorderedAccessViews(0,1,&noOutput,nullptr);
        context->CSSetShader(shader,instances.data(),instanceCount);
        context->CSSetShaderResources(0,1,&source); context->CSSetUnorderedAccessViews(0,1,&output,nullptr);
        context->CSSetConstantBuffers(0,1,&constants); context->SetPredication(predicate,predicateValue);
        release(shader); release(source); release(output); release(constants); release(predicate);
        for (UINT i = 0; i < instanceCount; ++i) release(instances[i]);
    }
};
}
bool depthAllowsPoint(Vec3 world, const std::array<float,16>& m, float sample, float radius) {
    if (!world.finite() || !std::isfinite(sample) || sample <= 0 || sample >= 1 ||
        !std::isfinite(radius) || radius < 0 || radius > 12) return false;
    for (const auto value : m) if (!std::isfinite(value)) return false;
    const double w = m[12]*static_cast<double>(world.x)+m[13]*static_cast<double>(world.y)+m[14]*static_cast<double>(world.z)+m[15];
    const double z = m[8]*static_cast<double>(world.x)+m[9]*static_cast<double>(world.y)+m[10]*static_cast<double>(world.z)+m[11];
    const double scale = std::sqrt(static_cast<double>(m[12])*m[12]+static_cast<double>(m[13])*m[13]+static_cast<double>(m[14])*m[14]);
    if (w < 0.01 || scale < 0.000001 || z/w < 0 || z/w > 1) return false;
    const double dz = (static_cast<double>(m[8])*m[12]+static_cast<double>(m[9])*m[13]+static_cast<double>(m[10])*m[14])/scale;
    const double direction = dz*w-z*scale;
    const double nearW = w-radius*scale;
    if (!std::isfinite(direction) || direction == 0 || nearW < 0.01) return false;
    // A joint lies inside the model. Compare its near surface with the scene surface.
    // The derivative identifies normal versus reversed Z without a hard-coded engine convention.
    const double surface = (z-radius*dz)/nearW;
    return direction < 0 ? surface+0.00000012 >= sample : surface-0.00000012 <= sample;
}
void SceneDepth::expect(ID3D11Device* device, unsigned width, unsigned height) {
    if (mappedContext_) { mappedContext_->Unmap(staging_,0); release(mappedContext_); mapped_ = {}; }
    AcquireSRWLockExclusive(&lock_);
    if (device_ != device || width_ != width || height_ != height) {
        release(pending_); releaseBuffers();
        if (device_ != device) { release(resolveShader_); release(resolveConstants_); }
        release(device_); device_ = device;
        if (device_) device_->AddRef();
        width_ = width; height_ = height; format_ = DXGI_FORMAT_UNKNOWN;
    }
    ReleaseSRWLockExclusive(&lock_);
}
void SceneDepth::observe(ID3D11DeviceContext* context, ID3D11DepthStencilView* view) {
    if (!context || !view) return;
    D3D11_DEPTH_STENCIL_VIEW_DESC viewDesc{}; view->GetDesc(&viewDesc);
    if ((viewDesc.ViewDimension != D3D11_DSV_DIMENSION_TEXTURE2D && viewDesc.ViewDimension != D3D11_DSV_DIMENSION_TEXTURE2DMS) ||
        (viewDesc.ViewDimension == D3D11_DSV_DIMENSION_TEXTURE2D && viewDesc.Texture2D.MipSlice != 0)) return;
    ID3D11Resource* resource{}; view->GetResource(&resource);
    ID3D11Texture2D* texture{};
    if (resource) resource->QueryInterface(__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&texture));
    release(resource);
    if (!texture) return;
    D3D11_TEXTURE2D_DESC desc{}; texture->GetDesc(&desc);
    ID3D11Device* device{}; context->GetDevice(&device);
    AcquireSRWLockExclusive(&lock_);
    const double aspectError = std::abs(static_cast<double>(desc.Width)*height_-static_cast<double>(desc.Height)*width_);
    if (device == device_ && width_ && height_ && desc.Width >= width_/4 && desc.Width <= width_*2 &&
        desc.Height >= height_/4 && desc.Height <= height_*2 && aspectError <= static_cast<double>(desc.Height)*width_*0.01 &&
        desc.SampleDesc.Count >= 1 && desc.SampleDesc.Count <= 16 &&
        desc.MipLevels == 1 && desc.ArraySize == 1 && pixelSize(desc.Format) &&
        static_cast<std::uint64_t>(desc.Width)*desc.Height*pixelSize(desc.Format) <= 128ULL*1024*1024) {
        release(pending_); pending_ = texture; texture = nullptr;
    }
    ReleaseSRWLockExclusive(&lock_);
    release(device); release(texture);
}
void SceneDepth::releaseBuffers() {
    release(staging_); release(sourceCopy_); release(resolved_); release(sourceView_); release(resolvedView_);
    readWidth_ = readHeight_ = samples_ = 0; sourceFormat_ = DXGI_FORMAT_UNKNOWN;
}
bool SceneDepth::resolve(ID3D11DeviceContext* context, ID3D11Texture2D* source, const D3D11_TEXTURE2D_DESC& desc,
    const std::array<float,16>& matrix) {
    if (!resolveShader_) {
        static constexpr char shader[] =
            "Texture2DMS<float> inputDepth:register(t0); RWTexture2D<float> outputDepth:register(u0);"
            "cbuffer Params:register(b0){uint width;uint height;uint samples;uint reversed;}"
            "[numthreads(8,8,1)] void main(uint3 id:SV_DispatchThreadID){"
            "if(id.x>=width||id.y>=height)return; float d=reversed?0.0:1.0;"
            "for(uint i=0;i<samples;++i){float v=inputDepth.Load(int2(id.xy),i); d=reversed?max(d,v):min(d,v);}"
            "outputDepth[id.xy]=d;}";
        ID3DBlob* code{}, *error{};
        const auto compiled = D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_ENABLE_STRICTNESS,0,&code,&error);
        release(error);
        if (FAILED(compiled)) { release(code); return false; }
        const auto created = device_->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&resolveShader_);
        release(code);
        if (FAILED(created)) return false;
    }
    if (!resolveConstants_) {
        D3D11_BUFFER_DESC buffer{}; buffer.ByteWidth = 16; buffer.Usage = D3D11_USAGE_DEFAULT; buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(device_->CreateBuffer(&buffer,nullptr,&resolveConstants_))) return false;
    }
    if (!sourceCopy_) {
        auto copy = desc; copy.Format = typeless(desc.Format); copy.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        copy.Usage = D3D11_USAGE_DEFAULT; copy.CPUAccessFlags = copy.MiscFlags = 0;
        if (FAILED(device_->CreateTexture2D(&copy,nullptr,&sourceCopy_))) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{}; srv.Format = readable(desc.Format); srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        if (FAILED(device_->CreateShaderResourceView(sourceCopy_,&srv,&sourceView_))) { release(sourceCopy_); return false; }
        auto output = desc; output.Format = DXGI_FORMAT_R32_FLOAT; output.SampleDesc = {1,0};
        output.Usage = D3D11_USAGE_DEFAULT; output.BindFlags = D3D11_BIND_UNORDERED_ACCESS; output.CPUAccessFlags = output.MiscFlags = 0;
        if (FAILED(device_->CreateTexture2D(&output,nullptr,&resolved_)) ||
            FAILED(device_->CreateUnorderedAccessView(resolved_,nullptr,&resolvedView_))) {
            release(sourceCopy_); release(sourceView_); release(resolved_); release(resolvedView_); return false;
        }
    }
    Vec3 eye;
    if (!cameraOrigin(matrix,eye)) return false;
    const double cameraZ = matrix[8]*static_cast<double>(eye.x)+matrix[9]*static_cast<double>(eye.y)+matrix[10]*static_cast<double>(eye.z)+matrix[11];
    if (!std::isfinite(cameraZ) || cameraZ == 0) return false;
    const std::array<UINT,4> constants{desc.Width,desc.Height,desc.SampleDesc.Count,cameraZ > 0 ? 1U : 0U};
    context->CopyResource(sourceCopy_,source);
    {
        ComputeState restore(context);
        context->SetPredication(nullptr,FALSE);
        context->UpdateSubresource(resolveConstants_,0,nullptr,constants.data(),0,0);
        context->CSSetShader(resolveShader_,nullptr,0); context->CSSetConstantBuffers(0,1,&resolveConstants_);
        context->CSSetShaderResources(0,1,&sourceView_); context->CSSetUnorderedAccessViews(0,1,&resolvedView_,nullptr);
        context->Dispatch((desc.Width+7)/8,(desc.Height+7)/8,1);
    }
    context->CopyResource(staging_,resolved_);
    return true;
}
bool SceneDepth::snapshot(ID3D11DeviceContext* context, const std::array<float,16>& matrix) {
    if (mappedContext_) { mappedContext_->Unmap(staging_,0); release(mappedContext_); mapped_ = {}; }
    AcquireSRWLockExclusive(&lock_);
    ID3D11Texture2D* source = pending_; pending_ = nullptr;
    ReleaseSRWLockExclusive(&lock_);
    if (!source || !context) { release(source); return false; }
    ID3D11Device* contextDevice{}; context->GetDevice(&contextDevice);
    const bool sameDevice = contextDevice == device_;
    release(contextDevice);
    if (!sameDevice) { release(source); return false; }
    D3D11_TEXTURE2D_DESC desc{}; source->GetDesc(&desc);
    if (!staging_ || desc.Format != sourceFormat_ || desc.Width != readWidth_ || desc.Height != readHeight_ || desc.SampleDesc.Count != samples_) {
        releaseBuffers();
        auto staging = desc;
        if (desc.SampleDesc.Count > 1) { staging.Format = DXGI_FORMAT_R32_FLOAT; staging.SampleDesc = {1,0}; }
        staging.Usage = D3D11_USAGE_STAGING; staging.BindFlags = 0; staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ; staging.MiscFlags = 0;
        if (FAILED(device_->CreateTexture2D(&staging,nullptr,&staging_))) { release(source); return false; }
        format_ = staging.Format; bytesPerPixel_ = pixelSize(format_);
        sourceFormat_ = desc.Format; readWidth_ = desc.Width; readHeight_ = desc.Height; samples_ = desc.SampleDesc.Count;
    }
    // Depth/stencil copies require a whole subresource. Read back only during active assistance.
    if (desc.SampleDesc.Count > 1) {
        if (!resolve(context,source,desc,matrix)) { release(source); return false; }
    } else context->CopyResource(staging_,source);
    release(source);
    if (FAILED(context->Map(staging_,0,D3D11_MAP_READ,0,&mapped_))) { mapped_ = {}; return false; }
    mappedContext_ = context; mappedContext_->AddRef();
    matrix_ = matrix;
    return true;
}
bool SceneDepth::visible(const AimTarget& target) const {
    if (!mappedContext_ || !mapped_.pData || !bytesPerPixel_ || !std::isfinite(target.screen.x) || !std::isfinite(target.screen.y) ||
        target.screen.x < 0 || target.screen.y < 0 || target.screen.x >= width_ || target.screen.y >= height_ ||
        mapped_.RowPitch < static_cast<std::size_t>(readWidth_)*bytesPerPixel_) return false;
    const auto x = std::min(readWidth_-1,static_cast<unsigned>(target.screen.x*readWidth_/width_));
    const auto y = std::min(readHeight_-1,static_cast<unsigned>(target.screen.y*readHeight_/height_));
    const auto* pixel = static_cast<const std::uint8_t*>(mapped_.pData)+static_cast<std::size_t>(y)*mapped_.RowPitch+x*bytesPerPixel_;
    float depth{};
    if (bytesPerPixel_ == 2) {
        std::uint16_t value{}; std::memcpy(&value,pixel,sizeof(value)); depth = static_cast<float>(value)/65535.0f;
    } else if (format_ == DXGI_FORMAT_R24G8_TYPELESS || format_ == DXGI_FORMAT_D24_UNORM_S8_UINT) {
        std::uint32_t value{}; std::memcpy(&value,pixel,sizeof(value)); depth = static_cast<float>(value&0xFFFFFF)/16777215.0f;
    } else std::memcpy(&depth,pixel,sizeof(depth));
    static constexpr float radii[JointCount] = {4.5f,3.0f,8.0f,7.0f,3.5f,3.0f,2.5f,3.5f,3.0f,2.5f,4.5f,4.0f,3.0f,4.5f,4.0f,3.0f};
    return target.joint < JointCount && depthAllowsPoint(target.world,matrix_,depth,radii[target.joint]);
}
void SceneDepth::finish() {
    if (mappedContext_) { mappedContext_->Unmap(staging_,0); release(mappedContext_); }
    mapped_ = {};
    AcquireSRWLockExclusive(&lock_);
    release(pending_);
    ReleaseSRWLockExclusive(&lock_);
}
void SceneDepth::reset() {
    finish();
    AcquireSRWLockExclusive(&lock_);
    releaseBuffers(); release(resolveShader_); release(resolveConstants_); release(device_);
    width_ = height_ = bytesPerPixel_ = 0; format_ = DXGI_FORMAT_UNKNOWN;
    ReleaseSRWLockExclusive(&lock_);
}
}
