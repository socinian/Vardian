#pragma once

// Text for the glasses: a title and body drawn with GDI into a Direct3D 11
// texture, white on black (black is see-through on the glasses).

#include <Windows.h>
#include <d3d11.h>
#include <winrt/base.h>

#include <string>

class TextCard {
public:
    // Redraws only when the text changed. Sizes are in texture pixels.
    bool Set(ID3D11Device* device, ID3D11DeviceContext* context, const std::wstring& title, const std::wstring& body,
             int width = 1024, int height = 256, int fontPx = 30, COLORREF titleColor = RGB(90, 230, 140));
    ID3D11ShaderResourceView* srv() const { return srv_.get(); }
    int width() const { return width_; }
    int height() const { return height_; }

private:
    winrt::com_ptr<ID3D11Texture2D> texture_;
    winrt::com_ptr<ID3D11ShaderResourceView> srv_;
    std::wstring title_, body_;
    int width_ = 0, height_ = 0, fontPx_ = 0;
};
