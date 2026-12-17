#include "WindowCapture.h"

#include <dwmapi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.DirectX.h>

#include <algorithm>

using namespace winrt;
using namespace winrt::Windows::Graphics;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;

namespace {

std::wstring ExeName(HWND hwnd)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    std::wstring name;
    if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t path[MAX_PATH];
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(process, 0, path, &size)) {
            name = path;
            const size_t slash = name.find_last_of(L"\\/");
            if (slash != std::wstring::npos) name = name.substr(slash + 1);
        }
        CloseHandle(process);
    }
    return name;
}

bool IsCloaked(HWND hwnd)
{
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0;
}

} // namespace

bool QueryWindowInfo(HWND hwnd, WindowInfo& info)
{
    if (!IsWindow(hwnd)) return false;
    info.hwnd = hwnd;
    const int length = GetWindowTextLengthW(hwnd);
    info.title.assign(length, L'\0');
    if (length > 0) GetWindowTextW(hwnd, info.title.data(), length + 1);
    info.exe = ExeName(hwnd);
    info.minimized = IsIconic(hwnd) != FALSE;
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &info.bounds, sizeof(info.bounds)))) {
        GetWindowRect(hwnd, &info.bounds);
    }
    return true;
}

std::vector<WindowInfo> ListCapturableWindows(const std::vector<HWND>& exclude)
{
    struct Context {
        const std::vector<HWND>* exclude;
        std::vector<WindowInfo> windows;
    } context{ &exclude, {} };

    EnumWindows([](HWND hwnd, LPARAM param) -> BOOL {
        auto* ctx = reinterpret_cast<Context*>(param);
        if (!IsWindowVisible(hwnd) || IsCloaked(hwnd)) return TRUE;
        if (GetAncestor(hwnd, GA_ROOT) != hwnd || GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
        const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (exStyle & WS_EX_TOOLWINDOW) return TRUE;
        if (std::find(ctx->exclude->begin(), ctx->exclude->end(), hwnd) != ctx->exclude->end()) return TRUE;
        WindowInfo info;
        if (!QueryWindowInfo(hwnd, info) || info.title.empty()) return TRUE;
        // Shell surfaces that are not real application windows.
        wchar_t cls[64] = {};
        GetClassNameW(hwnd, cls, 64);
        if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"Shell_TrayWnd") == 0 ||
            wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Windows.UI.Core.CoreWindow") == 0) {
            return TRUE;
        }
        ctx->windows.push_back(std::move(info));
        return TRUE;
    }, reinterpret_cast<LPARAM>(&context));
    return context.windows;
}

void WindowCapture::RequestBorderless()
{
    static bool asked = false;
    if (asked) return;
    asked = true;
    try {
        if (winrt::Windows::Foundation::Metadata::ApiInformation::IsApiContractPresent(L"Windows.Foundation.UniversalApiContract", 12)) {
            // Fire and forget: the answer applies to sessions created later.
            GraphicsCaptureAccess::RequestAccessAsync(GraphicsCaptureAccessKind::Borderless);
        }
    } catch (...) {
    }
}

WindowCapture::WindowCapture(HWND hwnd, ID3D11Device* device,
                             const Direct3D11::IDirect3DDevice& winrtDevice)
    : hwnd_(hwnd), winrtDevice_(winrtDevice)
{
    device_.copy_from(device);
    try {
        auto interop = get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        check_hresult(interop->CreateForWindow(hwnd, guid_of<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem>(),
                                               put_abi(item_)));
        poolSize_ = item_.Size();
        // Free-threaded pool: frames are polled from the render loop, so no
        // dispatcher queue is needed on this thread.
        pool_ = Direct3D11CaptureFramePool::CreateFreeThreaded(winrtDevice_, DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, poolSize_);
        session_ = pool_.CreateCaptureSession(item_);
        try { session_.IsCursorCaptureEnabled(true); } catch (...) {}
        try { session_.IsBorderRequired(false); } catch (...) {}
        closedToken_ = item_.Closed([this](auto&&, auto&&) { closed_ = true; });
        session_.StartCapture();
        started_ = true;
    } catch (const hresult_error& e) {
        error_ = std::wstring(e.message());
        if (error_.empty()) error_ = L"capture failed";
    } catch (...) {
        error_ = L"capture failed";
    }
}

WindowCapture::~WindowCapture()
{
    try {
        if (item_) item_.Closed(closedToken_);
        if (session_) session_.Close();
        if (pool_) pool_.Close();
    } catch (...) {
    }
}

bool WindowCapture::Update(ID3D11DeviceContext* context)
{
    if (!started_ || closed_) return false;
    bool changed = false;
    try {
        // Drain the pool and keep only the newest frame.
        Direct3D11CaptureFrame newest{ nullptr };
        while (auto frame = pool_.TryGetNextFrame()) {
            newest = frame;
        }
        if (!newest) {
            if (s_mipmaps && mipsStale_ && srv_) {
                context->GenerateMips(srv_.get());
                mipsStale_ = false;
            }
            return false;
        }

        const SizeInt32 size = newest.ContentSize();
        com_ptr<ID3D11Texture2D> surface;
        auto access = newest.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        check_hresult(access->GetInterface(guid_of<ID3D11Texture2D>(), surface.put_void()));

        D3D11_TEXTURE2D_DESC sdesc{};
        surface->GetDesc(&sdesc);
        // The visible picture is ContentSize; the pool surface may be larger.
        const int w = std::clamp(size.Width, 1, static_cast<int>(sdesc.Width));
        const int h = std::clamp(size.Height, 1, static_cast<int>(sdesc.Height));

        if (!texture_ || w != width_ || h != height_) {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = w;
            desc.Height = h;
            desc.MipLevels = 0; // the full chain, down to 1x1
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; // GenerateMips needs both
            desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
            texture_ = nullptr;
            srv_ = nullptr;
            srvTop_ = nullptr;
            check_hresult(device_->CreateTexture2D(&desc, nullptr, texture_.put()));
            check_hresult(device_->CreateShaderResourceView(texture_.get(), nullptr, srv_.put()));
            D3D11_SHADER_RESOURCE_VIEW_DESC top{};
            top.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            top.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            top.Texture2D.MostDetailedMip = 0;
            top.Texture2D.MipLevels = 1;
            check_hresult(device_->CreateShaderResourceView(texture_.get(), &top, srvTop_.put()));
            width_ = w;
            height_ = h;
        }
        D3D11_BOX box{ 0, 0, 0, static_cast<UINT>(w), static_cast<UINT>(h), 1 };
        context->CopySubresourceRegion(texture_.get(), 0, 0, 0, 0, surface.get(), 0, &box);
        changed = true;
        mipsStale_ = true;
        if (s_mipmaps) {
            context->GenerateMips(srv_.get());
            mipsStale_ = false;
        }

        // The window was resized: resize the pool so later frames fit.
        if (size.Width != poolSize_.Width || size.Height != poolSize_.Height) {
            poolSize_ = size;
            pool_.Recreate(winrtDevice_, DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, poolSize_);
        }
    } catch (...) {
        // A failing frame is skipped; a closed window is reported by Closed.
    }
    return changed;
}
