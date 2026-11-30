#include "Common.hpp"
#include "Image.h"
#include "Draw.h"

#include "App/Renderer.h"

namespace UI::Core
{
    ComPtr<ID2D1Bitmap> DecodeImage(const std::string& bytes, UINT pixelWidth, UINT pixelHeight)
    {
        IWICImagingFactory* wic = App::g_Renderer.Wic();
        if (!wic || bytes.empty() || pixelWidth == 0 || pixelHeight == 0)
            return nullptr;

        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        UINT width = 0, height = 0;
        if (FAILED(wic->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data())), static_cast<DWORD>(bytes.size()))) ||
            FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) ||
            FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) || width == 0 || height == 0)
            return nullptr;

        // Fant is a proper box filter: a big camera picture shrinks without shimmer.
        const double scale = std::max(static_cast<double>(pixelWidth) / width, static_cast<double>(pixelHeight) / height);
        const UINT scaledWidth = std::max(pixelWidth, static_cast<UINT>(std::lround(width * scale)));
        const UINT scaledHeight = std::max(pixelHeight, static_cast<UINT>(std::lround(height * scale)));

        ComPtr<IWICBitmapScaler> scaler;
        ComPtr<IWICFormatConverter> converter;
        if (FAILED(wic->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(frame.Get(), scaledWidth, scaledHeight, WICBitmapInterpolationModeFant)) ||
            FAILED(wic->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut)))
            return nullptr;

        ComPtr<ID2D1Bitmap> bitmap;
        if (FAILED(Context()->CreateBitmapFromWicBitmap(converter.Get(), nullptr, &bitmap)))
            return nullptr;

        return bitmap;
    }
}
