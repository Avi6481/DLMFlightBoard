#include "Common.hpp"
#include "Render.h"
#include "Initialization.h"

#include "App/Renderer.h"
#include "FileManager/Settings.h"
#include "Main/Options.h"
#include "Functions/FlightFeatures/Board/BoardData.h"

#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"

#include "UI/Map/Basemap.h"

#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Icon/Icon.h"
#include "UI/Widgets/Plane/Plane.h"

#include "UI/Panels/Background/Background.h"
#include "View/DebugView/DebugView.h"
#include "UI/Panels/Header/Header.h"
#include "UI/Panels/Notification/Notification.h"
#include "UI/Panels/Ticker/Ticker.h"

#include "View/BoardView/BoardView.h"
#include "View/MapView/MapView.h"
#include "View/NightView/NightView.h"
#include "View/QuietView/QuietView.h"
#include "View/RoadsView/RoadsView.h"

namespace UI
{
    using D2D1::Matrix3x2F;

    static constexpr float CanvasHeight = 1080.f; // every size in the UI is in DIPs on a canvas this high
    static constexpr double PixelShiftSeconds = 150;

    // Whole-screen modes: the board or the night screen, in English or French. A change is never
    // a cut: the last frame of the old picture is kept and faded out over the new one.
    static bool s_ModeInit = false;
    static Lang::Language s_Language = Lang::Language::En;
    static float s_FadeAlpha = 0.f;
    static ComPtr<ID2D1Bitmap1> s_Snapshot;
    static double s_LastFrameTime = 0;

    bool Initialize()
    {
        return Initialization::Initialize();
    }

    static Screen s_Forced = Screen::Auto;

    void ForceScreen(Screen screen)
    {
        s_Forced = screen;
    }

    Screen ForcedScreen()
    {
        return s_Forced;
    }

    static std::string s_ForcedLanguage;

    void ForceLanguage(const std::string& language)
    {
        s_ForcedLanguage = language;
    }

    const std::string& ForcedLanguage()
    {
        return s_ForcedLanguage;
    }

    bool Idle()
    {
        return s_ModeInit && Core::g_Status.Night && s_FadeAlpha <= 0.f;
    }

    void ReleaseDeviceResources()
    {
        Core::ReleaseDrawResources();
        Map::ReleaseBasemap();
        Widgets::ReleasePlane();
        Widgets::ReleaseIcons();
        Panels::ReleaseBackground();
        Panels::ReleaseTicker();
        View::Roads::ReleaseCameras();

        s_Snapshot.Reset();
        s_FadeAlpha = 0.f;
    }

    void StyleChanged()
    {
        Map::ReleaseBasemap();
        Panels::ReleaseBackground();
        Panels::ReleaseTicker();
        Style::RequestLayout();
    }

    // "alternate" swaps every languageSeconds, on the clock, so the switch is predictable.
    static Lang::Language WantLanguage(double now)
    {
        const Config::Settings& settings = Config::g_Settings;

        const std::string& language = s_ForcedLanguage.empty() ? settings.Language : s_ForcedLanguage;

        if (language == "fr")
            return Lang::Language::Fr;

        if (language == "en")
            return Lang::Language::En;

        const long long slot = static_cast<long long>(std::floor(now / std::max(5.0, settings.LanguageSeconds)));
        return (slot & 1) ? Lang::Language::Fr : Lang::Language::En;
    }

