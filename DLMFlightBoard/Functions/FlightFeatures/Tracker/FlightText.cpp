#include "Common.hpp"
#include "FlightText.h"

namespace Features::Flights
{
    std::wstring FormatAltitude(double ft)
    {
        wchar_t buf[32];
        if (ft >= 18000)
        {
            swprintf_s(buf, L"FL%03d", (int)std::lround(ft / 100.0));
        }
        else
        {
            int r = (int)std::lround(ft / 100.0) * 100;
            if (r >= 1000)
                swprintf_s(buf, Lang::T(L"%d,%03d FT", L"%d %03d PI"), r / 1000, r % 1000);
            else
                swprintf_s(buf, Lang::T(L"%d FT", L"%d PI"), r);
        }
        return buf;
    }

    std::wstring FormatIdent(const std::string& ident)
    {
        std::string s = Trim(ident);
        size_t i = 0;
        while (i < s.size() && !isdigit((unsigned char)s[i]))
            ++i;
        if (i == 0 || i == s.size())
            return Widen(s);
        return Widen(s.substr(0, i) + " " + s.substr(i));
    }

    std::wstring AircraftName(const std::string& t)
    {
        static const std::pair<const char*, const wchar_t*> s_Names[] = {
            {"DH8A", L"Dash 8-100"},
            {"DH8B", L"Dash 8-200"},
            {"DH8C", L"Dash 8-300"},
            {"DH8D", L"Dash 8-400"},
            {"B190", L"Beech 1900"},
            {"BE20", L"King Air 200"},
            {"B350", L"King Air 350"},
            {"BE9L", L"King Air 90"},
            {"SW4", L"Metro"},
            {"PC12", L"Pilatus PC-12"},
            {"AT72", L"ATR 72"},
            {"AT43", L"ATR 42"},
            {"SF34", L"Saab 340"},
            {"CRJ2", L"CRJ-200"},
            {"DHC6", L"Twin Otter"},
            {"B737", L"Boeing 737"},
        };
        for (const auto& n : s_Names)
            if (t == n.first)
                return n.second;
        return Widen(t);
    }

    std::wstring TitleCase(const std::wstring& s)
    {
        std::wstring out = s;
        bool start = true;
        for (auto& c : out)
        {
            if (iswalpha(c))
            {
                c = start ? towupper(c) : towlower(c);
                start = false;
            }
            else
            {
                start = (c == L' ' || c == L'-' || c == L'/' || c == L'.');
            }
        }
        return out;
    }
}
