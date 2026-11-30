#include "Common.hpp"
#include "Renderer.h"

namespace App
{
    Renderer g_Renderer;

    bool Renderer::Init()
    {
        D2D1_FACTORY_OPTIONS opts{};
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &opts,
                                     reinterpret_cast<void**>(m_D2dFactory.GetAddressOf()))))
        {
            Log(L"D2D1CreateFactory failed");
            return false;
        }
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(m_Dwrite.GetAddressOf()))))
        {
            Log(L"DWriteCreateFactory failed");
            return false;
        }
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_Wic));
        return CreateDevice();
    }

    bool Renderer::CreateDevice()
    {
        const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                            D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3};
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT; // required for Direct2D interop
        D3D_FEATURE_LEVEL got{};
        HRESULT hr = m_ForceWarp ? E_FAIL
                                 : D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, ARRAYSIZE(levels),
                                                     D3D11_SDK_VERSION, &m_D3d, &got, &m_D3dCtx);
        m_Warp = false;
        if (FAILED(hr))
        {
            if (m_ForceWarp)
                Log(L"--software: drawing on the CPU (WARP)");
            else
                Log(L"hardware D3D11 device unavailable (0x%08X), using WARP", (unsigned)hr);
            hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, ARRAYSIZE(levels),
                                   D3D11_SDK_VERSION, &m_D3d, &got, &m_D3dCtx);
            m_Warp = true;
        }
        if (FAILED(hr))
        {
            Log(L"D3D11CreateDevice failed 0x%08X", (unsigned)hr);
            return false;
        }
        ComPtr<IDXGIDevice> dxgiDevice;
        m_D3d.As(&dxgiDevice);
        if (FAILED(m_D2dFactory->CreateDevice(dxgiDevice.Get(), &m_D2dDevice)) ||
            FAILED(m_D2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m_Ctx)))
        {
            Log(L"Direct2D device creation failed");
            return false;
        }
        m_Ctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); // TVs have unknown subpixel layouts
        m_Ctx->SetUnitMode(D2D1_UNIT_MODE_DIPS);
        Log(L"D3D11 device ready (feature level %x%s)", (unsigned)got, m_Warp ? L", WARP" : L"");
        return true;
    }

    bool Renderer::AttachWindow(HWND hwnd)
    {
        m_Hwnd = hwnd;
        m_Offscreen = false;
        return CreateSwapChain();
    }

    bool Renderer::CreateSwapChain()
    {
        ComPtr<IDXGIDevice> dxgiDevice;
        m_D3d.As(&dxgiDevice);
        ComPtr<IDXGIAdapter> adapter;
        dxgiDevice->GetAdapter(&adapter);
        ComPtr<IDXGIFactory2> factory;
        adapter->GetParent(IID_PPV_ARGS(&factory));

        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd.Scaling = DXGI_SCALING_STRETCH;
        sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        m_Swap.Reset();
        HRESULT hr = factory->CreateSwapChainForHwnd(m_D3d.Get(), m_Hwnd, &sd, nullptr, nullptr, &m_Swap);
        if (FAILED(hr))
        {
            Log(L"CreateSwapChainForHwnd failed 0x%08X", (unsigned)hr);
            return false;
        }
        factory->MakeWindowAssociation(m_Hwnd, DXGI_MWA_NO_ALT_ENTER);
        return CreateTargetFromSwapChain();
    }

    bool Renderer::CreateTargetFromSwapChain()
    {
        m_Ctx->SetTarget(nullptr);
        m_Target.Reset();
        ComPtr<IDXGISurface> surface;
        if (FAILED(m_Swap->GetBuffer(0, IID_PPV_ARGS(&surface))))
            return false;
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.f, 96.f);
        if (FAILED(m_Ctx->CreateBitmapFromDxgiSurface(surface.Get(), &bp, &m_Target)))
            return false;
        D2D1_SIZE_U s = m_Target->GetPixelSize();
        m_Width = s.width;
        m_Height = s.height;
        return true;
    }

    bool Renderer::CreateOffscreen(UINT w, UINT h)
    {
        m_Offscreen = true;
        m_Ctx->SetTarget(nullptr);
        m_Target.Reset();
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f,
            96.f);
        if (FAILED(m_Ctx->CreateBitmap(D2D1::SizeU(w, h), nullptr, 0, &bp, &m_Target)))
            return false;
        m_Width = w;
        m_Height = h;
        return true;
    }

    bool Renderer::Resize()
    {
        if (m_Offscreen || !m_Swap)
            return true;
        m_Ctx->SetTarget(nullptr);
        m_Target.Reset();
        HRESULT hr = m_Swap->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(hr))
        {
            Log(L"ResizeBuffers failed 0x%08X", (unsigned)hr);
            return false;
        }
        return CreateTargetFromSwapChain();
    }

    bool Renderer::RecreateDevice()
    {
        Log(L"recreating graphics device");
        m_Ctx.Reset();
        m_Target.Reset();
        m_Swap.Reset();
        m_D2dDevice.Reset();
        m_D3dCtx.Reset();
        m_D3d.Reset();
        if (!CreateDevice())
            return false;
        return m_Offscreen ? CreateOffscreen(m_Width, m_Height) : CreateSwapChain();
    }

    void Renderer::BeginDraw(float dpi)
    {
        m_Ctx->SetTarget(m_Target.Get());
        m_Ctx->SetDpi(dpi, dpi);
        m_Ctx->BeginDraw();
        m_Ctx->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    HRESULT Renderer::EndDraw()
    {
        return m_Ctx->EndDraw();
    }

    HRESULT Renderer::Present(UINT syncInterval)
    {
        if (m_Offscreen || !m_Swap)
            return S_OK;
        DXGI_PRESENT_PARAMETERS pp{};
        return m_Swap->Present1(syncInterval, 0, &pp);
    }

    bool Renderer::SavePng(const std::wstring& path)
    {
        if (!m_Wic || !m_Target)
            return false;
        D2D1_SIZE_U size = m_Target->GetPixelSize();
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f, 96.f);
        ComPtr<ID2D1Bitmap1> cpu;
        if (FAILED(m_Ctx->CreateBitmap(size, nullptr, 0, &bp, &cpu)))
            return false;
        if (FAILED(cpu->CopyFromBitmap(nullptr, m_Target.Get(), nullptr)))
            return false;
        D2D1_MAPPED_RECT mapped{};
        if (FAILED(cpu->Map(D2D1_MAP_OPTIONS_READ, &mapped)))
            return false;

        // Force opaque alpha so viewers don't show a checkerboard.
        std::vector<uint8_t> pixels((size_t)size.width * size.height * 4);
        for (UINT y = 0; y < size.height; ++y)
        {
            const uint8_t* src = mapped.bits + (size_t)y * mapped.pitch;
            uint8_t* dst = pixels.data() + (size_t)y * size.width * 4;
            memcpy(dst, src, (size_t)size.width * 4);
            for (UINT x = 0; x < size.width; ++x)
                dst[x * 4 + 3] = 255;
        }
        cpu->Unmap();

        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> enc;
        ComPtr<IWICBitmapFrameEncode> frame;
        if (FAILED(m_Wic->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) ||
            FAILED(m_Wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) ||
            FAILED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
            FAILED(enc->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)))
            return false;
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
        frame->SetSize(size.width, size.height);
        frame->SetPixelFormat(&fmt);
        if (FAILED(frame->WritePixels(size.height, size.width * 4, (UINT)pixels.size(), pixels.data())))
            return false;
        return SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit());
    }

    void Renderer::Shutdown()
    {
        m_Target.Reset();
        m_Ctx.Reset();
        m_D2dDevice.Reset();
        m_Swap.Reset();
        m_D3dCtx.Reset();
        m_D3d.Reset();
        m_D2dFactory.Reset();
        m_Dwrite.Reset();
        m_Wic.Reset();
    }
}
