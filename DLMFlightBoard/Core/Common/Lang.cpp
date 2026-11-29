#include "Core/Common/Lang.h"

#include "Core/Common/Common.h"

namespace {
Lang::Language g_lang = Lang::Language::En;  // main thread only: the tracker and the scene run there
}

namespace Lang {

Language Current() { return g_lang; }
void Set(Language l) { g_lang = l; }

const wchar_t* Day(int wday) {
    static const wchar_t* en[] = {L"SUNDAY", L"MONDAY", L"TUESDAY", L"WEDNESDAY", L"THURSDAY", L"FRIDAY", L"SATURDAY"};
    static const wchar_t* fr[] = {L"DIMANCHE", L"LUNDI", L"MARDI", L"MERCREDI", L"JEUDI", L"VENDREDI", L"SAMEDI"};
    wday = ((wday % 7) + 7) % 7;
    return Fr() ? fr[wday] : en[wday];
}

const wchar_t* DayShort(int wday) {
    static const wchar_t* en[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    static const wchar_t* fr[] = {L"dim.", L"lun.", L"mar.", L"mer.", L"jeu.", L"ven.", L"sam."};
    wday = ((wday % 7) + 7) % 7;
    return Fr() ? fr[wday] : en[wday];
}

const wchar_t* Month(int m) {
    static const wchar_t* en[] = {L"JANUARY", L"FEBRUARY", L"MARCH",     L"APRIL",   L"MAY",      L"JUNE",
                                  L"JULY",    L"AUGUST",   L"SEPTEMBER", L"OCTOBER", L"NOVEMBER", L"DECEMBER"};
    static const wchar_t* fr[] = {L"JANVIER", L"FÉVRIER", L"MARS",      L"AVRIL",   L"MAI",      L"JUIN",
                                  L"JUILLET", L"AOÛT",    L"SEPTEMBRE", L"OCTOBRE", L"NOVEMBRE", L"DÉCEMBRE"};
    m = ((m % 12) + 12) % 12;
    return Fr() ? fr[m] : en[m];
}

const wchar_t* Compass8(int i) {
    static const wchar_t* en[] = {L"N", L"NE", L"E", L"SE", L"S", L"SW", L"W", L"NW"};
    static const wchar_t* fr[] = {L"N", L"NE", L"E", L"SE", L"S", L"SO", L"O", L"NO"};
    i &= 7;
    return Fr() ? fr[i] : en[i];
}

std::wstring Upper(std::wstring s) {
    if (!s.empty()) CharUpperBuffW(s.data(), (DWORD)s.size());  // handles É, Û, ...
    return s;
}

std::wstring Lower(std::wstring s) {
    if (!s.empty()) CharLowerBuffW(s.data(), (DWORD)s.size());
    return s;
}

std::wstring SentenceCase(const std::wstring& upper) {
    std::wstring s = upper;
    if (s.empty()) return s;
    CharLowerBuffW(s.data(), (DWORD)s.size());
    for (auto& c : s)
        if (IsCharAlphaW(c)) {
            CharUpperBuffW(&c, 1);
            break;
        }
    return s;
}

}  // namespace Lang
