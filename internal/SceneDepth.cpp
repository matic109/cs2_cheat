// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "SceneDepth.h"
#include "Visibility.h"
#include <d3dcompiler.h>

namespace cs2 {
namespace {
constexpr double DepthTolerance = 0.00000012;
struct DepthRange { double front{}; bool reversed{}; };
bool pointDepthRange(Vec3 world, const std::array<float,16>& m, float radius, DepthRange& result) {
    if (!world.finite() || !std::isfinite(radius) || radius < 0 || radius > 12) return false;
    for (const auto value : m) if (!std::isfinite(value)) return false;
    const double w = m[12]*static_cast<double>(world.x)+m[13]*static_cast<double>(world.y)+m[14]*static_cast<double>(world.z)+m[15];
    const double z = m[8]*static_cast<double>(world.x)+m[9]*static_cast<double>(world.y)+m[10]*static_cast<double>(world.z)+m[11];
    const double scale = std::sqrt(static_cast<double>(m[12])*m[12]+static_cast<double>(m[13])*m[13]+static_cast<double>(m[14])*m[14]);
    if (w < 0.01 || scale < 0.000001 || z/w < 0 || z/w > 1) return false;
    const double dz = (static_cast<double>(m[8])*m[12]+static_cast<double>(m[9])*m[13]+static_cast<double>(m[10])*m[14])/scale;
    const double direction = dz*w-z*scale;
    const double nearW = w-radius*scale;
    if (!std::isfinite(direction) || direction == 0 || nearW < 0.01) return false;
    result = {(z-radius*dz)/nearW,direction < 0};
    return std::isfinite(result.front);
}
bool unobstructed(const DepthRange& range, float sample, double tolerance) {
    return range.reversed ? range.front+tolerance >= sample : range.front-tolerance <= sample;
}
// Store the convention on its resource so deferred contexts and alternate DSVs share it.
constexpr GUID DepthClearTag{0x3b1d7026,0xe598,0x4d28,{0xa6,0xcf,0x90,0x36,0xc5,0x49,0xf8,0x12}};
std::string depthFailure(const char* operation, HRESULT result) {
    char text[160]{};
    std::snprintf(text,sizeof(text),"%s (0x%08lX)",operation,static_cast<unsigned long>(result));
    return text;
}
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
bool matchDepthProjection(const std::array<float,16>& matrix, bool reversed, std::array<float,16>& result) {
    result = {};
    for (const auto value : matrix) if (!std::isfinite(value)) return false;
    Vec3 eye;
    if (!cameraOrigin(matrix,eye)) return false;
    const double cameraZ = matrix[8]*static_cast<double>(eye.x)+matrix[9]*static_cast<double>(eye.y)+
        matrix[10]*static_cast<double>(eye.z)+matrix[11];
    if (!std::isfinite(cameraZ) || std::abs(cameraZ) < 0.000001) return false;
    result = matrix;
    if ((cameraZ > 0) != reversed)
        for (std::size_t i = 0; i < 4; ++i) result[8+i] = matrix[12+i]-matrix[8+i];
    return true;
}
bool depthAllowsPoint(Vec3 world, const std::array<float,16>& m, float sample, float radius) {
    DepthRange range;
    return std::isfinite(sample) && sample > 0 && sample < 1 && pointDepthRange(world,m,radius,range) &&
        unobstructed(range,sample,DepthTolerance);
}
void SceneDepth::expect(ID3D11Device* device, unsigned width, unsigned height) {
    if (mappedContext_) { mappedContext_->Unmap(staging_,0); release(mappedContext_); mapped_ = {}; }
    AcquireSRWLockExclusive(&lock_);
    if (device_ != device || width_ != width || height_ != height) {
        release(pending_); release(captured_); releasePasses(); capturedReady_ = false; releaseBuffers();
        if (device_ != device) { release(resolveShader_); release(resolveConstants_); }
        release(device_); device_ = device;
        if (device_) device_->AddRef();
        width_ = width; height_ = height; format_ = DXGI_FORMAT_UNKNOWN;
    }
    ReleaseSRWLockExclusive(&lock_);
}
void SceneDepth::preserve(ID3D11DeviceContext* context, const Pass& pass) {
    const auto count = drawCounts_.find(pass.texture);
    if (!context || !pass.texture || count == drawCounts_.end() || !count->second || !device_) return;
    D3D11_TEXTURE2D_DESC desc{}; pass.texture->GetDesc(&desc);
    const auto error = [&](const D3D11_TEXTURE2D_DESC& value) {
        return std::abs(static_cast<double>(value.Width)-width_)+std::abs(static_cast<double>(value.Height)-height_);
    };
    D3D11_TEXTURE2D_DESC previous{};
    if (captured_) captured_->GetDesc(&previous);
    if (capturedReady_ && (error(desc) > error(previous) ||
        (error(desc) == error(previous) && count->second < capturedDraws_))) return;
    if (!captured_ || desc.Width != previous.Width || desc.Height != previous.Height || desc.Format != previous.Format ||
        desc.SampleDesc.Count != previous.SampleDesc.Count || desc.SampleDesc.Quality != previous.SampleDesc.Quality) {
        auto copy = desc; copy.Usage = D3D11_USAGE_DEFAULT; copy.CPUAccessFlags = copy.MiscFlags = 0;
        ID3D11Texture2D* texture{};
        if (FAILED(device_->CreateTexture2D(&copy,nullptr,&texture))) return;
        release(captured_); captured_ = texture;
    }
    float clear{}; UINT size = sizeof(clear);
    if (SUCCEEDED(pass.texture->GetPrivateData(DepthClearTag,&size,&clear)) && size == sizeof(clear))
        captured_->SetPrivateData(DepthClearTag,sizeof(clear),&clear);
    else captured_->SetPrivateData(DepthClearTag,0,nullptr);
    context->CopyResource(captured_,pass.texture);
    capturedDraws_ = count->second; capturedReady_ = true;
    capturedViewport_ = pass.viewport; capturedHasViewport_ = pass.hasViewport;
    const auto votes = viewportVotes_.find(pass.texture);
    if (votes != viewportVotes_.end()) {
        const auto best = std::max_element(votes->second.draws.begin(),votes->second.draws.end());
        if (*best) {
            capturedViewport_ = votes->second.values[static_cast<std::size_t>(best-votes->second.draws.begin())];
            capturedHasViewport_ = true;
        }
    }
}
void SceneDepth::releasePasses() {
    for (auto& item : passes_) release(item.second.texture);
    for (const auto& item : drawCounts_) { auto* texture = item.first; release(texture); }
    passes_.clear(); drawCounts_.clear(); viewportVotes_.clear(); contextStates_.clear();
}
void SceneDepth::observe(ID3D11DeviceContext* context, ID3D11DepthStencilView* view, bool colourTarget) {
    if (!context) return;
    ID3D11Texture2D* texture{};
    if (view && colourTarget) {
        D3D11_DEPTH_STENCIL_VIEW_DESC viewDesc{}; view->GetDesc(&viewDesc);
        if (viewDesc.ViewDimension == D3D11_DSV_DIMENSION_TEXTURE2DMS ||
            (viewDesc.ViewDimension == D3D11_DSV_DIMENSION_TEXTURE2D && viewDesc.Texture2D.MipSlice == 0)) {
            ID3D11Resource* resource{}; view->GetResource(&resource);
            if (resource) resource->QueryInterface(__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&texture));
            release(resource);
        }
    }
    D3D11_TEXTURE2D_DESC desc{}; if (texture) texture->GetDesc(&desc);
    ID3D11Device* device{}; if (texture) context->GetDevice(&device);
    AcquireSRWLockExclusive(&lock_);
    const auto active = passes_.find(context);
    if (active != passes_.end() && texture && active->second.texture == texture) {
        ReleaseSRWLockExclusive(&lock_); release(device); release(texture); return;
    }
    // Rebinding the same texture does not end a pass; copy only before a real switch or clear.
    if (active != passes_.end()) { preserve(context,active->second); release(active->second.texture); passes_.erase(active); }
    const double aspectError = std::abs(static_cast<double>(desc.Width)*height_-static_cast<double>(desc.Height)*width_);
    if (texture && device == device_ && width_ && height_ && desc.Width >= width_/4 && desc.Width <= width_*2 &&
        desc.Height >= height_/4 && desc.Height <= height_*2 && aspectError <= static_cast<double>(desc.Height)*width_*0.01 &&
        desc.SampleDesc.Count >= 1 && desc.SampleDesc.Count <= 16 &&
        desc.MipLevels == 1 && desc.ArraySize == 1 && pixelSize(desc.Format) &&
        static_cast<std::uint64_t>(desc.Width)*desc.Height*pixelSize(desc.Format) <= 128ULL*1024*1024) {
        // Keep the first scene-sized depth; later effects can omit walls even at the same size.
        D3D11_TEXTURE2D_DESC previous{};
        if (pending_) pending_->GetDesc(&previous);
        const auto error = [&](const D3D11_TEXTURE2D_DESC& d) {
            return std::abs(static_cast<double>(d.Width)-width_)+std::abs(static_cast<double>(d.Height)-height_);
        };
        if (!pending_ || error(desc) < error(previous)) {
            release(pending_); pending_ = texture; pending_->AddRef();
        }
        if (passes_.size() < 64) { passes_[context].texture = texture; texture = nullptr; }
    }
    ReleaseSRWLockExclusive(&lock_);
    release(device); release(texture);
}
void SceneDepth::draw(ID3D11DeviceContext* context) {
    if (!context) return;
    AcquireSRWLockExclusive(&lock_);
    const auto active = passes_.find(context);
    if (active != passes_.end()) {
        const auto saved = contextStates_.find(context);
        bool writesDepth = true;
        if (saved != contextStates_.end() && saved->second.hasDepthState) writesDepth = saved->second.writesDepth;
        else {
            ID3D11DepthStencilState* state{}; UINT stencil{};
            context->OMGetDepthStencilState(&state,&stencil);
            if (state) {
                D3D11_DEPTH_STENCIL_DESC desc{}; state->GetDesc(&desc);
                writesDepth = desc.DepthEnable && desc.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL;
                release(state);
            }
        }
        if (writesDepth &&
            (drawCounts_.size() < 128 || drawCounts_.find(active->second.texture) != drawCounts_.end())) {
            if (drawCounts_.find(active->second.texture) == drawCounts_.end()) active->second.texture->AddRef();
            auto& count = drawCounts_[active->second.texture];
            if (count < UINT32_MAX) ++count;
            UINT viewports = 1; D3D11_VIEWPORT viewport{};
            if (saved != contextStates_.end() && saved->second.hasViewport) viewport = saved->second.viewport;
            else context->RSGetViewports(&viewports,&viewport);
            if (viewports == 1 && std::isfinite(viewport.Width) && std::isfinite(viewport.Height) &&
                std::isfinite(viewport.TopLeftX) && std::isfinite(viewport.TopLeftY) &&
                std::isfinite(viewport.MinDepth) && std::isfinite(viewport.MaxDepth) &&
                viewport.Width > 0 && viewport.Height > 0 && viewport.TopLeftX >= 0 && viewport.TopLeftY >= 0 &&
                viewport.MinDepth >= 0 && viewport.MaxDepth <= 1 && viewport.MinDepth < viewport.MaxDepth) {
                active->second.viewport = viewport; active->second.hasViewport = true;
                // Later sky/weapon draws can use a different depth range on the same texture.
                auto& votes = viewportVotes_[active->second.texture];
                for (std::size_t i = 0; i < votes.values.size(); ++i) {
                    const auto& value = votes.values[i];
                    if (votes.draws[i] && (value.TopLeftX != viewport.TopLeftX || value.TopLeftY != viewport.TopLeftY ||
                        value.Width != viewport.Width || value.Height != viewport.Height ||
                        value.MinDepth != viewport.MinDepth || value.MaxDepth != viewport.MaxDepth)) continue;
                    votes.values[i] = viewport;
                    if (votes.draws[i] < UINT32_MAX) ++votes.draws[i];
                    break;
                }
            }
        }
    }
    ReleaseSRWLockExclusive(&lock_);
}
void SceneDepth::viewport(ID3D11DeviceContext* context, UINT count, const D3D11_VIEWPORT* values) {
    if (!context) return;
    AcquireSRWLockExclusive(&lock_);
    if (contextStates_.size() < 64 || contextStates_.find(context) != contextStates_.end()) {
        auto& state = contextStates_[context];
        state.hasViewport = count == 1 && values;
        if (state.hasViewport) state.viewport = values[0];
    }
    ReleaseSRWLockExclusive(&lock_);
}
void SceneDepth::depthState(ID3D11DeviceContext* context, ID3D11DepthStencilState* value) {
    if (!context) return;
    D3D11_DEPTH_STENCIL_DESC desc{}; desc.DepthEnable = TRUE; desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    if (value) value->GetDesc(&desc);
    AcquireSRWLockExclusive(&lock_);
    if (contextStates_.size() < 64 || contextStates_.find(context) != contextStates_.end()) {
        auto& state = contextStates_[context]; state.hasDepthState = true;
        state.writesDepth = desc.DepthEnable && desc.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL;
    }
    ReleaseSRWLockExclusive(&lock_);
}
void SceneDepth::cleared(ID3D11DepthStencilView* view, UINT flags, float depth, ID3D11DeviceContext* context) {
    if (!view || !(flags&D3D11_CLEAR_DEPTH) || !std::isfinite(depth)) return;
    ID3D11Resource* resource{}; view->GetResource(&resource);
    ID3D11Texture2D* texture{};
    if (resource) resource->QueryInterface(__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&texture));
    AcquireSRWLockExclusive(&lock_);
    if (context) {
        const auto active = passes_.find(context);
        if (active != passes_.end() && active->second.texture == texture) preserve(context,active->second);
    }
    const auto count = drawCounts_.find(texture);
    if (count != drawCounts_.end()) count->second = 0;
    viewportVotes_.erase(texture);
    ReleaseSRWLockExclusive(&lock_);
    if (resource) resource->SetPrivateData(DepthClearTag,sizeof(depth),&depth);
    release(texture);
    release(resource);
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
    sceneContent_ = false;
    if (mappedContext_) { mappedContext_->Unmap(staging_,0); release(mappedContext_); mapped_ = {}; }
    AcquireSRWLockExclusive(&lock_);
    const auto active = passes_.find(context);
    if (active != passes_.end()) preserve(context,active->second);
    const bool preserved = capturedReady_;
    ID3D11Texture2D* source = preserved ? captured_ : pending_;
    if (source) source->AddRef();
    release(pending_);
    const auto viewport = preserved && capturedHasViewport_ ? capturedViewport_ : D3D11_VIEWPORT{};
    const auto drawCount = capturedDraws_;
    capturedReady_ = false;
    ReleaseSRWLockExclusive(&lock_);
    if (!source || !context) { release(source); status_ = "No current-frame scene depth was captured."; return false; }
    ID3D11Device* contextDevice{}; context->GetDevice(&contextDevice);
    const bool sameDevice = contextDevice == device_;
    release(contextDevice);
    if (!sameDevice) { release(source); status_ = "Scene depth belongs to another graphics device."; return false; }
    float clearDepth{};
    UINT clearSize = sizeof(clearDepth);
    const bool knownConvention = SUCCEEDED(source->GetPrivateData(DepthClearTag,&clearSize,&clearDepth)) && clearSize == sizeof(clearDepth);
    auto projection = matrix;
    if (knownConvention) {
        if ((clearDepth != 0 && clearDepth != 1) || !matchDepthProjection(matrix,clearDepth == 0,projection)) {
            release(source); status_ = "Unsupported scene depth convention or camera projection."; return false;
        }
    }
    D3D11_TEXTURE2D_DESC desc{}; source->GetDesc(&desc);
    viewport_ = {0,0,static_cast<float>(desc.Width),static_cast<float>(desc.Height),0,1};
    if (viewport.Width > 0 && viewport.Height > 0 && viewport.TopLeftX+viewport.Width <= desc.Width &&
        viewport.TopLeftY+viewport.Height <= desc.Height) viewport_ = viewport;
    // The render pass can reserve only part of the hardware depth range or texture.
    for (std::size_t i = 0; i < 4; ++i)
        projection[8+i] = viewport_.MinDepth*matrix[12+i]+(viewport_.MaxDepth-viewport_.MinDepth)*projection[8+i];
    if (!staging_ || desc.Format != sourceFormat_ || desc.Width != readWidth_ || desc.Height != readHeight_ || desc.SampleDesc.Count != samples_) {
        releaseBuffers();
        auto staging = desc;
        if (desc.SampleDesc.Count > 1) { staging.Format = DXGI_FORMAT_R32_FLOAT; staging.SampleDesc = {1,0}; }
        staging.Usage = D3D11_USAGE_STAGING; staging.BindFlags = 0; staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ; staging.MiscFlags = 0;
        const auto created = device_->CreateTexture2D(&staging,nullptr,&staging_);
        if (FAILED(created)) { release(source); status_ = depthFailure("Depth staging texture failed",created); return false; }
        format_ = staging.Format; bytesPerPixel_ = pixelSize(format_);
        sourceFormat_ = desc.Format; readWidth_ = desc.Width; readHeight_ = desc.Height; samples_ = desc.SampleDesc.Count;
    }
    // Share one current-frame readback between visibility colors and aim assistance.
    if (desc.SampleDesc.Count > 1) {
        if (!resolve(context,source,desc,projection)) { release(source); status_ = "MSAA scene depth resolve failed."; return false; }
    } else context->CopyResource(staging_,source);
    release(source);
    const auto mapped = context->Map(staging_,0,D3D11_MAP_READ,0,&mapped_);
    if (FAILED(mapped)) { mapped_ = {}; status_ = depthFailure("Scene depth readback failed",mapped); return false; }
    mappedContext_ = context; mappedContext_->AddRef();
    matrix_ = projection;
    for (unsigned y = 0; y < 16 && !sceneContent_; ++y) for (unsigned x = 0; x < 16; ++x) {
        float depth{};
        if (readSample(x*(readWidth_-1)/15,y*(readHeight_-1)/15,depth) && depth > 0 && depth < 1) {
            sceneContent_ = true; break;
        }
    }
    status_ = "Scene depth "+std::to_string(readWidth_)+"x"+std::to_string(readHeight_)+" / "+std::to_string(samples_)+"x"+
        (knownConvention ? (clearDepth == 0 ? " / reversed Z" : " / normal Z") : " / matrix-inferred Z")+
        (preserved ? " / preserved ("+std::to_string(drawCount)+" draws)" : " / present buffer");
    return true;
}
bool SceneDepth::available() const {
    return mappedContext_ && mapped_.pData && bytesPerPixel_ && width_ && height_ && readWidth_ && readHeight_ &&
        mapped_.RowPitch >= static_cast<std::size_t>(readWidth_)*bytesPerPixel_;
}
bool SceneDepth::readSample(unsigned x, unsigned y, float& depth) const {
    depth = 0;
    if (!available() || x >= readWidth_ || y >= readHeight_) return false;
    const auto* pixel = static_cast<const std::uint8_t*>(mapped_.pData)+static_cast<std::size_t>(y)*mapped_.RowPitch+x*bytesPerPixel_;
    if (bytesPerPixel_ == 2) {
        std::uint16_t value{}; std::memcpy(&value,pixel,sizeof(value)); depth = static_cast<float>(value)/65535.0f;
    } else if (format_ == DXGI_FORMAT_R24G8_TYPELESS || format_ == DXGI_FORMAT_D24_UNORM_S8_UINT) {
        std::uint32_t value{}; std::memcpy(&value,pixel,sizeof(value)); depth = static_cast<float>(value&0xFFFFFF)/16777215.0f;
    } else std::memcpy(&depth,pixel,sizeof(depth));
    return std::isfinite(depth) && depth >= 0 && depth <= 1;
}
bool SceneDepth::sample(Point screen, float& depth) const {
    depth = 0;
    if (!available() || !std::isfinite(screen.x) || !std::isfinite(screen.y) ||
        screen.x < 0 || screen.y < 0 || screen.x >= width_ || screen.y >= height_) return false;
    const auto x = std::min(readWidth_-1,static_cast<unsigned>(viewport_.TopLeftX+screen.x*viewport_.Width/width_));
    const auto y = std::min(readHeight_-1,static_cast<unsigned>(viewport_.TopLeftY+screen.y*viewport_.Height/height_));
    return readSample(x,y,depth);
}
bool SceneDepth::findVisible(const AimTarget& target, AimTarget& result, const VisibilityEffects* effects,
    Obscuration* obstruction) const {
    result = {};
    if (obstruction) *obstruction = Obscuration::Clear;
    if (!available() || target.joint >= JointCount || !target.world.finite()) return false;
    static constexpr float radii[JointCount] = {4.5f,3.0f,8.0f,7.0f,3.5f,3.0f,2.5f,3.5f,3.0f,2.5f,4.5f,4.0f,3.0f,4.5f,4.0f,3.0f};
    const float radius = radii[target.joint];
    const auto test = [&](Vec3 world, float surfaceRadius, AimTarget& point) {
        Point screen;
        float depth{};
        DepthRange range;
        const double tolerance = bytesPerPixel_ == 2 ? 0.5/65535.0 : DepthTolerance;
        if (!project(world,matrix_,static_cast<float>(width_),static_cast<float>(height_),screen) ||
            !sample(screen,depth) || !pointDepthRange(world,matrix_,surfaceRadius,range)) return false;
        const bool farClear = depth == (range.reversed ? 0.0f : 1.0f);
        // World-only depth need not contain the character. Only nearer geometry occludes it.
        if ((farClear && !sceneContent_) || !unobstructed(range,depth,tolerance)) return false;
        if (effects) {
            const auto obscuration = effects->point(world);
            if (obscuration != Obscuration::Clear) {
                if (obstruction && (*obstruction != Obscuration::Unknown || obscuration == Obscuration::Unknown))
                    *obstruction = obscuration;
                return false;
            }
        }
        const float dx = screen.x-width_*0.5f, dy = screen.y-height_*0.5f;
        point = {screen,world,target.pawn,target.joint,dx*dx+dy*dy,target.preferred};
        return std::isfinite(point.score);
    };
    AimTarget centre;
    if (test(target.world,radius,centre)) { result = centre; return true; }

    Vec3 right{matrix_[0],matrix_[1],matrix_[2]}, up{matrix_[4],matrix_[5],matrix_[6]};
    const float rightLength = distance(right,{}), upLength = distance(up,{});
    if (!std::isfinite(rightLength) || !std::isfinite(upLength) || rightLength < 0.000001f || upLength < 0.000001f) return false;
    right = {right.x/rightLength,right.y/rightLength,right.z/rightLength};
    up = {up.x/upLength,up.y/upLength,up.z/upLength};
    // Probe inside this part, never a screen-space neighborhood that could spill past cover.
    static constexpr Point offsets[] = {{0.7f,0},{-0.7f,0},{0,0.7f},{0,-0.7f},
        {0.49f,0.49f},{-0.49f,0.49f},{0.49f,-0.49f},{-0.49f,-0.49f},
        {0.9f,0},{-0.9f,0},{0,0.9f},{0,-0.9f},
        {0.63f,0.63f},{-0.63f,0.63f},{0.63f,-0.63f},{-0.63f,-0.63f},
        {0.98f,0},{-0.98f,0},{0,0.98f},{0,-0.98f},
        {0.69f,0.69f},{-0.69f,0.69f},{0.69f,-0.69f},{-0.69f,-0.69f}};
    bool found = false;
    for (const auto offset : offsets) {
        const Vec3 delta{radius*(right.x*offset.x+up.x*offset.y),radius*(right.y*offset.x+up.y*offset.y),
            radius*(right.z*offset.x+up.z*offset.y)};
        const float surface = std::sqrt(std::max(0.0f,radius*radius-(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z)));
        AimTarget point;
        if (test(target.world+delta,surface,point) && (!found || point.score < result.score)) {
            result = point; found = true;
        }
    }
    return found;
}
bool SceneDepth::findTrackable(const AimTarget& target, AimTarget& result, const VisibilityEffects* effects) const {
    // Cover under the crosshair must not hide an exposed point elsewhere on the enemy.
    return findVisible(target,result,effects);
}
bool SceneDepth::visible(const AimTarget& target) const {
    AimTarget result;
    return findVisible(target,result);
}
std::string SceneDepth::describe(const AimTarget& target) const {
    Point screen; float depth{}; DepthRange range;
    if (!available() || !project(target.world,matrix_,static_cast<float>(width_),static_cast<float>(height_),screen) ||
        !sample(screen,depth) || !pointDepthRange(target.world,matrix_,0,range)) return "Aim depth probe unavailable / "+status_;
    char text[384]{};
    std::snprintf(text,sizeof(text),"Aim depth: screen=(%.2f,%.2f) scene=%.9f target=%.9f viewport=(%.0f,%.0f %.0fx%.0f depth %.6f..%.6f) / %s",
        screen.x,screen.y,depth,range.front,viewport_.TopLeftX,viewport_.TopLeftY,viewport_.Width,viewport_.Height,
        viewport_.MinDepth,viewport_.MaxDepth,status_.c_str());
    return text;
}
void SceneDepth::classify(Frame& frame, const Settings& settings, const VisibilityEffects* effects) const {
    for (auto& player : frame.players) {
        player.visibility = Visibility::Unknown; player.obscuration = Obscuration::Clear;
        if (effects && effects->flash() == FlashState::Blinded) {
            player.visibility = Visibility::Occluded; player.obscuration = Obscuration::Flash;
        } else if (effects && !effects->available()) player.obscuration = Obscuration::Unknown;
    }
    if (effects && (effects->flash() != FlashState::Clear || !effects->available())) return;
    if (!available()) return;
    const auto count = std::min<std::size_t>(frame.players.size(),128);
    for (std::size_t p = 0; p < count; ++p) {
        auto& player = frame.players[p];
        if (!player.hasPose || (!settings.teammates && player.team == frame.team) ||
            (settings.maxDistance > 0 && player.metres > settings.maxDistance)) continue;
        bool unknownEffects = false;
        const auto classifySample = [&](Vec3 world, std::size_t joint) {
            Point screen;
            if (!project(world,matrix_,static_cast<float>(width_),static_cast<float>(height_),screen)) return false;
            AimTarget exposed;
            Obscuration obstruction{};
            if (findVisible({screen,world,player.pawn,joint,0},exposed,effects,&obstruction)) {
                player.visibility = Visibility::Visible; player.obscuration = Obscuration::Clear; return true;
            }
            if (obstruction == Obscuration::Unknown) unknownEffects = true;
            else if (obstruction == Obscuration::Smoke) {
                player.visibility = Visibility::Occluded; player.obscuration = Obscuration::Smoke;
            }
            float sceneSample{};
            if (sample(screen,sceneSample) && sceneSample > 0 && sceneSample < 1)
                player.visibility = Visibility::Occluded;
            return false;
        };
        for (std::size_t joint = 0; joint < JointCount; ++joint)
            if (classifySample(player.pose[joint],joint)) break;
        if (player.visibility == Visibility::Visible) continue;
        // Match aim's overlapping limb probes so a visible mid-limb surface keeps ESP visible too.
        for (const auto& link : Links) {
            const auto a = static_cast<std::size_t>(link[0]), b = static_cast<std::size_t>(link[1]);
            const float length = distance(player.pose[a],player.pose[b]);
            if (!std::isfinite(length) || length < 0.3f || length > 55) continue;
            const auto steps = static_cast<unsigned>(std::clamp(std::ceil(length/4.0f),2.0f,16.0f));
            for (unsigned i = 1; i < steps; ++i) {
                const float fraction = static_cast<float>(i)/steps;
                const auto& from = player.pose[a]; const auto& to = player.pose[b];
                if (classifySample({from.x+(to.x-from.x)*fraction,from.y+(to.y-from.y)*fraction,from.z+(to.z-from.z)*fraction},
                    fraction < 0.5f ? a : b)) break;
            }
            if (player.visibility == Visibility::Visible) break;
        }
        if (player.visibility != Visibility::Visible && unknownEffects) {
            player.visibility = Visibility::Unknown; player.obscuration = Obscuration::Unknown;
        }
    }
}
void SceneDepth::finish() {
    if (mappedContext_) { mappedContext_->Unmap(staging_,0); release(mappedContext_); }
    mapped_ = {}; sceneContent_ = false;
    AcquireSRWLockExclusive(&lock_);
    release(pending_); releasePasses(); capturedReady_ = false; capturedDraws_ = 0;
    ReleaseSRWLockExclusive(&lock_);
}
void SceneDepth::reset() {
    finish();
    AcquireSRWLockExclusive(&lock_);
    releaseBuffers(); release(captured_); release(resolveShader_); release(resolveConstants_); release(device_);
    width_ = height_ = bytesPerPixel_ = 0; format_ = DXGI_FORMAT_UNKNOWN;
    ReleaseSRWLockExclusive(&lock_);
}
}
