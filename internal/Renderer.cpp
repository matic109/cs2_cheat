// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "Renderer.h"
#include <d3dcompiler.h>

namespace cs2 {
namespace {
constexpr std::size_t MaxVertices = 262144;
constexpr float Pi = 3.14159265358979323846f;
const char* BodyShader = R"hlsl(
cbuffer BodySurface : register(b0) {
    float4 joints[16];
    float4 tint;
    float4 shape;
};
struct P { float4 p:SV_POSITION; float2 uv:TEXCOORD0; float4 c:COLOR0; };
float joinSurface(float a, float b) {
    float h = saturate(0.5 + 0.5*(b-a)/shape.y);
    return lerp(b,a,h)-shape.y*h*(1-h);
}
float capsule(float2 p, float4 a, float4 b) {
    float2 axis = b.xy-a.xy;
    float h = saturate(dot(p-a.xy,axis)/max(dot(axis,axis),0.0001));
    return length(p-lerp(a.xy,b.xy,h))-lerp(a.z,b.z,h);
}
float torso(float2 p) {
    float2 corners[4] = {joints[4].xy,joints[7].xy,joints[13].xy,joints[10].xy};
    float distanceSquared = 1e20;
    bool inside = false;
    [unroll] for (int i = 0; i < 4; ++i) {
        float2 a = corners[i], b = corners[(i+1)%4], axis = b-a;
        float2 delta = p-a-axis*saturate(dot(p-a,axis)/max(dot(axis,axis),0.0001));
        distanceSquared = min(distanceSquared,dot(delta,delta));
        if ((a.y > p.y) != (b.y > p.y))
            if (p.x < a.x+(p.y-a.y)*axis.x/axis.y) inside = !inside;
    }
    return sqrt(distanceSquared)*(inside ? -1 : 1);
}
float4 ps(P input):SV_TARGET {
    static const int2 links[15] = {
        int2(0,1),int2(1,2),int2(2,3),int2(2,4),int2(4,5),int2(5,6),
        int2(2,7),int2(7,8),int2(8,9),int2(3,10),int2(10,11),int2(11,12),
        int2(3,13),int2(13,14),int2(14,15)
    };
    float2 p = input.p.xy;
    float distance = torso(p);
    [unroll] for (int i = 0; i < 15; ++i)
        distance = joinSurface(distance,capsule(p,joints[links[i].x],joints[links[i].y]));

    // Shade the combined surface, so joints cannot accumulate translucent bone lines.
    float coverage = saturate(0.5-distance/max(fwidth(distance),0.75));
    float profile = saturate(1+min(distance,0)/shape.x);
    float3 normal = normalize(float3(ddx(distance)*profile,-ddy(distance)*profile,
        sqrt(max(1-profile*profile,0.025))));
    float3 light = normalize(float3(-0.45,0.65,0.85));
    float diffuse = saturate(dot(normal,light));
    float specular = pow(saturate(dot(normal,normalize(light+float3(0,0,1)))),22);
    float rim = pow(1-normal.z,2);
    float3 surface = tint.rgb*(0.5+0.55*diffuse+0.4*rim)
        + lerp(tint.rgb,float3(1,1,1),0.16)*specular*0.48;
    float outside = max(distance,0)/shape.z;
    float bloom = exp(-outside*outside*0.8)*0.32*saturate(4-outside);
    float alpha = lerp(bloom,tint.a,coverage);
    return float4(lerp(tint.rgb,saturate(surface),coverage),alpha);
}
)hlsl";
std::size_t character(const std::string& text, std::size_t& i) {
    const auto first = static_cast<unsigned char>(text[i++]);
    if (first < 128) return first >= 32 ? first - 32 : 0;
    std::uint32_t code{};
    unsigned extra{};
    if ((first & 0xE0) == 0xC0) { code = first & 0x1F; extra = 1; }
    else if ((first & 0xF0) == 0xE0) { code = first & 0x0F; extra = 2; }
    else if ((first & 0xF8) == 0xF0) { code = first & 7; extra = 3; }
    else return '?' - 32;
    for (unsigned j = 0; j < extra; ++j) {
        if (i >= text.size() || (static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) return '?' - 32;
        code = (code << 6) | (static_cast<unsigned char>(text[i++]) & 0x3F);
    }
    if (code == 0x2014) return 224;
    return code >= 32 && code <= 255 ? code - 32 : '?' - 32;
}

// Every state touched by flush is captured; geometry and tessellation are also disabled temporarily.
struct State {
    ID3D11DeviceContext* context;
    ID3D11RenderTargetView* target[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* depthTarget{};
    ID3D11BlendState* blend{};
    FLOAT factors[4]{};
    UINT sampleMask{}, stencilReference{};
    ID3D11DepthStencilState* depth{};
    ID3D11RasterizerState* raster{};
    UINT viewportCount{D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE};
    D3D11_VIEWPORT viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    ID3D11InputLayout* layout{};
    ID3D11Buffer* vertexBuffer{};
    UINT stride{}, offset{};
    D3D11_PRIMITIVE_TOPOLOGY topology{};
    ID3D11VertexShader* vertexShader{};
    ID3D11PixelShader* pixelShader{};
    ID3D11Buffer* pixelConstants{};
    ID3D11GeometryShader* geometryShader{};
    ID3D11HullShader* hullShader{};
    ID3D11DomainShader* domainShader{};
    ID3D11ShaderResourceView* resource{};
    ID3D11SamplerState* sampler{};
    ID3D11Predicate* predicate{};
    BOOL predicateValue{};
    ID3D11UnorderedAccessView* unordered[D3D11_PS_CS_UAV_REGISTER_COUNT]{};
    std::array<ID3D11ClassInstance*,256> vsClasses{}, psClasses{}, gsClasses{}, hsClasses{}, dsClasses{};
    UINT vsCount{256}, psCount{256}, gsCount{256}, hsCount{256}, dsCount{256};
    explicit State(ID3D11DeviceContext* ctx) : context(ctx) {
        context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,target,&depthTarget);
        context->OMGetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,0,D3D11_PS_CS_UAV_REGISTER_COUNT,unordered);
        context->OMGetBlendState(&blend,factors,&sampleMask);
        context->OMGetDepthStencilState(&depth,&stencilReference);
        context->RSGetState(&raster);
        context->RSGetViewports(&viewportCount,viewports);
        context->IAGetInputLayout(&layout);
        context->IAGetVertexBuffers(0,1,&vertexBuffer,&stride,&offset);
        context->IAGetPrimitiveTopology(&topology);
        context->VSGetShader(&vertexShader,vsClasses.data(),&vsCount);
        context->PSGetShader(&pixelShader,psClasses.data(),&psCount);
        context->PSGetConstantBuffers(0,1,&pixelConstants);
        context->GSGetShader(&geometryShader,gsClasses.data(),&gsCount);
        context->HSGetShader(&hullShader,hsClasses.data(),&hsCount);
        context->DSGetShader(&domainShader,dsClasses.data(),&dsCount);
        context->PSGetShaderResources(0,1,&resource);
        context->PSGetSamplers(0,1,&sampler);
        context->GetPredication(&predicate,&predicateValue);
    }
    ~State() {
        UINT renderTargets = 0;
        for (UINT i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i) if (target[i]) renderTargets = i+1;
        context->OMSetRenderTargets(renderTargets,target,depthTarget);
        if (renderTargets < D3D11_PS_CS_UAV_REGISTER_COUNT) {
            UINT counts[D3D11_PS_CS_UAV_REGISTER_COUNT];
            std::fill(std::begin(counts),std::end(counts),UINT(-1));
            context->OMSetRenderTargetsAndUnorderedAccessViews(D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL,
                nullptr,nullptr,renderTargets,D3D11_PS_CS_UAV_REGISTER_COUNT-renderTargets,
                unordered+renderTargets,counts+renderTargets);
        }
        context->OMSetBlendState(blend,factors,sampleMask);
        context->OMSetDepthStencilState(depth,stencilReference);
        context->RSSetState(raster);
        context->RSSetViewports(viewportCount,viewports);
        context->IASetInputLayout(layout);
        context->IASetVertexBuffers(0,1,&vertexBuffer,&stride,&offset);
        context->IASetPrimitiveTopology(topology);
        context->VSSetShader(vertexShader,vsClasses.data(),vsCount);
        context->PSSetShader(pixelShader,psClasses.data(),psCount);
        context->PSSetConstantBuffers(0,1,&pixelConstants);
        context->GSSetShader(geometryShader,gsClasses.data(),gsCount);
        context->HSSetShader(hullShader,hsClasses.data(),hsCount);
        context->DSSetShader(domainShader,dsClasses.data(),dsCount);
        context->PSSetShaderResources(0,1,&resource);
        context->PSSetSamplers(0,1,&sampler);
        context->SetPredication(predicate,predicateValue);
        for (auto*& item : target) release(item);
        release(depthTarget); release(blend); release(depth); release(raster); release(layout); release(vertexBuffer);
        release(vertexShader); release(pixelShader); release(geometryShader); release(hullShader); release(domainShader);
        release(resource); release(sampler); release(pixelConstants);
        release(predicate);
        for (auto*& item : unordered) release(item);
        for (auto* classes : {&vsClasses,&psClasses,&gsClasses,&hsClasses,&dsClasses})
            for (auto*& item : *classes) release(item);
    }
};
}

