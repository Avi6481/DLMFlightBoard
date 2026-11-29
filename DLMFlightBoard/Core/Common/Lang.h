#pragma once
// Board language. Text is picked where it is built: T(L"ON TIME", L"À L'HEURE").
// The tracker builds the view model once per language; the scene draws one of them and
// cross-fades the whole screen when it switches (see Scene::Render).
#include <string>

namespace Lang
{
    enum class Language
    {
        En = 0,
        Fr = 1
    };

    Language Current();
    void Set(Language l);
    inline bool Fr()
    {
        return Current() == Language::Fr;
    }

    // Builds something in one language, then puts the previous one back.
    class Scope
    {
    public:
        explicit Scope(Language l) : m_Prev(Current())
        {
            Set(l);
        }
        ~Scope()
        {
            Set(m_Prev);
        }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        Language m_Prev;
    };

    const wchar_t* Day(int wday);       // MONDAY / LUNDI (0 = Sunday)
    const wchar_t* DayShort(int wday);  // Mon / lun.
    const wchar_t* Month(int month0);   // NOVEMBER / NOVEMBRE (0 = January)
    const wchar_t* Compass8(int i);     // N NE E SE S SW W NW / N NE E SE S SO O NO
    std::wstring Upper(std::wstring s); // locale-aware: "météo" -> "MÉTÉO"
    std::wstring Lower(std::wstring s);
    // "NEIGE FAIBLE" -> "Neige faible" (French reads in sentence case, English board text in title case).
    std::wstring SentenceCase(const std::wstring& upper);
    inline const wchar_t* T(const wchar_t* en, const wchar_t* fr)
    {
        return Fr() ? fr : en;
    }
} // namespace Lang
