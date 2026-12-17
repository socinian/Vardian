#pragma once

// Live capture of one top-level window into a Direct3D 11 texture, using
// Windows.Graphics.Capture (Windows 10 1903+). The window keeps rendering
// normally; it may be covered by other windows or sit on any monitor, but
// a minimized window produces no new frames.

#include <Windows.h>
#include <d3d11.h>
#include <winrt/base.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <string>
#include <vector>

struct WindowInfo {
    HWND hwnd = nullptr;
    std::wstring title;
    std::wstring exe;      // file name only, e.g. "notepad.exe"
    RECT bounds{};         // on the desktop, physical pixels
    bool minimized = false;
};

// Visible, capturable top-level windows, front to back. Our own windows and
// windows on the excluded rectangle (the glasses' display) can be left out.
std::vector<WindowInfo> ListCapturableWindows(const std::vector<HWND>& exclude);
bool QueryWindowInfo(HWND hwnd, WindowInfo& info);

class WindowCapture {
public:
    WindowCapture(HWND hwnd, ID3D11Device* device,
                  const winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice& winrtDevice);
    ~WindowCapture();
    WindowCapture(const WindowCapture&) = delete;
    WindowCapture& operator=(const WindowCapture&) = delete;

    // Copies the newest frame (if any) into the texture. Call once per render
    // frame on the rendering thread. Returns true if the picture changed.
    bool Update(ID3D11DeviceContext* context);

    HWND hwnd() const { return hwnd_; }
    bool ok() const { return started_ && !closed_; }
    bool closed() const { return closed_; }
    bool hasFrame() const { return srv_ != nullptr; }
    int width() const { return width_; }
    int height() const { return height_; }
    // With mipmaps on, the view samples the whole mip chain, so windows drawn
    // smaller than 1:1 (compact mode, far away) stay smooth instead of shimmering.
    ID3D11ShaderResourceView* srv() const { return s_mipmaps ? srv_.get() : srvTop_.get(); }
    // Rebuild the mip chain at the next Update even without a new frame (benchmark).
    void MarkStale() { mipsStale_ = true; }

    static void SetMipmaps(bool on) { s_mipmaps = on; }
    static bool Mipmaps() { return s_mipmaps; }
    const std::wstring& error() const { return error_; }

    // Windows 11: hide the yellow "being captured" border (asks once).
    static void RequestBorderless();

private:
    HWND hwnd_;
    winrt::com_ptr<ID3D11Device> device_;
    winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice winrtDevice_{ nullptr };
    winrt::Windows::Graphics::Capture::GraphicsCaptureItem item_{ nullptr };
    winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool pool_{ nullptr };
    winrt::Windows::Graphics::Capture::GraphicsCaptureSession session_{ nullptr };
    winrt::event_token closedToken_{};
    winrt::com_ptr<ID3D11Texture2D> texture_;
    winrt::com_ptr<ID3D11ShaderResourceView> srv_;     // the whole mip chain
    winrt::com_ptr<ID3D11ShaderResourceView> srvTop_;  // the full-size level only (mipmaps off)
    bool mipsStale_ = false;
    static inline bool s_mipmaps = true;
    winrt::Windows::Graphics::SizeInt32 poolSize_{ 0, 0 };
    int width_ = 0, height_ = 0;
    bool started_ = false;
    volatile bool closed_ = false;
    std::wstring error_;
};
