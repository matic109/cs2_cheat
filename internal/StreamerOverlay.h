// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#include "Common.h"
#include "Renderer.h"
#include <dcomp.h>
#include <dxgi1_2.h>

namespace cs2 {
class StreamerOverlay {
    HWND target_{};
    HWND window_{};
    HANDLE thread_{}, ready_{}, stop_{}, update_{}, updated_{};
    HRESULT windowResult_{E_FAIL};
    SRWLOCK windowLock_ = SRWLOCK_INIT;
    RECT bounds_{}, requestedBounds_{}, displayedBounds_{};
    HRESULT placementResult_{E_FAIL};
    bool requestedVisible_{};
    IDXGISwapChain1* chain_{};
    ID3D11Device* device_{};
    IDCompositionDevice* composition_{};
    IDCompositionTarget* compositionTarget_{};
    IDCompositionVisual* visual_{};
    Renderer renderer_;
    UINT width_{}, height_{};
    LONG clientWidth_{}, clientHeight_{};
    bool faulted_{}, foreground_{};
    std::string error_;
    static DWORD WINAPI windowThread(void* data);
    bool create(ID3D11Device* device, HWND target, UINT width, UINT height);
    bool resize(UINT width, UINT height);
    bool show();
    bool fail(const char* reason);
public:
    ~StreamerOverlay() { reset(); }
    StreamerOverlay() = default;
    StreamerOverlay(const StreamerOverlay&) = delete;
    StreamerOverlay& operator=(const StreamerOverlay&) = delete;
    bool begin(IDXGISwapChain* game, HWND target, UINT width, UINT height, bool foreground);
    Renderer& renderer() { return renderer_; }
    IDXGISwapChain* surface() const { return chain_; }
    bool present();
    void hide();
    void reset();
    const std::string& error() const { return error_; }
};
}
