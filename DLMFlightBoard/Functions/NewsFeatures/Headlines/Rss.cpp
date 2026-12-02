#include "Common.hpp"
#include "Headlines.h"

namespace Features::News
{
    static std::string DecodeEntities(const std::string& s)
    {
        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] != '&')
            {
                out += s[i];
                continue;
            }
            size_t semi = s.find(';', i);
            if (semi == std::string::npos || semi - i > 10)
            {
                out += s[i];
                continue;
            }
            std::string ent = s.substr(i + 1, semi - i - 1);
            unsigned long cp = 0;
            if (ent == "amp")
                cp = '&';
            else if (ent == "lt")
                cp = '<';
            else if (ent == "gt")
                cp = '>';
            else if (ent == "quot")
                cp = '"';
            else if (ent == "apos")
                cp = '\'';
            else if (ent == "nbsp")
                cp = 0xA0;
            else if (!ent.empty() && ent[0] == '#')
                cp = strtoul(ent.c_str() + (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X') ? 2 : 1), nullptr,
                             ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X') ? 16 : 10);
            if (!cp)
            {
                out += s[i];
                continue;
            }
            // UTF-8 encode the code point
            if (cp < 0x80)
                out += (char)cp;
            else if (cp < 0x800)
            {
                out += (char)(0xC0 | (cp >> 6));
                out += (char)(0x80 | (cp & 0x3F));
            }
            else if (cp < 0x10000)
            {
                out += (char)(0xE0 | (cp >> 12));
                out += (char)(0x80 | ((cp >> 6) & 0x3F));
                out += (char)(0x80 | (cp & 0x3F));
            }
            else
            {
                out += (char)(0xF0 | (cp >> 18));
                out += (char)(0x80 | ((cp >> 12) & 0x3F));
                out += (char)(0x80 | ((cp >> 6) & 0x3F));
                out += (char)(0x80 | (cp & 0x3F));
            }
            i = semi;
        }
        return out;
    }

    // The text inside <tag>...</tag> of one item: CDATA unwrapped, entities decoded, any HTML
    // (CBC puts an <img> in its descriptions) dropped, whitespace collapsed.
    static std::string TagText(const std::string& xml, size_t from, size_t to, const char* tag)
    {
        const std::string open = std::string("<") + tag;
        const std::string close = std::string("</") + tag + ">";
        size_t t0 = xml.find(open, from);
        if (t0 == std::string::npos || t0 >= to)
            return "";
        t0 = xml.find('>', t0);
        const size_t t1 = xml.find(close, t0);
        if (t0 == std::string::npos || t1 == std::string::npos || t1 > to)
            return "";

        std::string text = xml.substr(t0 + 1, t1 - t0 - 1);
        const size_t c0 = text.find("<![CDATA[");
        if (c0 != std::string::npos)
        {
            const size_t c1 = text.find("]]>", c0);
            text = text.substr(c0 + 9, (c1 == std::string::npos ? text.size() : c1) - c0 - 9);
        }
        text = DecodeEntities(text);

        std::string clean;
        bool inTag = false;
        for (char c : text)
        {
            if (c == '<')
                inTag = true;
            if (inTag)
            {
                inTag = c != '>';
                continue;
            }
            if (c == '\n' || c == '\r' || c == '\t')
                c = ' ';
            if (c == ' ' && (clean.empty() || clean.back() == ' '))
                continue;
            clean += c;
        }
        // HTML inside CDATA carries its own entities ("&#x27;"), decoded once tags are gone.
        return Trim(DecodeEntities(clean));
    }

    std::vector<RssItem> RssItems(const std::string& xml, size_t max)
    {
        std::vector<RssItem> out;
        size_t pos = 0;
        while (out.size() < max)
        {
            const size_t item = xml.find("<item", pos);
            if (item == std::string::npos)
                break;
            const size_t end = xml.find("</item>", item);
            if (end == std::string::npos)
                break;

            const std::string title = TagText(xml, item, end, "title");
            if (!title.empty())
                out.push_back({Widen(title), Widen(TagText(xml, item, end, "description"))});
            pos = end + 7;
        }
        return out;
    }
}
