#include "DeskText.h"

#include <vector>

bool TextCard::Set(ID3D11Device* device, ID3D11DeviceContext* context, const std::wstring& title, const std::wstring& body,
                   int width, int height, int fontPx, COLORREF titleColor)
{
    if (srv_ && title == title_ && body == body_ && width == width_ && height == height_ && fontPx == fontPx_) return true;
    title_ = title;
    body_ = body;
    fontPx_ = fontPx;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap) {
        DeleteDC(dc);
        return false;
    }
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    RECT all{ 0, 0, width, height };
    FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    // A thin frame, so the card reads as one thing in the room.
    HBRUSH frame = CreateSolidBrush(RGB(70, 90, 110));
    FrameRect(dc, &all, frame);
    DeleteObject(frame);
    SetBkMode(dc, TRANSPARENT);

    const int pad = fontPx / 2;
    RECT area{ pad, pad / 2, width - pad, height - pad / 2 };
    HFONT titleFont = CreateFontW(-fontPx, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT bodyFont = CreateFontW(-fontPx * 9 / 10, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, titleFont);
    if (!title.empty()) {
        SetTextColor(dc, titleColor);
        RECT r = area;
        DrawTextW(dc, title.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
        DrawTextW(dc, title.c_str(), -1, &area, DT_WORDBREAK | DT_NOPREFIX);
        area.top += (r.bottom - r.top) + pad / 3;
    }
    SelectObject(dc, bodyFont);
    SetTextColor(dc, RGB(235, 240, 245));
    DrawTextW(dc, body.c_str(), -1, &area, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
    GdiFlush();

    // GDI leaves alpha at 0: make every pixel opaque.
    auto* pixels = static_cast<UINT32*>(bits);
    for (int i = 0; i < width * height; i++) pixels[i] |= 0xFF000000u;

    if (!texture_ || width != width_ || height != height_) {
        texture_ = nullptr;
        srv_ = nullptr;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, texture_.put())) ||
            FAILED(device->CreateShaderResourceView(texture_.get(), nullptr, srv_.put()))) {
            texture_ = nullptr;
            srv_ = nullptr;
        }
        width_ = width;
        height_ = height;
    }
    if (texture_) context->UpdateSubresource(texture_.get(), 0, nullptr, bits, width * 4, 0);

    SelectObject(dc, oldFont);
    DeleteObject(titleFont);
    DeleteObject(bodyFont);
    SelectObject(dc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return srv_ != nullptr;
}
