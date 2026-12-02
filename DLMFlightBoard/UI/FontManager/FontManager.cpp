#include "Common.hpp"
#include "FontManager.h"

#include "App/Renderer.h"

namespace UI::FontManager
{
    static constexpr int FontCount = static_cast<int>(Font::Count);

    static ComPtr<IDWriteTextFormat> s_Formats[FontCount];
    static ComPtr<IDWriteInlineObject> s_Ellipsis[FontCount];

    struct FontDef
    {
        Font Id;
        bool Italic; // Segoe UI italic, for water names on the map
        DWRITE_FONT_WEIGHT Weight;
        float Size;
    };

    static constexpr DWRITE_FONT_WEIGHT SemiBold = DWRITE_FONT_WEIGHT_SEMI_BOLD;
    static constexpr DWRITE_FONT_WEIGHT Regular = DWRITE_FONT_WEIGHT_REGULAR;
    static constexpr DWRITE_FONT_WEIGHT SemiLight = DWRITE_FONT_WEIGHT_SEMI_LIGHT;

    static constexpr FontDef Fonts[] = {
        {Font::Title, false, SemiBold, 30.f},
        {Font::Subtitle, false, Regular, 14.f},
        {Font::Clock, false, SemiLight, 54.f},
        {Font::Date, false, Regular, 14.f},
        {Font::Colhead, false, Regular, 13.f},
        {Font::Flight, false, SemiBold, 26.f},
        {Font::Sub, false, Regular, 15.f},
        {Font::Place, false, SemiBold, 22.f},
        {Font::Placesub, false, Regular, 14.f},
        {Font::Time, false, SemiBold, 26.f},
        {Font::Delta, false, SemiBold, 14.f},
        {Font::Pill, false, SemiBold, 14.f},
        {Font::MapPlace, false, Regular, 13.f},
        {Font::MapWater, true, Regular, 14.f},
        {Font::MapRegion, false, SemiLight, 17.f},
        {Font::Airport, false, SemiBold, 16.f},
        {Font::AirportHome, false, SemiBold, 18.f},
        {Font::AirportCode, false, Regular, 13.f},
        {Font::Plane, false, SemiBold, 17.f},
        {Font::PlaneSmall, false, Regular, 14.f},
        {Font::Legend, false, Regular, 14.f},
        {Font::Foot, false, Regular, 14.f},
        {Font::Notice, false, Regular, 17.f},
        {Font::Toast, false, Regular, 16.f},
        {Font::Badge, false, SemiBold, 13.f},
        {Font::PlaceSmall, false, SemiBold, 18.f}, // long multi-stop destinations
        {Font::HeroLabel, false, SemiBold, 13.f},
        {Font::HeroDest, false, SemiBold, 46.f},
        {Font::HeroDestSmall, false, SemiBold, 32.f},
        {Font::HeroTime, false, SemiLight, 64.f},
        {Font::HeroText, false, Regular, 19.f},
        {Font::HeroCount, false, SemiBold, 22.f},
        {Font::OverTitle, false, SemiBold, 17.f},
        {Font::OverText, false, Regular, 15.f},
        {Font::AlertTitle, false, SemiBold, 19.f},
        {Font::NightClock, false, SemiLight, 200.f},
        {Font::NightDate, false, SemiBold, 20.f},
        {Font::QuietTemp, false, SemiLight, 120.f},
    };

    bool InitializeFonts()
    {
        IDWriteFactory* dwrite = App::g_Renderer.DWrite();

        ComPtr<IDWriteFontCollection> system;
        dwrite->GetSystemFontCollection(&system);
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (system)
            system->FindFamilyName(L"Bahnschrift", &index, &exists);

        const wchar_t* family = exists ? L"Bahnschrift" : L"Segoe UI";
        if (!exists)
            Log(L"Bahnschrift font not found; using Segoe UI");

        for (const FontDef& def : Fonts)
        {
            const int slot = static_cast<int>(def.Id);
            if (FAILED(dwrite->CreateTextFormat(def.Italic ? L"Segoe UI" : family, nullptr, def.Weight,
                                                def.Italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
                                                DWRITE_FONT_STRETCH_NORMAL, def.Size, L"en-ca", &s_Formats[slot])))
                return false;

            s_Formats[slot]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            dwrite->CreateEllipsisTrimmingSign(s_Formats[slot].Get(), &s_Ellipsis[slot]);
        }

        return true;
    }

    IDWriteTextFormat* Format(Font font)
    {
        return s_Formats[static_cast<int>(font)].Get();
    }

    IDWriteInlineObject* Ellipsis(Font font)
    {
        return s_Ellipsis[static_cast<int>(font)].Get();
    }
}
