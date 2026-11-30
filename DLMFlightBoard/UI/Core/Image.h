#pragma once

namespace UI::Core
{
    // Decodes a picture (JPEG, PNG) and scales it once so it covers `pixelWidth` x `pixelHeight`.
    // Drawing it afterwards is 1:1, sharp and cheap. Null when the bytes aren't a picture.
    ComPtr<ID2D1Bitmap> DecodeImage(const std::string& bytes, UINT pixelWidth, UINT pixelHeight);
}
