#include "DeskRenderer.h"

#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <wincodec.h>
#include <windows.graphics.directx.direct3d11.interop.h>

#include <algorithm>
#include <cstring>
#include <vector>

using namespace DirectX;
using winrt::com_ptr;
using winrt::check_hresult;

namespace {

// One quad per draw, from SV_VertexID (triangle strip of 4 vertices).
const char kShader[] = R"(
cbuffer Constants : register(b0) {
    row_major float4x4 mvp;
    float4 color;
    float4 params;   // x: 1 = textured
};
Texture2D tex : register(t0);
SamplerState samp : register(s0);
struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VSOut vs(uint id : SV_VertexID) {
    float2 p = float2(id & 1, id >> 1);
    VSOut o;
    o.uv = float2(p.x, 1.0 - p.y);
    o.pos = mul(float4(p.x - 0.5, p.y - 0.5, 0.0, 1.0), mvp);
    return o;
}
float4 ps(VSOut i) : SV_Target {
    if (params.x > 0.5) {
        float3 c = tex.Sample(samp, i.uv).rgb;
        return float4(c * color.rgb, color.a);
    }
    return color;
}
)";

struct Constants {
    XMFLOAT4X4 mvp;
    XMFLOAT4 color;
    XMFLOAT4 params;
};

} // namespace

bool DeskRenderer::AttachWindow(HWND window, int width, int height)
{
    DetachWindow();
    try {
        width_ = std::max(width, 16);
        height_ = std::max(height, 16);
        auto dxgiDevice = device_.as<IDXGIDevice>();
        com_ptr<IDXGIAdapter> adapter;
        check_hresult(dxgiDevice->GetAdapter(adapter.put()));
        com_ptr<IDXGIFactory2> factory;
        check_hresult(adapter->GetParent(IID_PPV_ARGS(factory.put())));
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = width_;
        desc.Height = height_;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        com_ptr<IDXGISwapChain1> swapChain;
        check_hresult(factory->CreateSwapChainForHwnd(device_.get(), window, &desc, nullptr, nullptr, swapChain.put()));
        factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
        swapChain_ = swapChain.as<IDXGISwapChain2>();
        swapChain_->SetMaximumFrameLatency(1);
        frameWait_ = swapChain_->GetFrameLatencyWaitableObject();
        window_ = window;
        return CreateTargets();
    } catch (const winrt::hresult_error& e) {
        error_ = L"Swap chain: " + std::wstring(e.message());
        swapChain_ = nullptr;
        window_ = nullptr;
        return false;
    }
}

void DeskRenderer::DetachWindow()
{
    if (!swapChain_) return;
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    target_ = nullptr;
    context_->ClearState();
    context_->Flush();
    if (frameWait_) CloseHandle(frameWait_);
    frameWait_ = nullptr;
    swapChain_ = nullptr;
    window_ = nullptr;
    CreateTargets(); // back to the offscreen image
}

bool DeskRenderer::Init(int width, int height)
{
    width_ = std::max(width, 16);
    height_ = std::max(height, 16);
    try {
        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2,
                                        D3D11_SDK_VERSION, device_.put(), nullptr, context_.put()));

        // The capture API needs a WinRT wrapper of the same device.
        auto dxgiDevice = device_.as<IDXGIDevice>();
        com_ptr<IInspectable> inspectable;
        check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice.get(), inspectable.put()));
        winrtDevice_ = inspectable.as<winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice>();

        com_ptr<ID3DBlob> vsBlob, psBlob, errors;
        if (FAILED(D3DCompile(kShader, sizeof(kShader) - 1, "desk", nullptr, nullptr, "vs", "vs_5_0", 0, 0, vsBlob.put(), errors.put())) ||
            FAILED(D3DCompile(kShader, sizeof(kShader) - 1, "desk", nullptr, nullptr, "ps", "ps_5_0", 0, 0, psBlob.put(), errors.put()))) {
            error_ = L"shader compile failed";
            return false;
        }
        check_hresult(device_->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, vs_.put()));
        check_hresult(device_->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, ps_.put()));

        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = sizeof(Constants);
        cb.Usage = D3D11_USAGE_DYNAMIC;
        cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        check_hresult(device_->CreateBuffer(&cb, nullptr, constants_.put()));

        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_ANISOTROPIC;
        sd.MaxAnisotropy = 8;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        check_hresult(device_->CreateSamplerState(&sd, sampler_.put()));

        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;
        rd.ScissorEnable = FALSE;
        rd.DepthClipEnable = TRUE;
        check_hresult(device_->CreateRasterizerState(&rd, raster_.put()));

        D3D11_BLEND_DESC bd{};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        check_hresult(device_->CreateBlendState(&bd, blend_.put()));

        return CreateTargets();
    } catch (const winrt::hresult_error& e) {
        error_ = L"Direct3D: " + std::wstring(e.message());
        return false;
    }
}

