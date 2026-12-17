#pragma once

// Direct3D 11 drawing of window panels, one or two eyes per frame.

#include <Windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <DirectXMath.h>
#include <winrt/base.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <string>
#include <vector>

struct EyeView {
    D3D11_VIEWPORT viewport;
    DirectX::XMFLOAT4X4 viewProjection;
};

struct DrawQuad {
    DirectX::XMFLOAT4X4 world;
    ID3D11ShaderResourceView* texture = nullptr; // null: solid colour
    DirectX::XMFLOAT4 color{ 0, 0, 0, 1 };        // solid colour, or texture tint
};

class DeskRenderer {
public:
    // Creates the device, drawing into an offscreen image of this size (used
    // for --snapshot) until a window is attached.
    bool Init(int width, int height);
    // Draws into this window from now on (a swap chain on it).
    bool AttachWindow(HWND window, int width, int height);
    void DetachWindow();
    bool hasWindow() const { return swapChain_ != nullptr; }
    void Resize(int width, int height);

    ID3D11Device* device() const { return device_.get(); }
    ID3D11DeviceContext* context() const { return context_.get(); }
    const winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice& winrtDevice() const { return winrtDevice_; }
    int width() const { return width_; }
    int height() const { return height_; }

    // Blocks until the swap chain can take a frame (keeps latency at one
    // frame). Call right before reading the head pose.
    void WaitForFrame();
    void Draw(const std::vector<EyeView>& eyes, const std::vector<DrawQuad>& quads);
    void Present();
    bool SavePng(const std::wstring& path);

    const std::wstring& error() const { return error_; }

private:
    bool CreateTargets();

    winrt::com_ptr<ID3D11Device> device_;
    winrt::com_ptr<ID3D11DeviceContext> context_;
    winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice winrtDevice_{ nullptr };
    winrt::com_ptr<IDXGISwapChain2> swapChain_;
    HANDLE frameWait_ = nullptr;
    winrt::com_ptr<ID3D11Texture2D> offscreen_;
    winrt::com_ptr<ID3D11RenderTargetView> target_;
    winrt::com_ptr<ID3D11VertexShader> vs_;
    winrt::com_ptr<ID3D11PixelShader> ps_;
    winrt::com_ptr<ID3D11Buffer> constants_;
    winrt::com_ptr<ID3D11SamplerState> sampler_;
    winrt::com_ptr<ID3D11RasterizerState> raster_;
    winrt::com_ptr<ID3D11BlendState> blend_;
    HWND window_ = nullptr;
    int width_ = 0, height_ = 0;
    std::wstring error_;
};