void Renderer::reset() {
    release(vertices_); release(vertexShader_); release(pixelShader_); release(layout_); release(atlas_);
    release(bodyShader_); release(bodyConstants_);
    release(sampler_); release(blend_); release(depth_); release(raster_); release(context_); release(device_);
    batch_.clear(); bodies_.clear();
    capacity_ = 0;
}
bool Renderer::initialize(IDXGISwapChain* chain) {
    ID3D11Device* current{};
    if (FAILED(chain->GetDevice(__uuidof(ID3D11Device),reinterpret_cast<void**>(&current)))) return false;
    if (current == device_) { release(current); return true; }
    reset();
    device_ = current;
    device_->GetImmediateContext(&context_);
    const char* source =
        "struct V { float2 p:POSITION; float2 uv:TEXCOORD0; float4 c:COLOR0; };"
        "struct P { float4 p:SV_POSITION; float2 uv:TEXCOORD0; float4 c:COLOR0; };"
        "P vs(V i){ P o; o.p=float4(i.p,0,1); o.uv=i.uv; o.c=i.c; return o; }"
        "Texture2D t:register(t0); SamplerState s:register(s0);"
        "float4 ps(P i):SV_TARGET { return i.c*t.Sample(s,i.uv); }";
    ID3DBlob* vs{}, *ps{}, *messages{};
    HRESULT hr = D3DCompile(source,std::strlen(source),nullptr,nullptr,nullptr,"vs","vs_4_0",0,0,&vs,&messages);
    release(messages);
    if (SUCCEEDED(hr)) hr = D3DCompile(source,std::strlen(source),nullptr,nullptr,nullptr,"ps","ps_4_0",0,0,&ps,&messages);
    release(messages);
    if (SUCCEEDED(hr)) hr = device_->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vertexShader_);
    if (SUCCEEDED(hr)) hr = device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&pixelShader_);
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,8,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,16,D3D11_INPUT_PER_VERTEX_DATA,0}
    };
    if (SUCCEEDED(hr)) hr = device_->CreateInputLayout(elements,3,vs->GetBufferPointer(),vs->GetBufferSize(),&layout_);
    release(vs); release(ps);
    if (SUCCEEDED(hr)) hr = D3DCompile(BodyShader,std::strlen(BodyShader),nullptr,nullptr,nullptr,
        "ps","ps_4_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&ps,&messages);
    release(messages);
    if (SUCCEEDED(hr)) hr = device_->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&bodyShader_);
    release(ps);
    D3D11_BUFFER_DESC constants{};
    constants.ByteWidth = sizeof(BodySurface); constants.Usage = D3D11_USAGE_DYNAMIC;
    constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER; constants.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (SUCCEEDED(hr)) hr = device_->CreateBuffer(&constants,nullptr,&bodyConstants_);
    D3D11_BLEND_DESC blend{};
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = D3D11_BLEND_SRC_ALPHA; target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = D3D11_BLEND_OP_ADD; target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (SUCCEEDED(hr)) hr = device_->CreateBlendState(&blend,&blend_);
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
    if (SUCCEEDED(hr)) hr = device_->CreateDepthStencilState(&depth,&depth_);
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID; raster.CullMode = D3D11_CULL_NONE; raster.DepthClipEnable = TRUE;
    if (SUCCEEDED(hr)) hr = device_->CreateRasterizerState(&raster,&raster_);
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    if (SUCCEEDED(hr)) hr = device_->CreateSamplerState(&sampler,&sampler_);
    if (FAILED(hr) || !font()) { reset(); return false; }
    batch_.reserve(32768);
    bodies_.reserve(64);
    return true;
}
bool Renderer::font() {
    constexpr int width = 512, height = 512, cellWidth = 28, cellHeight = 26, columns = 18;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height; info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    void* bits{};
    HBITMAP image = CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    HFONT font = CreateFontW(-15,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    if (!image || !font || !bits) {
        if (image) DeleteObject(image);
        if (font) DeleteObject(font);
        DeleteDC(dc); return false;
    }
    const auto oldImage = SelectObject(dc,image), oldFont = SelectObject(dc,font);
    std::memset(bits,0,width*height*4);
    SetTextColor(dc,RGB(255,255,255)); SetBkColor(dc,RGB(0,0,0)); SetBkMode(dc,TRANSPARENT);
    for (std::size_t i = 0; i < glyphs_.size(); ++i) {
        const wchar_t value = static_cast<wchar_t>(i == 224 ? 0x2014 : i+32);
        const int x = static_cast<int>(i%columns)*cellWidth+2, y = static_cast<int>(i/columns)*cellHeight+4;
        SIZE size{};
        GetTextExtentPoint32W(dc,&value,1,&size);
        TextOutW(dc,x,y,&value,1);
        glyphs_[i] = {static_cast<float>(x)/width,static_cast<float>(y)/height,
            static_cast<float>(x+size.cx)/width,static_cast<float>(y+20)/height,
            static_cast<float>(size.cx),20.0f,static_cast<float>(size.cx)};
    }
    GdiFlush();
    const auto* pixels = static_cast<const std::uint8_t*>(bits);
    std::vector<std::uint8_t> rgba(width*height*4);
    for (std::size_t i = 0; i < rgba.size(); i+=4) {
        rgba[i] = rgba[i+1] = rgba[i+2] = 255;
        rgba[i+3] = std::max({pixels[i],pixels[i+1],pixels[i+2]});
    }
    rgba[3] = 255;
    SelectObject(dc,oldFont); SelectObject(dc,oldImage);
    DeleteObject(font); DeleteObject(image); DeleteDC(dc);
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width; desc.Height = height; desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{rgba.data(),width*4,0};
    ID3D11Texture2D* texture{};
    HRESULT hr = device_->CreateTexture2D(&desc,&data,&texture);
    if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(texture,nullptr,&atlas_);
    release(texture);
    return SUCCEEDED(hr);
}
void Renderer::begin(float width, float height) {
    width_ = width; height_ = height; batch_.clear(); bodies_.clear();
}
bool Renderer::clear(IDXGISwapChain* chain) {
    if (!chain || !device_ || !context_) return false;
    ID3D11Texture2D* buffer{};
    ID3D11RenderTargetView* target{};
    HRESULT hr = chain->GetBuffer(0,__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&buffer));
    if (SUCCEEDED(hr)) hr = device_->CreateRenderTargetView(buffer,nullptr,&target);
    release(buffer);
    if (FAILED(hr)) return false;
    const FLOAT transparent[] = {0,0,0,0};
    context_->ClearRenderTargetView(target,transparent);
    release(target);
    return true;
}
void Renderer::triangle(Point a, Point b, Point c, Color color) {
    if (batch_.size()+3 > MaxVertices || width_ <= 0 || height_ <= 0) return;
    for (const Point p : {a,b,c}) batch_.push_back({2*p.x/width_-1,1-2*p.y/height_,
        0.5f/512,0.5f/512,color.r,color.g,color.b,color.a});
}
void Renderer::rect(float x, float y, float width, float height, Color color) {
    triangle({x,y},{x+width,y},{x+width,y+height},color);
    triangle({x,y},{x+width,y+height},{x,y+height},color);
}
void Renderer::circle(Point centre, float radius, Color color) {
    if (!std::isfinite(radius) || radius <= 0) return;
    constexpr int steps = 18;
    for (int i = 0; i < steps; ++i) {
        const float a = static_cast<float>(i)*2*Pi/steps, b = static_cast<float>(i+1)*2*Pi/steps;
        triangle(centre,{centre.x+std::cos(a)*radius,centre.y+std::sin(a)*radius},
            {centre.x+std::cos(b)*radius,centre.y+std::sin(b)*radius},color);
    }
}
void Renderer::line(Point a, Point b, float thickness, Color color) {
    const float dx = b.x-a.x, dy = b.y-a.y, length = std::sqrt(dx*dx+dy*dy);
    if (!std::isfinite(length) || length < 0.01f) return;
    const float x = -dy/length*thickness*0.5f, y = dx/length*thickness*0.5f;
    triangle({a.x-x,a.y-y},{b.x-x,b.y-y},{b.x+x,b.y+y},color);
    triangle({a.x-x,a.y-y},{b.x+x,b.y+y},{a.x+x,a.y+y},color);
}
float Renderer::textWidth(const std::string& value) const {
    float width = 0;
    for (std::size_t i = 0; i < value.size();) width += glyphs_[character(value,i)].advance;
    return width;
}
void Renderer::text(float x, float y, const std::string& value, Color color, bool centre, float scale) {
    if (!std::isfinite(scale) || scale <= 0 || width_ <= 0 || height_ <= 0) return;
    if (centre) x -= textWidth(value)*scale*0.5f;
    for (std::size_t i = 0; i < value.size();) {
        const auto& g = glyphs_[character(value,i)];
        if (batch_.size()+6 > MaxVertices) break;
        const float left = 2*x/width_-1, top = 1-2*y/height_, right = 2*(x+g.width*scale)/width_-1,
            bottom = 1-2*(y+g.height*scale)/height_;
        const Vertex a{left,top,g.u0,g.v0,color.r,color.g,color.b,color.a},
            b{right,top,g.u1,g.v0,color.r,color.g,color.b,color.a},
            c{right,bottom,g.u1,g.v1,color.r,color.g,color.b,color.a},
            d{left,bottom,g.u0,g.v1,color.r,color.g,color.b,color.a};
        batch_.insert(batch_.end(),{a,b,c,a,c,d});
        x += g.advance*scale;
    }
}
void Renderer::body(const Player& player, const Frame& frame, Color color) {
    if (bodies_.size() >= 64 || batch_.size()+6 > MaxVertices ||
        !std::isfinite(width_) || !std::isfinite(height_) || width_ <= 0 || height_ <= 0) return;
    std::array<Point,JointCount> points{};
    for (std::size_t i = 0; i < JointCount; ++i)
        if (!project(player.pose[i],frame.matrix,width_,height_,points[i])) return;
    float radius = 1;
    for (const Vec3 offset : {Vec3{4.5f,0,0},Vec3{0,4.5f,0},Vec3{0,0,4.5f}}) {
        Point edge;
        if (!project(player.pose[0]+offset,frame.matrix,width_,height_,edge)) return;
        const float dx = edge.x-points[0].x, dy = edge.y-points[0].y;
        radius = std::max(radius,std::sqrt(dx*dx+dy*dy));
    }
    radius = std::min(radius,height_*0.12f);
    static constexpr float proportions[JointCount] = {1.22f,0.72f,1.45f,1.48f,0.92f,0.78f,0.68f,
        0.92f,0.78f,0.68f,1.15f,0.84f,0.68f,1.15f,0.84f,0.68f};
    const float softness = std::clamp(radius*0.3f,1.25f,6.0f);
    BodyDraw draw;
    draw.firstVertex = batch_.size();
    draw.surface.tint = color; draw.surface.tint.a = 0.84f;
    draw.surface.shape = {radius,std::max(radius*0.28f,0.8f),softness,0};
    Box bounds{width_,height_,0,0};
    for (std::size_t i = 0; i < JointCount; ++i) {
        const float size = radius*proportions[i];
        draw.surface.joints[i] = {points[i].x,points[i].y,size,0};
        bounds.left = std::min(bounds.left,points[i].x-size);
        bounds.top = std::min(bounds.top,points[i].y-size);
        bounds.right = std::max(bounds.right,points[i].x+size);
        bounds.bottom = std::max(bounds.bottom,points[i].y+size);
    }
    const float padding = softness*4+draw.surface.shape[1];
    bounds.left = std::max(0.0f,std::floor(bounds.left-padding));
    bounds.top = std::max(0.0f,std::floor(bounds.top-padding));
    bounds.right = std::min(width_,std::ceil(bounds.right+padding));
    bounds.bottom = std::min(height_,std::ceil(bounds.bottom+padding));
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    rect(bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,color);
    bodies_.push_back(draw);
}
void Renderer::frame(const Frame& frame, const Settings& settings) {
    if (!settings.enabled) return;
    for (const auto& player : frame.players) {
        if ((!settings.teammates && player.team == frame.team) ||
            (settings.maxDistance > 0 && player.metres > settings.maxDistance)) continue;
        Box box;
        if (!hitboxBox(player,frame.matrix,width_,height_,box)) continue;
        const bool obscured = frame.flash == FlashState::Blinded || player.obscuration == Obscuration::Smoke ||
            player.obscuration == Obscuration::Flash;
        Color color{1.0f,0.28f,0.3f,1};
        if (player.team == frame.team) color = {0.39f,0.83f,0.82f,1};
        else if (!obscured && settings.spottingColors && player.visibility == Visibility::Visible) color = {0.3f,0.92f,0.5f,1};
        else if (!obscured && settings.spottingColors && player.visibility == Visibility::Unknown) color = {0.64f,0.68f,0.76f,1};
        Color glowColor{1.0f,0.07f,0.10f,1};
        if (player.team == frame.team) glowColor = {0.39f,0.83f,0.82f,1};
        else if (!obscured && player.visibility == Visibility::Visible) glowColor = {0.08f,1.0f,0.24f,1};
        else if (!obscured && player.visibility == Visibility::Unknown) glowColor = {0.68f,0.68f,0.68f,1};
        if (settings.glow && player.hasPose) body(player,frame,glowColor);
        if (settings.boxes) {
            const Point corners[] = {{box.left,box.top},{box.right,box.top},{box.right,box.bottom},{box.left,box.bottom}};
            for (int i = 0; i < 4; ++i) {
                line(corners[i],corners[(i+1)%4],3,{0,0,0,0.9f});
                line(corners[i],corners[(i+1)%4],1,color);
            }
        }
        if (settings.health) {
            const float fraction = std::clamp(static_cast<float>(player.health)/static_cast<float>(player.maxHealth),0.0f,1.0f);
            rect(box.left-7,box.top-1,5,box.bottom-box.top+2,{0,0,0,0.9f});
            rect(box.left-6,box.bottom-(box.bottom-box.top)*fraction,3,(box.bottom-box.top)*fraction,{1-fraction,0.75f*fraction+0.15f,0.3f,1});
        }
        const float centre = (box.left+box.right)*0.5f;
        if (settings.names) text(centre,box.top-20,player.name,{1,1,1,1},true);
        std::string info;
        if (settings.health) info = std::to_string(player.health)+" HP";
        if (settings.distances) info += (info.empty() ? "" : " / ")+std::to_string(static_cast<int>(player.metres))+" m";
        if (!info.empty()) text(centre,box.bottom+3,info,{1,1,1,1},true);
    }
}
void Renderer::aimGuide(const Settings& settings, const AimTarget* target) {
    if (!settings.aim.enabled) return;
    const Point centre{width_*0.5f,height_*0.5f};
    if (settings.aim.drawFov) {
        constexpr int segments = 96;
        constexpr float tau = 6.28318530718f;
        const float radius = static_cast<float>(settings.aim.fov);
        for (int i = 0; i < segments; ++i) {
            const float a = tau*static_cast<float>(i)/segments, b = tau*static_cast<float>(i+1)/segments;
            line({centre.x+std::cos(a)*radius,centre.y+std::sin(a)*radius},
                {centre.x+std::cos(b)*radius,centre.y+std::sin(b)*radius},1,{0.55f,0.8f,0.85f,0.5f});
        }
    }
    if (target) {
        line(centre,target->screen,1,{0.4f,0.9f,0.65f,0.7f});
        circle(target->screen,3,{0.4f,0.95f,0.65f,1});
    }
}
void Renderer::menu(const Settings& s, const MenuState& state, const std::string& status, const std::string& aimStatus,
    const MenuPointer& pointer, const std::string& streamerStatus) {
    if (!state.visible) return;
    const auto layout = MenuLayout::fit(width_,height_);
    if (layout.scale <= 0) return;
    const Color background{0.058f,0.058f,0.058f,1}, surface{0.071f,0.071f,0.071f,1}, border{0.16f,0.16f,0.16f,1},
        accent{1,0.133f,0.098f,1}, foreground{0.76f,0.76f,0.76f,1}, muted{0.43f,0.43f,0.43f,1}, white{0.93f,0.93f,0.93f,1};
    const Point mouse = pointer.valid ? layout.local(pointer.position) : Point{-1,-1};
    const auto box = [&](float x, float y, float w, float h, Color color) {
        const auto p = layout.screen({x,y}); rect(p.x,p.y,w*layout.scale,h*layout.scale,color);
    };
    const auto stroke = [&](Point a, Point b, float thickness, Color color) {
        line(layout.screen(a),layout.screen(b),thickness*layout.scale,color);
    };
    const auto disc = [&](float x, float y, float radius, Color color) { circle(layout.screen({x,y}),radius*layout.scale,color); };
    const auto rounded = [&](MenuBounds bounds, float radius, Color color) {
        radius = std::min({radius,bounds.width*0.5f,bounds.height*0.5f});
        box(bounds.x+radius,bounds.y,bounds.width-radius*2,bounds.height,color);
        box(bounds.x,bounds.y+radius,bounds.width,bounds.height-radius*2,color);
        for (const float x : {bounds.x+radius,bounds.x+bounds.width-radius})
            for (const float y : {bounds.y+radius,bounds.y+bounds.height-radius}) disc(x,y,radius,color);
    };
    const auto label = [&](float x, float y, const std::string& value, Color color, float maxWidth = 1000.0f, float size = 1.0f) {
        auto clipped = value.substr(0,512);
        if (textWidth(clipped)*size > maxWidth) {
            while (!clipped.empty() && textWidth(clipped+"...")*size > maxWidth) clipped.pop_back();
            clipped += "...";
        }
        const auto p = layout.screen({x,y}); text(p.x,p.y,clipped,color,false,size*layout.scale);
    };
    const auto icon = [&](float x, float y, int kind, Color color) {
        if (kind == 1) {
            disc(x+8,y+5,3,color); stroke({x+8,y+10},{x+8,y+16},1.5f,color);
            stroke({x+3,y+11},{x+13,y+11},1.5f,color);
            stroke({x+8,y+15},{x+4,y+20},1.5f,color); stroke({x+8,y+15},{x+12,y+20},1.5f,color);
        } else if (kind == 2) {
            for (int i = 0; i < 3; ++i) {
                const float y0 = y+4+static_cast<float>(i)*5, x0 = x+(i == 1 ? 12.0f : 6.0f);
                stroke({x+1,y0},{x+17,y0},1.3f,color); stroke({x0,y0-2},{x0,y0+2},2,color);
            }
        } else if (kind == 3) {
            const Point points[] = {{x,y+10},{x+4,y+10},{x+7,y+3},{x+10,y+17},{x+13,y+8},{x+18,y+8}};
            for (int i = 0; i < 5; ++i) stroke(points[i],points[i+1],1.4f,color);
        } else if (kind == 4) {
            stroke({x,y+9},{x+8,y+3},1.5f,color); stroke({x+8,y+3},{x+17,y+9},1.5f,color);
            stroke({x,y+9},{x+8,y+15},1.5f,color); stroke({x+8,y+15},{x+17,y+9},1.5f,color);
            disc(x+8,y+9,3,color);
        } else {
            disc(x+9,y+9,6,color); disc(x+9,y+9,4,surface);
            stroke({x+9,y},{x+9,y+5},1.4f,color); stroke({x+9,y+13},{x+9,y+18},1.4f,color);
            stroke({x,y+9},{x+5,y+9},1.4f,color); stroke({x+13,y+9},{x+18,y+9},1.4f,color);
        }
    };
    const auto card = [&](MenuBounds bounds, const char* title, int kind) {
        rounded(bounds,5,border);
        rounded({bounds.x+1,bounds.y+1,bounds.width-2,bounds.height-2},4,surface);
        box(bounds.x+2,bounds.y+2,bounds.width-4,29,{0.086f,0.086f,0.086f,1});
        box(bounds.x+1,bounds.y+32,bounds.width-2,1,border);
        icon(bounds.x+13,bounds.y+7,kind,accent); label(bounds.x+38,bounds.y+6,title,white,bounds.width-80);
    };
    const int page = state.page();
    const auto focus = [&](int row) {
        const auto bounds = MenuLayout::row(page,row);
        if (bounds.contains(mouse) || (state.selected == row && row != 0))
            box(bounds.x-2,bounds.y,bounds.width+4,bounds.height,{0.092f,0.092f,0.092f,1});
    };
    const auto check = [&](int row, const char* title, bool value) {
        focus(row);
        const auto bounds = MenuLayout::row(page,row);
        label(bounds.x,bounds.y+4,title,foreground,bounds.width-30);
        const float x = bounds.x+bounds.width-14, y = bounds.y+(bounds.height-12)*0.5f;
        box(x,y,12,12,value ? accent : Color{0.25f,0.25f,0.25f,1});
        if (value) { stroke({x+2,y+6},{x+5,y+9},1,white); stroke({x+5,y+9},{x+10,y+3},1,white); }
        else box(x+1,y+1,10,10,surface);
    };
    const auto slider = [&](int row, const char* title, int value, int low, int high) {
        focus(row);
        const auto bounds = MenuLayout::row(page,row);
        label(bounds.x,bounds.y,title,foreground,bounds.width-55,0.93f);
        const auto number = std::to_string(value);
        label(bounds.x+bounds.width-textWidth(number)*0.93f,bounds.y,number,foreground,60,0.93f);
        const float trackY = bounds.y+26;
        rounded({bounds.x,trackY,bounds.width,5},2.5f,{0.27f,0.27f,0.27f,1});
        rounded({bounds.x+1,trackY+1,bounds.width-2,3},1.5f,background);
        const float amount = bounds.width*std::clamp(static_cast<float>(value-low)/static_cast<float>(high-low),0.0f,1.0f);
        if (amount > 0) rounded({bounds.x,trackY,std::max(5.0f,amount),5},2.5f,accent);
        disc(bounds.x+amount,trackY+2.5f,3,accent);
    };
    const auto button = [&](MenuBounds bounds, const char* title, bool selected = false) {
        rounded(bounds,4,selected ? Color{0.46f,0.14f,0.12f,1} : border);
        rounded({bounds.x+1,bounds.y+1,bounds.width-2,bounds.height-2},3,selected ? Color{0.22f,0.082f,0.071f,1} :
            bounds.contains(mouse) ? Color{0.13f,0.13f,0.13f,1} : Color{0.086f,0.086f,0.086f,1});
        label(bounds.x+(bounds.width-textWidth(title))*0.5f,bounds.y+(bounds.height-20)*0.5f,title,selected ? white : foreground,bounds.width-8);
    };
    rounded({-3,-3,926,584},7,{0,0,0,0.45f});
    rounded({0,0,920,578},5,border); rounded({1,1,918,576},4,background);
    box(1,1,222,63,{0.105f,0.059f,0.055f,1});
    label(26,15,"Matictf",{0.47f,0.16f,0.13f,1},180,1.8f);
    stroke({116,10},{178,50},6,{0.25f,0.04f,0.03f,1}); stroke({116,10},{178,50},1.6f,accent);
    stroke({116,10},{140,12},1.5f,accent);
    box(223,1,1,576,{0.13f,0.13f,0.13f,1}); box(1,63,918,1,{0.13f,0.13f,0.13f,1});
    label(26,84,"CONTROLS",muted,180,0.87f);
    const char* pageTitles[] = {"Aim helper","Visuals","Streamer"};
    label(250,23,pageTitles[page],foreground,320);
    label(754,25,"CS2 / INTERNAL",muted,115,0.85f);
    button({878,19,26,26},"x");
    for (int navPage = 0; navPage < 3; ++navPage) {
        const auto nav = MenuLayout::navigation(navPage);
        const bool active = page == navPage;
        if (active || nav.contains(mouse)) box(nav.x,nav.y,nav.width,nav.height,active ? Color{0.12f,0.075f,0.071f,1} : surface);
        if (active) box(nav.x,nav.y+7,2,nav.height-14,accent);
        icon(nav.x+20,nav.y+12,navPage == 0 ? 0 : navPage == 1 ? 4 : 3,active ? accent : muted);
        label(nav.x+53,nav.y+11,pageTitles[navPage],active ? foreground : muted,130);
    }
    label(27,477,"Insert / show or hide",muted,175,0.85f);
    label(27,499,"Tab / switch page",muted,175,0.85f);
    label(27,521,"End / unload",muted,175,0.85f);
    const float masterHeight = page == 0 ? 215.0f : page == 1 ? 391.0f : 160.0f;
    const char* masterTitle = page == 0 ? "Aim helper" : page == 1 ? "Visuals" : "Streamer Mode";
    card({244,81,320,masterHeight},masterTitle,page == 0 ? 0 : page == 1 ? 4 : 3);
    const bool master = page == 0 ? s.aim.enabled : page == 1 ? s.enabled : s.streamerMode;
    rounded({516,91,32,14},7,master ? accent : border); disc(master ? 541.0f : 523.0f,98,5,master ? white : muted);
    if (page == 0) {
        card({580,81,320,215},s.aim.wallCheck ? "Preferred body parts" : "Target body parts",1);
        card({244,310,320,162},"Aim settings",2);
        card({580,310,320,162},"Aim status",3);
        focus(1); label(258,129,"Activation key",foreground,125);
        button({388,125,162,29},state.binding ? "Press key..." : aimKeyName(s.aim.key).c_str());
        focus(2); label(258,169,"Activation mode",foreground,125);
        button({388,165,79,27},"Hold",!s.aim.toggle); button({471,165,79,27},"Toggle",s.aim.toggle);
        check(3,"Wall check",s.aim.wallCheck); check(4,"Skip teammates",s.aim.teamCheck);
        for (unsigned part = 0; part < AimPartCount; ++part) check(static_cast<int>(part)+8,aimPartName(part),(s.aim.parts&(1U<<part)) != 0);
        slider(5,"Aim radius / pixels",s.aim.fov,10,600); slider(6,"Smoothing",s.aim.smoothing,1,30);
        check(7,"Show aim circle",s.aim.drawFov);
        std::string remaining = aimStatus.substr(0,512);
        for (int row = 0; row < 3 && !remaining.empty(); ++row) {
            std::size_t end = std::min<std::size_t>(remaining.size(),44);
            while (end && textWidth(remaining.substr(0,end)) > 290) --end;
            if (!end) break;
            if (end < remaining.size()) { const auto space = remaining.rfind(' ',end); if (space != std::string::npos && space > 8) end = space; }
            label(594,352+static_cast<float>(row)*20,remaining.substr(0,end),foreground,292,0.93f);
            remaining.erase(0,end); while (!remaining.empty() && remaining.front() == ' ') remaining.erase(0,1);
        }
        slider(14,"Max distance / metres",s.maxDistance,0,1000);
    } else if (page == 1) {
        card({580,81,320,149},"Display distance",2); card({580,245,320,227},"Visibility colors",4);
        const char* labels[] = {"Player boxes","Player names","Health bars","Distance labels","Show teammates","Body glow (F10)","Visibility colors"};
        const bool values[] = {s.boxes,s.names,s.health,s.distances,s.teammates,s.glow,s.spottingColors};
        for (int row = 1; row < VisualRowCount-1; ++row) check(row,labels[row-1],values[row-1]);
        slider(8,"Max distance / metres",s.maxDistance,0,1000); label(594,196,"0 = unlimited distance",muted,290,0.88f);
        const char* descriptions[] = {"Visible on screen","Cover / smoke / flash","Visibility unavailable"};
        const Color dots[] = {{0.3f,0.92f,0.5f,1},{1.0f,0.28f,0.3f,1},{0.64f,0.68f,0.76f,1}};
        for (int row = 0; row < 3; ++row) {
            disc(598,300+static_cast<float>(row)*32,2.5f,dots[row]);
            label(616,290+static_cast<float>(row)*32,descriptions[row],foreground,270);
        }
        label(594,392,"Checks exposed body parts against depth.",muted,292,0.85f);
        label(259,410,"F6  ESP     F7  teammates",muted,290,0.88f);
        label(259,431,"F8  names   F10  body glow",muted,290,0.88f);
    } else {
        card({580,81,320,215},"Capture routing",3);
        label(594,126,"Local overlay stays visible.",foreground,292,0.93f);
        label(594,153,"Uses Windows capture exclusion.",foreground,292,0.93f);
        label(594,180,"Windowed / borderless required.",muted,292,0.88f);
        label(594,207,"Verify with a short Medal clip.",muted,292,0.88f);
        label(594,248,streamerStatus.empty() ? "Off" : streamerStatus,foreground,292,0.88f);
        label(258,131,"ESP, body glow, boxes and aim preview",foreground,292,0.9f);
        label(258,157,"move to the excluded overlay window.",muted,292,0.88f);
        label(258,199,"Aim settings and input stay unchanged.",muted,292,0.88f);
    }
    disc(250,496,2.5f,accent); label(264,486,state.binding ? "Press a keyboard key or mouse button / Esc cancels" : status,muted,628,0.91f);
    button(MenuLayout::action(0),"Reload offsets"); button(MenuLayout::action(1),"Unload helper"); button(MenuLayout::action(2),"Hide menu");
    label(710,532,"Changes apply immediately",muted,183,0.85f);
    if (pointer.valid) {
        const auto tip = pointer.position;
        triangle(tip,{tip.x+2*layout.scale,tip.y+20*layout.scale},{tip.x+16*layout.scale,tip.y+14*layout.scale},{0,0,0,1});
        triangle({tip.x+2*layout.scale,tip.y+3*layout.scale},{tip.x+4*layout.scale,tip.y+16*layout.scale},
            {tip.x+12*layout.scale,tip.y+12*layout.scale},white);
    }
}
bool Renderer::flush(IDXGISwapChain* chain) {
    if (batch_.empty() || !device_ || !context_) return false;
    if (batch_.size() > capacity_) {
        release(vertices_);
        capacity_ = std::min(MaxVertices,std::max<std::size_t>(32768,batch_.size()*2));
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(capacity_*sizeof(Vertex)); desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER; desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(device_->CreateBuffer(&desc,nullptr,&vertices_))) { capacity_ = 0; return false; }
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context_->Map(vertices_,0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) return false;
    std::memcpy(mapped.pData,batch_.data(),batch_.size()*sizeof(Vertex)); context_->Unmap(vertices_,0);
    ID3D11Texture2D* buffer{};
    ID3D11RenderTargetView* target{};
    HRESULT hr = chain->GetBuffer(0,__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&buffer));
    if (SUCCEEDED(hr)) hr = device_->CreateRenderTargetView(buffer,nullptr,&target);
    release(buffer);
    if (FAILED(hr)) return false;
    {
        State restore(context_);
        context_->OMSetRenderTargets(1,&target,nullptr);
        context_->SetPredication(nullptr,FALSE);
        context_->OMSetBlendState(blend_,nullptr,0xFFFFFFFF);
        context_->OMSetDepthStencilState(depth_,0);
        context_->RSSetState(raster_);
        D3D11_VIEWPORT viewport{0,0,width_,height_,0,1};
        context_->RSSetViewports(1,&viewport);
        const UINT stride = sizeof(Vertex), offset = 0;
        context_->IASetInputLayout(layout_); context_->IASetVertexBuffers(0,1,&vertices_,&stride,&offset);
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(vertexShader_,nullptr,0); context_->PSSetShader(pixelShader_,nullptr,0);
        context_->GSSetShader(nullptr,nullptr,0); context_->HSSetShader(nullptr,nullptr,0); context_->DSSetShader(nullptr,nullptr,0);
        context_->PSSetShaderResources(0,1,&atlas_); context_->PSSetSamplers(0,1,&sampler_);
        std::size_t cursor = 0;
        for (const auto& body : bodies_) {
            if (body.firstVertex > cursor)
                context_->Draw(static_cast<UINT>(body.firstVertex-cursor),static_cast<UINT>(cursor));
            D3D11_MAPPED_SUBRESOURCE constants{};
            if (SUCCEEDED(context_->Map(bodyConstants_,0,D3D11_MAP_WRITE_DISCARD,0,&constants))) {
                std::memcpy(constants.pData,&body.surface,sizeof(body.surface));
                context_->Unmap(bodyConstants_,0);
                context_->PSSetConstantBuffers(0,1,&bodyConstants_);
                context_->PSSetShader(bodyShader_,nullptr,0);
                context_->Draw(6,static_cast<UINT>(body.firstVertex));
                context_->PSSetShader(pixelShader_,nullptr,0);
            }
            cursor = body.firstVertex+6;
        }
        if (cursor < batch_.size())
            context_->Draw(static_cast<UINT>(batch_.size()-cursor),static_cast<UINT>(cursor));
    }
    release(target);
    return true;
}
}
