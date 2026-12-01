#include "Common.hpp"
#include "IconShapes.h"

#include "UI/Core/Draw.h"

#include <cctype>

namespace UI::Icons
{
    static constexpr int IconCount = static_cast<int>(Icon::Count);

    static ComPtr<ID2D1PathGeometry> s_Stroke[IconCount];
    static ComPtr<ID2D1PathGeometry> s_Fill[IconCount];

    // Minimal SVG path reader: M L H V C S Q A Z (absolute and relative) plus "circle cx cy r".
    class PathReader
    {
    public:
        PathReader(ID2D1GeometrySink* sink, bool filled) : m_Sink(sink), m_Filled(filled)
        {
        }

        void Run(const char* d)
        {
            m_Cursor = d;
            m_Point = m_Ctrl = m_Start = {0, 0}; // each path string is its own <path>: a leading "m" is absolute
            char cmd = 0;
            while (true)
            {
                Skip();
                if (!*m_Cursor)
                    break;
                if (std::isalpha((unsigned char)*m_Cursor))
                    cmd = *m_Cursor++;
                else if (!cmd)
                    break;
                bool rel = std::islower((unsigned char)cmd) != 0;
                switch (std::toupper((unsigned char)cmd))
                {
                    case 'M':
                    {
                        D2D1_POINT_2F q = Pt(rel);
                        Begin(q);
                        cmd = rel ? 'l' : 'L'; // extra pairs after M are lines
                        break;
                    }
                    case 'L':
                        Line(Pt(rel));
                        break;
                    case 'H':
                        Line({Num() + (rel ? m_Point.x : 0), m_Point.y});
                        break;
                    case 'V':
                        Line({m_Point.x, Num() + (rel ? m_Point.y : 0)});
                        break;
                    case 'C':
                    {
                        D2D1_POINT_2F a = Pt(rel), b = Pt(rel), c = Pt(rel);
                        Curve(a, b, c);
                        break;
                    }
                    case 'S':
                    {
                        D2D1_POINT_2F a{2 * m_Point.x - m_Ctrl.x, 2 * m_Point.y - m_Ctrl.y};
                        D2D1_POINT_2F b = Pt(rel), c = Pt(rel);
                        Curve(a, b, c);
                        break;
                    }
                    case 'Q':
                    {
                        D2D1_POINT_2F a = Pt(rel), b = Pt(rel);
                        Open();
                        m_Sink->AddQuadraticBezier({a, b});
                        m_Ctrl = a;
                        m_Point = b;
                        break;
                    }
                    case 'A':
                    {
                        float rx = Num(), ry = Num(), rot = Num();
                        bool large = Flag(), sweep = Flag();
                        D2D1_POINT_2F e = Pt(rel);
                        Open();
                        m_Sink->AddArc(D2D1::ArcSegment(e, D2D1::SizeF(rx, ry), rot,
                                                        sweep ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                                                        large ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
                        m_Point = m_Ctrl = e;
                        break;
                    }
                    case 'Z':
                        if (m_Open)
                        {
                            m_Sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                            m_Open = false;
                        }
                        m_Point = m_Ctrl = m_Start;
                        cmd = 0;
                        break;
                    default:
                        return;
                }
            }
            End();
        }

        void Circle(float cx, float cy, float r)
        {
            End();
            m_Sink->BeginFigure({cx + r, cy}, D2D1_FIGURE_BEGIN_HOLLOW);
            m_Sink->AddArc(D2D1::ArcSegment({cx - r, cy}, D2D1::SizeF(r, r), 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
            m_Sink->AddArc(D2D1::ArcSegment({cx + r, cy}, D2D1::SizeF(r, r), 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
            m_Sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        }

        void End()
        {
            if (m_Open)
                m_Sink->EndFigure(D2D1_FIGURE_END_OPEN);
            m_Open = false;
        }

    private:
        void Skip()
        {
            while (*m_Cursor && (std::isspace((unsigned char)*m_Cursor) || *m_Cursor == ','))
                ++m_Cursor;
        }
        float Num()
        {
            Skip();
            char* end = nullptr;
            float v = std::strtof(m_Cursor, &end);
            m_Cursor = end ? end : m_Cursor + 1;
            return v;
        }
        bool Flag()
        { // arc flags may be written without separators ("1 1" or "11")
            Skip();
            bool v = *m_Cursor == '1';
            if (*m_Cursor)
                ++m_Cursor;
            return v;
        }
        D2D1_POINT_2F Pt(bool rel)
        {
            float x = Num(), y = Num();
            return rel ? D2D1_POINT_2F{m_Point.x + x, m_Point.y + y} : D2D1_POINT_2F{x, y};
        }
        void Begin(D2D1_POINT_2F q)
        {
            End();
            m_Sink->BeginFigure(q, m_Filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            m_Open = true;
            m_Point = m_Ctrl = m_Start = q;
        }
        void Open()
        {
            if (!m_Open)
                Begin(m_Point);
        }
        void Line(D2D1_POINT_2F q)
        {
            Open();
            m_Sink->AddLine(q);
            m_Point = m_Ctrl = q;
        }
        void Curve(D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_POINT_2F c)
        {
            Open();
            m_Sink->AddBezier({a, b, c});
            m_Ctrl = b;
            m_Point = c;
        }

        ID2D1GeometrySink* m_Sink;
        const char* m_Cursor = nullptr;
        D2D1_POINT_2F m_Point{}, m_Ctrl{}, m_Start{};
        bool m_Open = false;
        bool m_Filled = false;
    };

    struct Def
    {
        std::vector<const char*> Paths;
        std::vector<D2D1_ELLIPSE> Circles;
        const char* Fill = nullptr; // closed shape to fill as well
    };

    // The open-topped cloud the precipitation icons share.
    static constexpr const char* CloudTop = "M4 14.899A7 7 0 1 1 15.71 8h1.79a4.5 4.5 0 0 1 2.5 8.242";

    static Def Make(Icon i)
    {
        switch (i)
        {
            case Icon::Sun:
                return {{"M12 2v2", "M12 20v2", "m4.93 4.93 1.41 1.41", "m17.66 17.66 1.41 1.41", "M2 12h2", "M20 12h2",
                         "m6.34 17.66-1.41 1.41", "m19.07 4.93-1.41 1.41"},
                        {D2D1::Ellipse({12, 12}, 4, 4)}};
            case Icon::Moon:
                return {{"M12 3a6 6 0 0 0 9 9 9 9 0 1 1-9-9Z"}};
            case Icon::SunCloud:
                return {{"M12 2v2", "m4.93 4.93 1.41 1.41", "M20 12h2", "m19.07 4.93-1.41 1.41",
                         "M15.947 12.65a4 4 0 0 0-5.925-4.128", "M13 22H7a5 5 0 1 1 4.9-6H13a3 3 0 0 1 0 6Z"}};
            case Icon::MoonCloud:
                return {{"M10.188 8.5A6 6 0 0 1 16 4a1 1 0 0 0 6 6 6 6 0 0 1-3 5.197", "M13 16a3 3 0 1 1 0 6H7a5 5 0 1 1 4.9-6Z"}};
            case Icon::Cloud:
                return {{"M17.5 19H9a7 7 0 1 1 6.71-9h1.79a4.5 4.5 0 1 1 0 9Z"}};
            case Icon::Overcast:
                return {{"M17.5 21H9a7 7 0 1 1 6.71-9h1.79a4.5 4.5 0 1 1 0 9Z",
                         "M22 10a3 3 0 0 0-3-3h-2.207a5.502 5.502 0 0 0-10.702.5"}};
            case Icon::Rain:
                return {{CloudTop, "M16 14v6", "M8 14v6", "M12 16v6"}};
            case Icon::Drizzle:
                return {{CloudTop, "M8 19v1", "M8 14v1", "M16 19v1", "M16 14v1", "M12 21v1", "M12 16v1"}};
            case Icon::Snow:
                return {{CloudTop, "M8 15h.01", "M8 19h.01", "M12 17h.01", "M12 21h.01", "M16 15h.01", "M16 19h.01"}};
            case Icon::Ice:
                return {{CloudTop, "M16 14v2", "M8 14v2", "M16 20h.01", "M8 20h.01", "M12 16v2", "M12 22h.01"}};
            case Icon::Thunder:
                return {{"M6 16.326A7 7 0 1 1 15.71 8h1.79a4.5 4.5 0 0 1 .5 8.973", "m13 12-3 5h4l-3 5"}};
            case Icon::Fog:
                return {{CloudTop, "M16 17H7", "M17 21H9"}};
            case Icon::Wind:
                return {{"M12.8 19.6A2 2 0 1 0 14 16H2", "M17.5 8a2.5 2.5 0 1 1 2 4H2", "M9.8 4.4A2 2 0 1 1 11 8H2"}};
            case Icon::WindArrow:
                return {{"M12 2 19 21 12 17 5 21 12 2Z"}, {}, "M12 2 19 21 12 17 5 21 12 2Z"};
            case Icon::Clock:
                return {{"M12 6v6l4 2"}, {D2D1::Ellipse({12, 12}, 10, 10)}};
            case Icon::Check:
                return {{"M20 6 9 17l-5-5"}};
            case Icon::Cross:
                return {{"M18 6 6 18", "m6 6 12 12"}};
            case Icon::Warning:
                return {{"m21.73 18-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3", "M12 9v4", "M12 17h.01"}};
            case Icon::Aurora:
                // A ribbon of light over pines on the horizon (our own shape, same stroke rules).
                return {{"M2 8c3-3 6 2 10-1s7-3 10 0", "M2 12.5c3-3 6 2 10-1s7-3 10 0", "M2 21h20", "M5 21l2.5-6 2.5 6",
                         "M14 21l2-4.5 2 4.5", "M19.5 3h.01"}};
            case Icon::Camera:
                return {{"m16 13 5.223 3.482a.5.5 0 0 0 .777-.416V7.87a.5.5 0 0 0-.752-.432L16 10.5",
                         "M4 6h10a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2Z"}};
            default:
                return {};
        }
    }

    static ComPtr<ID2D1PathGeometry> Build(ID2D1Factory1* f, const std::vector<const char*>& paths,
                                           const std::vector<D2D1_ELLIPSE>& circles, bool filled = false)
    {
        ComPtr<ID2D1PathGeometry> g;
        if (FAILED(f->CreatePathGeometry(&g)))
            return nullptr;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(g->Open(&sink)))
            return nullptr;
        PathReader r(sink.Get(), filled);
        for (const char* d : paths)
            r.Run(d);
        for (const auto& c : circles)
            r.Circle(c.point.x, c.point.y, c.radiusX);
        r.End();
        sink->Close();
        return g;
    }

    bool InitializeShapes()
    {
        ID2D1Factory1* factory = Core::Factory();
        for (int i = 0; i < IconCount; ++i)
        {
            Def def = Make(static_cast<Icon>(i));
            s_Stroke[i] = Build(factory, def.Paths, def.Circles);
            if (def.Fill)
                s_Fill[i] = Build(factory, {def.Fill}, {}, true);
            if (!s_Stroke[i])
                return false;
        }
        return true;
    }

    ID2D1PathGeometry* Stroke(Icon icon)
    {
        return s_Stroke[static_cast<int>(icon)].Get();
    }

    ID2D1PathGeometry* Fill(Icon icon)
    {
        return s_Fill[static_cast<int>(icon)].Get();
    }

    Icon WeatherIcon(const std::string& wx, const std::string& cover, bool day)
    {
        std::string g = wx.substr(0, wx.find(' '));
        if (!g.empty() && (g[0] == '-' || g[0] == '+'))
            g = g.substr(1);
        if (g.rfind("VC", 0) == 0)
            g = g.substr(2);
        auto has = [&](const char* code)
        { return g.find(code) != std::string::npos; };
        if (!g.empty())
        {
            if (has("TS"))
                return Icon::Thunder;
            if (has("FZ") && (has("RA") || has("DZ")))
                return Icon::Ice;
            if (has("PL") || has("GR") || has("GS") || has("IC"))
                return Icon::Ice;
            if (has("BLSN") || has("DRSN"))
                return Icon::Wind;
            if (has("SN") || has("SG"))
                return Icon::Snow;
            if (has("DZ"))
                return Icon::Drizzle;
            if (has("RA") || has("SH") || has("UP"))
                return Icon::Rain;
            if (has("FG") || has("BR") || has("HZ") || has("FU"))
                return Icon::Fog;
        }
        if (cover == "FEW" || cover == "SCT")
            return day ? Icon::SunCloud : Icon::MoonCloud;
        if (cover == "BKN")
            return Icon::Cloud;
        if (cover == "OVC" || cover == "OVX")
            return Icon::Overcast;
        return day ? Icon::Sun : Icon::Moon; // CLR, SKC, CAVOK, NSC or unknown
    }

    Icon CanadaIcon(int code)
    {
        switch (code)
        {
        case 0:
        case 1:
            return Icon::Sun;
        case 30:
        case 31:
            return Icon::Moon;
        case 2:
        case 3:
        case 4:
        case 5:
        case 22:
            return Icon::SunCloud;
        case 32:
        case 33:
        case 34:
        case 35:
            return Icon::MoonCloud;
        case 10:
            return Icon::Overcast;
        case 6:
        case 11:
        case 12:
        case 13:
        case 36:
            return Icon::Rain;
        case 28:
            return Icon::Drizzle;
        case 14:
        case 26:
        case 27:
            return Icon::Ice;
        case 7:
        case 8:
        case 15:
        case 16:
        case 17:
        case 18:
        case 37:
        case 38:
            return Icon::Snow;
        case 9:
        case 19:
        case 39:
        case 46:
        case 47:
            return Icon::Thunder;
        case 23:
        case 24:
        case 44:
        case 45:
            return Icon::Fog;
        case 25:
        case 40:
        case 43:
            return Icon::Wind;
        default:
            return Icon::Cloud;
        }
    }
}
