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
    class Renderer
    {
    public:
        bool Init();                          // factories + D3D11/D2D devices
        bool AttachWindow(HWND hwnd);         // swap chain for a window
        bool CreateOffscreen(UINT w, UINT h); // render target for --screenshot
        bool Resize();                        // after WM_SIZE
        bool RecreateDevice();                // after device loss

        ID2D1DeviceContext* Context() const
        {
            return m_Ctx.Get();
        }
        ID2D1Bitmap1* Target() const
        {
            return m_Target.Get();
        }
        IWICImagingFactory* Wic() const
        {
            return m_Wic.Get();
        }
        ID2D1Factory1* Factory() const
        {
            return m_D2dFactory.Get();
        }
        IDWriteFactory* DWrite() const
        {
            return m_Dwrite.Get();
        }
        UINT Width() const
        {
            return m_Width;
        }
        UINT Height() const
        {
            return m_Height;
        }
        bool UsingWarp() const
        {
            return m_Warp;
        }
        void ForceSoftware(bool on)
        {
            m_ForceWarp = on;
        } // --software: draw on the CPU, as in a VM with no GPU

        void BeginDraw(float dpi);
        HRESULT EndDraw();
        HRESULT Present(UINT syncInterval);
        bool SavePng(const std::wstring& path);

    private:
        bool CreateDevice();
        bool CreateSwapChain();
        bool CreateTargetFromSwapChain();

        ComPtr<ID3D11Device> m_D3d;
        ComPtr<ID3D11DeviceContext> m_D3dCtx;
        ComPtr<IDXGISwapChain1> m_Swap;
        ComPtr<ID2D1Factory1> m_D2dFactory;
        ComPtr<ID2D1Device> m_D2dDevice;
        ComPtr<ID2D1DeviceContext> m_Ctx;
        ComPtr<ID2D1Bitmap1> m_Target;
        ComPtr<IDWriteFactory> m_Dwrite;
        ComPtr<IWICImagingFactory> m_Wic;
        HWND m_Hwnd = nullptr;
        UINT m_Width = 0, m_Height = 0;
        bool m_Offscreen = false;
        bool m_Warp = false;
        bool m_ForceWarp = false;
    };
}