    // Copies what is on screen so the next frames can fade it out over the new picture.
    static bool TakeSnapshot()
    {
        ID2D1Bitmap1* target = App::g_Renderer.Target();
        if (!target)
            return false;

        const D2D1_SIZE_U size = target->GetPixelSize();
        if (s_Snapshot && (s_Snapshot->GetPixelSize().width != size.width || s_Snapshot->GetPixelSize().height != size.height))
            s_Snapshot.Reset();

        if (!s_Snapshot)
        {
            const float dpi = Core::g_Status.Dpi;
            D2D1_PIXEL_FORMAT format = target->GetPixelFormat();
            if (FAILED(Core::Context()->CreateBitmap(size, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, format, dpi, dpi), &s_Snapshot)))
            {
                format.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
                if (FAILED(Core::Context()->CreateBitmap(size, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, format, dpi, dpi), &s_Snapshot)))
                    return false;
            }
        }

        const HRESULT hr = s_Snapshot->CopyFromBitmap(nullptr, target, nullptr);
        if (FAILED(hr))
        {
            static bool s_Logged = false;
            if (!s_Logged)
                Log(L"screen cross-fade unavailable (0x%08X) - switching without a fade", static_cast<unsigned>(hr));
            s_Logged = true;
        }
        return SUCCEEDED(hr);
    }

    // A slow 1-2 px drift of the whole picture, to protect OLED and plasma TVs.
    static void ApplyPixelShift()
    {
        static const int s_Offsets[8][2] = {{0, 0}, {1, 0}, {2, 1}, {1, 2}, {0, 2}, {-1, 1}, {-1, 0}, {0, -1}};

        float x = 0.f, y = 0.f;
        if (Config::g_Settings.PixelShift)
        {
            int step = static_cast<int>(std::fmod(std::floor(Core::g_Status.Now / PixelShiftSeconds), 8.0));
            if (step < 0)
                step += 8;
            x = s_Offsets[step][0] * Core::Pixel();
            y = s_Offsets[step][1] * Core::Pixel();
        }
        Core::Context()->SetTransform(Matrix3x2F::Translation(x, y));
    }

    static void DrawScreenFade()
    {
        if (s_FadeAlpha > 0.f && s_Snapshot)
        {
            Core::Context()->SetTransform(Matrix3x2F::Identity());
            Core::Context()->DrawBitmap(s_Snapshot.Get(), D2D1::RectF(0, 0, Core::g_Status.Width, Core::g_Status.Height), s_FadeAlpha,
                                        D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }

        s_FadeAlpha = Animation::Ease(s_FadeAlpha, 0.f, Animation::g_AnimationStyle.ScreenFade);
        if (s_FadeAlpha < 0.004f)
            s_FadeAlpha = 0.f;
    }

    // Waking from the night screen: everything appears in place under the fade instead of animating in.
    static void ResetViews()
    {
        View::Board::Reset();
        View::Map::Reset();
        Panels::ClearNotifications();
        Core::g_Status.Primed = false;
    }

    HRESULT Render(double now)
    {
        Core::Status& status = Core::g_Status;

        if (!Core::CreateDrawResources())
            return E_FAIL;

        const float pixelWidth = static_cast<float>(App::g_Renderer.Width());
        const float pixelHeight = static_cast<float>(App::g_Renderer.Height());
        ++status.Frame;
        if (pixelWidth < 1 || pixelHeight < 1)
            return S_OK;

        status.Dpi = 96.f * pixelHeight / CanvasHeight;
        status.Height = CanvasHeight;
        status.Width = CanvasHeight * pixelWidth / pixelHeight;
        status.DeltaTime = static_cast<float>(std::clamp(now - s_LastFrameTime, 0.0, 0.1));
        status.Now = now;

        if (Style::UpdateLayout())
        {
            Map::LayoutMap();
            View::Map::Reset();
        }
        Map::UpdateMapArea(Features::Flights::BoardData::English.Trips, View::Map::Primed());
        Map::UpdateBasemap();

        bool wantNight = Features::Flights::BoardData::English.Night;
        bool wantQuiet = Features::Flights::BoardData::English.Quiet && !wantNight;
        if (s_Forced != Screen::Auto)
        {
            wantNight = s_Forced == Screen::Night;
            wantQuiet = s_Forced == Screen::Quiet;
        }
        const Lang::Language wantLanguage = WantLanguage(now);
        if (!s_ModeInit)
        {
            s_ModeInit = true; // the first frame starts in the right mode, no fade
            status.Night = wantNight;
            status.Quiet = wantQuiet;
            s_Language = wantLanguage;
        }
        Lang::Scope language(s_Language);

        App::g_Renderer.BeginDraw(status.Dpi);
        Panels::DrawBackground();
        ApplyPixelShift();

        if (status.Night)
        {
            View::Night::View();
        }
        else if (status.Quiet)
        {
            View::Quiet::View();
        }
        else
        {
            View::Map::View();
            View::Roads::View();
            Panels::DrawNotifications();
            View::Board::View();
            Panels::DrawTicker();
            Panels::DrawHeader();
            status.Primed = true;
        }
        status.LanguageSwitched = false;
        if (Main::g_Options.Debug)
            View::Debug::View();

        DrawScreenFade();
        const HRESULT hr = App::g_Renderer.EndDraw();
        s_LastFrameTime = now;

        // Mode and language changes take effect on the next frame, fading out from this one.
        if (SUCCEEDED(hr) && (wantNight != status.Night || wantQuiet != status.Quiet || wantLanguage != s_Language))
        {
            s_FadeAlpha = TakeSnapshot() ? 1.f : 0.f;
            status.LanguageSwitched = wantLanguage != s_Language;
            s_Language = wantLanguage;
            if (status.Night || status.Quiet)
                ResetViews();
            status.Night = wantNight;
            status.Quiet = wantQuiet;
        }

        if (status.Frame % 600 == 0)
            Core::TrimTextCache();

        return hr;
    }
}
