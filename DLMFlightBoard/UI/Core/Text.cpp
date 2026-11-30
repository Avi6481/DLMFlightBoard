#include "Common.hpp"
#include "Text.h"
#include "Draw.h"
#include "Status.h"

#include "App/Renderer.h"

namespace UI::Core
{
    // Laying text out is the expensive part, so each (font, width, spacing, string) is kept.
    struct TextEntry
    {
        ComPtr<IDWriteTextLayout> Layout;
        float Width = 0.f;
        float Height = 0.f;
        float Baseline = 0.f;
        uint64_t Frame = 0;
    };

    static std::unordered_map<std::wstring, TextEntry> s_Cache;

    static TextEntry* GetText(Font font, const std::wstring& text, float maxWidth, float spacing)
    {
        std::wstring key = std::to_wstring(static_cast<int>(font)) + L'|' + std::to_wstring(static_cast<int>(maxWidth)) + L'|' +
                           std::to_wstring(static_cast<int>(spacing * 10)) + L'|' + text;

        auto it = s_Cache.find(key);
        if (it != s_Cache.end())
        {
            it->second.Frame = g_Status.Frame;
            return &it->second;
        }

        TextEntry entry;
        if (FAILED(App::g_Renderer.DWrite()->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), FontManager::Format(font),
                                                              maxWidth > 0 ? maxWidth : 8192.f, 1024.f, &entry.Layout)))
            return nullptr;

        if (maxWidth > 0)
        {
            DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            entry.Layout->SetTrimming(&trimming, FontManager::Ellipsis(font));
        }

        if (spacing != 0 && !text.empty())
        {
            ComPtr<IDWriteTextLayout1> layout1;
            if (SUCCEEDED(entry.Layout.As(&layout1)))
                layout1->SetCharacterSpacing(0, spacing, 0, {0, static_cast<UINT32>(text.size())});
        }

        DWRITE_TEXT_METRICS metrics{};
        entry.Layout->GetMetrics(&metrics);
        entry.Width = std::max(0.f, metrics.width - (spacing > 0 ? spacing : 0));
        if (maxWidth > 0)
            entry.Width = std::min(entry.Width, maxWidth);
        entry.Height = metrics.height;

        DWRITE_LINE_METRICS line{};
        UINT32 count = 0;
        entry.Layout->GetLineMetrics(&line, 1, &count);
        entry.Baseline = line.baseline;
        entry.Frame = g_Status.Frame;

        return &s_Cache.emplace(std::move(key), std::move(entry)).first->second;
    }

    D2D1_SIZE_F Text(Font font, const std::wstring& text, float x, float baseline, D2D1_COLOR_F color, Align align, float maxWidth, float spacing)
    {
        if (text.empty() || color.a <= 0.003f)
            return {0, 0};

        TextEntry* entry = GetText(font, text, maxWidth, spacing);
        if (!entry)
            return {0, 0};

        float left = x;
        if (align == Align::Center)
            left = x - entry->Width / 2;
        else if (align == Align::Right)
            left = x - entry->Width;

        Context()->DrawTextLayout({Snap(left), Snap(baseline - entry->Baseline)}, entry->Layout.Get(), Brush(color), D2D1_DRAW_TEXT_OPTIONS_NONE);
        return {entry->Width, entry->Height};
    }

    float TextWidth(Font font, const std::wstring& text, float spacing)
    {
        if (text.empty())
            return 0.f;

        TextEntry* entry = GetText(font, text, 0.f, spacing);
        return entry ? entry->Width : 0.f;
    }

    void TrimTextCache()
    {
        for (auto it = s_Cache.begin(); it != s_Cache.end();)
        {
            if (g_Status.Frame - it->second.Frame > 600)
                it = s_Cache.erase(it);
            else
                ++it;
        }
    }
}
