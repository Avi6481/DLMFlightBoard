#pragma once
#include <d2d1_1.h>
#include <d2d1_2.h>
#include <d3d11_1.h>
#include <dwrite_1.h>
#include <dxgi1_2.h>
#include <wincodec.h>

#include <string>

#include "Core/Common/Common.h"

namespace App
{

// Owns the Direct3D 11 device and DXGI flip-model swap chain, and the Direct2D 1.1 /
// DirectWrite stack that draws into the swap chain's back buffer.
class Renderer {
public:
    bool Init();                         // factories + D3D11/D2D devices
    bool AttachWindow(HWND hwnd);        // swap chain for a window
    bool CreateOffscreen(UINT w, UINT h);// render target for --screenshot
    bool Resize();                       // after WM_SIZE
    bool RecreateDevice();               // after device loss

    ID2D1DeviceContext* Context() const { return ctx_.Get(); }
    ID2D1Bitmap1* Target() const { return target_.Get(); }
    IWICImagingFactory* Wic() const { return wic_.Get(); }
    ID2D1Factory1* Factory() const { return d2dFactory_.Get(); }
    IDWriteFactory* DWrite() const { return dwrite_.Get(); }
    UINT Width() const { return width_; }
    UINT Height() const { return height_; }
    bool UsingWarp() const { return warp_; }
    void ForceSoftware(bool on) { forceWarp_ = on; }  // --software: draw on the CPU, as in a VM with no GPU

    void BeginDraw(float dpi);
    HRESULT EndDraw();
    HRESULT Present(UINT syncInterval);
    bool SavePng(const std::wstring& path);

private:
    bool CreateDevice();
    bool CreateSwapChain();
    bool CreateTargetFromSwapChain();

    ComPtr<ID3D11Device> d3d_;
    ComPtr<ID3D11DeviceContext> d3dCtx_;
    ComPtr<IDXGISwapChain1> swap_;
    ComPtr<ID2D1Factory1> d2dFactory_;
    ComPtr<ID2D1Device> d2dDevice_;
    ComPtr<ID2D1DeviceContext> ctx_;
    ComPtr<ID2D1Bitmap1> target_;
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IWICImagingFactory> wic_;
    HWND hwnd_ = nullptr;
    UINT width_ = 0, height_ = 0;
    bool offscreen_ = false;
    bool warp_ = false;
    bool forceWarp_ = false;
};
}
