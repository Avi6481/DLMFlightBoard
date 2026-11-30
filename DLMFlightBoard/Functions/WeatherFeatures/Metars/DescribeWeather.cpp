#include "Common.hpp"
#include "Metars.h"

namespace Features::Weather
{
    std::wstring DescribeWeather(const std::string& wx, const std::string& cover, bool fr)
    {
        // Use the first (most significant) group of the METAR weather string.
        std::string g = wx.substr(0, wx.find(' '));
        if (!g.empty())
        {
            int intensity = 0; // -1 light, +1 heavy
            if (g[0] == '-')
            {
                intensity = -1;
                g = g.substr(1);
            }
            else if (g[0] == '+')
            {
                intensity = 1;
                g = g.substr(1);
            }
            if (g.rfind("VC", 0) == 0)
                g = g.substr(2);
            // French adjectives follow the noun and agree with it: f = feminine, p = plural.
            struct
            {
                const char* Code;
                const wchar_t* En;
                const wchar_t* Fr;
                const char* Agree;
            } table[] = {
                {"TSRA", L"THUNDERSTORM", L"ORAGE", "m"},
                {"TS", L"THUNDERSTORM", L"ORAGE", "m"},
                {"FZRA", L"FREEZING RAIN", L"PLUIE VERGLAÇANTE", "f"},
                {"FZDZ", L"FREEZING DRIZZLE", L"BRUINE VERGLAÇANTE", "f"},
                {"FZFG", L"FREEZING FOG", L"BROUILLARD GIVRANT", "m"},
                {"BLSN", L"BLOWING SNOW", L"POUDRERIE", "f"},
                {"DRSN", L"DRIFTING SNOW", L"POUDRERIE BASSE", "f"},
                {"SHSN", L"SNOW SHOWERS", L"AVERSES DE NEIGE", "fp"},
                {"SHRA", L"SHOWERS", L"AVERSES", "fp"},
                {"RASN", L"RAIN AND SNOW", L"PLUIE ET NEIGE", "f"},
                {"SNRA", L"SNOW AND RAIN", L"NEIGE ET PLUIE", "f"},
                {"SN", L"SNOW", L"NEIGE", "f"},
                {"RA", L"RAIN", L"PLUIE", "f"},
                {"DZ", L"DRIZZLE", L"BRUINE", "f"},
                {"PL", L"ICE PELLETS", L"GRÉSIL", "m"},
                {"GR", L"HAIL", L"GRÊLE", "f"},
                {"GS", L"SMALL HAIL", L"PETITE GRÊLE", "f"},
                {"SG", L"SNOW GRAINS", L"NEIGE EN GRAINS", "f"},
                {"IC", L"ICE CRYSTALS", L"CRISTAUX DE GLACE", "mp"},
                {"UP", L"PRECIPITATION", L"PRÉCIPITATIONS", "fp"},
                {"FG", L"FOG", L"BROUILLARD", "m"},
                {"BR", L"MIST", L"BRUME", "f"},
                {"HZ", L"HAZE", L"BRUME SÈCHE", "f"},
                {"FU", L"SMOKE", L"FUMÉE", "f"},
                {"SH", L"SHOWERS", L"AVERSES", "fp"},
            };
            for (const auto& t : table)
                if (g.rfind(t.Code, 0) == 0)
                {
                    // "LIGHT MIST" reads oddly; intensity only applies to precipitation.
                    bool precip = g != "BR" && g != "FG" && g != "HZ" && g != "FU" && g.rfind("FZFG", 0) != 0;
                    if (!precip)
                        intensity = 0;
                    if (!fr)
                        return std::wstring(intensity < 0 ? L"LIGHT " : intensity > 0 ? L"HEAVY "
                                                                                      : L"") +
                               t.En;
                    std::string a = t.Agree;
                    bool f = a[0] == 'f', p = a.size() > 1;
                    std::wstring adj = intensity < 0   ? (p ? L" FAIBLES" : L" FAIBLE")
                                       : intensity > 0 ? (f ? (p ? L" FORTES" : L" FORTE") : (p ? L" FORTS" : L" FORT"))
                                                       : L"";
                    return t.Fr + adj;
                }
        }
        if (cover == "CLR" || cover == "SKC" || cover == "CAVOK" || cover == "NSC")
            return fr ? L"DÉGAGÉ" : L"CLEAR";
        if (cover == "FEW")
            return fr ? L"PEU NUAGEUX" : L"MOSTLY CLEAR";
        if (cover == "SCT")
            return fr ? L"PARTIELLEMENT NUAGEUX" : L"PARTLY CLOUDY";
        if (cover == "BKN")
            return fr ? L"GÉNÉRALEMENT NUAGEUX" : L"MOSTLY CLOUDY";
        if (cover == "OVC")
            return fr ? L"COUVERT" : L"OVERCAST";
        if (cover == "OVX")
            return fr ? L"CIEL OBSCURCI" : L"OBSCURED";
        return L"";
    }
}