bool DeskRenderer::CreateTargets()
{
    target_ = nullptr;
    com_ptr<ID3D11Texture2D> buffer;
    if (swapChain_) {
        check_hresult(swapChain_->GetBuffer(0, IID_PPV_ARGS(buffer.put())));
    } else {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width_;
        desc.Height = height_;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        offscreen_ = nullptr;
        check_hresult(device_->CreateTexture2D(&desc, nullptr, offscreen_.put()));
        buffer = offscreen_;
    }
    check_hresult(device_->CreateRenderTargetView(buffer.get(), nullptr, target_.put()));
    return true;
}

void DeskRenderer::Resize(int width, int height)
{
    width = std::max(width, 16);
    height = std::max(height, 16);
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    target_ = nullptr;
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    context_->Flush();
    if (swapChain_) {
        check_hresult(swapChain_->ResizeBuffers(0, width_, height_, DXGI_FORMAT_UNKNOWN,
                                                DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT));
    }
    CreateTargets();
}

void DeskRenderer::WaitForFrame()
{
    if (frameWait_) WaitForSingleObjectEx(frameWait_, 100, TRUE);
}

void DeskRenderer::Draw(const std::vector<EyeView>& eyes, const std::vector<DrawQuad>& quads)
{
    const float black[4] = { 0, 0, 0, 1 }; // black is see-through on the glasses
    ID3D11RenderTargetView* rtv = target_.get();
    context_->OMSetRenderTargets(1, &rtv, nullptr);
    context_->ClearRenderTargetView(rtv, black);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    context_->IASetInputLayout(nullptr);
    context_->VSSetShader(vs_.get(), nullptr, 0);
    context_->PSSetShader(ps_.get(), nullptr, 0);
    ID3D11Buffer* cb = constants_.get();
    context_->VSSetConstantBuffers(0, 1, &cb);
    context_->PSSetConstantBuffers(0, 1, &cb);
    ID3D11SamplerState* sampler = sampler_.get();
    context_->PSSetSamplers(0, 1, &sampler);
    context_->RSSetState(raster_.get());
    context_->OMSetBlendState(blend_.get(), nullptr, 0xffffffff);

    for (const EyeView& eye : eyes) {
        context_->RSSetViewports(1, &eye.viewport);
        const XMMATRIX viewProjection = XMLoadFloat4x4(&eye.viewProjection);
        for (const DrawQuad& quad : quads) {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(context_->Map(cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) continue;
            Constants c{};
            XMStoreFloat4x4(&c.mvp, XMLoadFloat4x4(&quad.world) * viewProjection);
            c.color = quad.color;
            c.params = XMFLOAT4(quad.texture ? 1.0f : 0.0f, 0, 0, 0);
            std::memcpy(mapped.pData, &c, sizeof(c));
            context_->Unmap(cb, 0);
            ID3D11ShaderResourceView* srv = quad.texture;
            context_->PSSetShaderResources(0, 1, &srv);
            context_->Draw(4, 0);
        }
    }
    ID3D11ShaderResourceView* none = nullptr;
    context_->PSSetShaderResources(0, 1, &none);
}

void DeskRenderer::Present()
{
    if (swapChain_) swapChain_->Present(1, 0);
}

bool DeskRenderer::SavePng(const std::wstring& path)
{
    try {
        com_ptr<ID3D11Texture2D> source;
        if (swapChain_) check_hresult(swapChain_->GetBuffer(0, IID_PPV_ARGS(source.put())));
        else source = offscreen_;
        D3D11_TEXTURE2D_DESC desc{};
        source->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.MiscFlags = 0;
        com_ptr<ID3D11Texture2D> staging;
        check_hresult(device_->CreateTexture2D(&desc, nullptr, staging.put()));
        context_->CopyResource(staging.get(), source.get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check_hresult(context_->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));

        std::vector<BYTE> pixels(static_cast<size_t>(desc.Width) * desc.Height * 4);
        for (UINT y = 0; y < desc.Height; y++) {
            std::memcpy(&pixels[static_cast<size_t>(y) * desc.Width * 4], static_cast<BYTE*>(mapped.pData) + y * mapped.RowPitch, desc.Width * 4);
        }
        for (size_t i = 3; i < pixels.size(); i += 4) {
            pixels[i] = 255;
        }
        context_->Unmap(staging.get(), 0);

        com_ptr<IWICImagingFactory> wic;
        check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put())));
        com_ptr<IWICStream> stream;
        check_hresult(wic->CreateStream(stream.put()));
        check_hresult(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE));
        com_ptr<IWICBitmapEncoder> encoder;
        check_hresult(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put()));
        check_hresult(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));
        com_ptr<IWICBitmapFrameEncode> frame;
        check_hresult(encoder->CreateNewFrame(frame.put(), nullptr));
        check_hresult(frame->Initialize(nullptr));
        check_hresult(frame->SetSize(desc.Width, desc.Height));
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        check_hresult(frame->SetPixelFormat(&format));
        check_hresult(frame->WritePixels(desc.Height, desc.Width * 4, static_cast<UINT>(pixels.size()), pixels.data()));
        check_hresult(frame->Commit());
        check_hresult(encoder->Commit());
        return true;
    } catch (const winrt::hresult_error& e) {
        error_ = L"PNG: " + std::wstring(e.message());
        return false;
    }
}
