#include "Core/Common/Json.h"

#include <charconv>
#include <cstring>

namespace Json
{
    static const Value& NullValue()
    {
        static const Value s_V;
        return s_V;
    }

    const Value& Value::operator[](const char* key) const
    {
        if (Type != Type::Object)
            return NullValue();
        for (const auto& m : Obj)
            if (m.Key == key)
                return m.Value;
        return NullValue();
    }

    const Value& Value::operator[](size_t i) const
    {
        if (Type != Type::Array || i >= Arr.size())
            return NullValue();
        return Arr[i];
    }

    size_t Value::Size() const
    {
        if (Type == Type::Array)
            return Arr.size();
        if (Type == Type::Object)
            return Obj.size();
        return 0;
    }

    bool Value::Has(const char* key) const
    {
        if (Type != Type::Object)
            return false;
        for (const auto& m : Obj)
            if (m.Key == key)
                return true;
        return false;
    }

    double Value::Num(double def) const
    {
        if (Type == Type::Number)
            return N;
        if (Type == Type::String && !S.empty())
        {
            double v = 0;
            auto r = std::from_chars(S.data(), S.data() + S.size(), v);
            if (r.ec == std::errc())
                return v;
        }
        return def;
    }

    std::string Value::Str(const std::string& def) const
    {
        if (Type == Type::String)
            return S;
        if (Type == Type::Number)
        {
            char buf[64];
            auto r = std::to_chars(buf, buf + sizeof(buf), N);
            return std::string(buf, r.ptr);
        }
        return def;
    }

    bool Value::Boolean(bool def) const
    {
        if (Type == Type::Bool)
            return B;
        if (Type == Type::Number)
            return N != 0;
        return def;
    }

    struct Parser
    {
        const char* P;
        const char* End;
        const char* Begin;
        std::string Error;

        int Line(const char* at) const
        {
            int line = 1;
            for (const char* c = Begin; c < at && c < End; ++c)
                if (*c == '\n')
                    ++line;
            return line;
        }

        bool Fail(const char* msg)
        {
            if (Error.empty())
                Error = "line " + std::to_string(Line(P)) + ": " + msg;
            return false;
        }

        void SkipWs()
        {
            for (;;)
            {
                while (P < End && (*P == ' ' || *P == '\t' || *P == '\r' || *P == '\n'))
                    ++P;
                if (P + 1 < End && P[0] == '/' && P[1] == '/')
                {
                    while (P < End && *P != '\n')
                        ++P;
                    continue;
                }
                if (P + 1 < End && P[0] == '/' && P[1] == '*')
                {
                    P += 2;
                    while (P + 1 < End && !(P[0] == '*' && P[1] == '/'))
                        ++P;
                    P = (P + 1 < End) ? P + 2 : End;
                    continue;
                }
                break;
            }
        }

        static void AppendUtf8(std::string& out, unsigned cp)
        {
            if (cp < 0x80)
            {
                out += (char)cp;
            }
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
        }

        bool Hex4(unsigned& v)
        {
            if (End - P < 4)
                return Fail("bad \\u escape");
            v = 0;
            for (int i = 0; i < 4; ++i)
            {
                char c = *P++;
                v <<= 4;
                if (c >= '0' && c <= '9')
                    v |= c - '0';
                else if (c >= 'a' && c <= 'f')
                    v |= c - 'a' + 10;
                else if (c >= 'A' && c <= 'F')
                    v |= c - 'A' + 10;
                else
                    return Fail("bad \\u escape");
            }
            return true;
        }

        bool ParseString(std::string& out)
        {
            ++P; // opening quote
            out.clear();
            while (P < End)
            {
                char c = *P++;
                if (c == '"')
                    return true;
                if (c != '\\')
                {
                    out += c;
                    continue;
                }
                if (P >= End)
                    break;
                char e = *P++;
                switch (e)
                {
                    case '"':
                        out += '"';
                        break;
                    case '\\':
                        out += '\\';
                        break;
                    case '/':
                        out += '/';
                        break;
                    case 'b':
                        out += '\b';
                        break;
                    case 'f':
                        out += '\f';
                        break;
                    case 'n':
                        out += '\n';
                        break;
                    case 'r':
                        out += '\r';
                        break;
                    case 't':
                        out += '\t';
                        break;
                    case 'u':
                    {
                        unsigned cp;
                        if (!Hex4(cp))
                            return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF && End - P >= 6 && P[0] == '\\' && P[1] == 'u')
                        {
                            P += 2;
                            unsigned lo;
                            if (!Hex4(lo))
                                return false;
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        }
                        AppendUtf8(out, cp);
                        break;
                    }
                    default:
                        return Fail("bad escape in string");
                }
            }
            return Fail("unterminated string");
        }

        bool ParseValue(Value& v, int depth)
        {
            if (depth > 200)
                return Fail("nesting too deep");
            SkipWs();
            if (P >= End)
                return Fail("unexpected end of file");
            char c = *P;
            if (c == '{')
            {
                v.Type = Type::Object;
                ++P;
                for (;;)
                {
                    SkipWs();
                    if (P < End && *P == '}')
                    {
                        ++P;
                        return true;
                    }
                    if (P >= End || *P != '"')
                        return Fail("expected \"key\"");
                    Member m;
                    if (!ParseString(m.Key))
                        return false;
                    SkipWs();
                    if (P >= End || *P != ':')
                        return Fail("expected ':'");
                    ++P;
                    if (!ParseValue(m.Value, depth + 1))
                        return false;
                    v.Obj.push_back(std::move(m));
                    SkipWs();
                    if (P < End && *P == ',')
                    {
                        ++P;
                        continue;
                    }
                    if (P < End && *P == '}')
                    {
                        ++P;
                        return true;
                    }
                    return Fail("expected ',' or '}'");
                }
            }
            if (c == '[')
            {
                v.Type = Type::Array;
                ++P;
                for (;;)
                {
                    SkipWs();
                    if (P < End && *P == ']')
                    {
                        ++P;
                        return true;
                    }
                    Value item;
                    if (!ParseValue(item, depth + 1))
                        return false;
                    v.Arr.push_back(std::move(item));
                    SkipWs();
                    if (P < End && *P == ',')
                    {
                        ++P;
                        continue;
                    }
                    if (P < End && *P == ']')
                    {
                        ++P;
                        return true;
                    }
                    return Fail("expected ',' or ']'");
                }
            }
            if (c == '"')
            {
                v.Type = Type::String;
                return ParseString(v.S);
            }
            if (End - P >= 4 && strncmp(P, "true", 4) == 0)
            {
                v.Type = Type::Bool;
                v.B = true;
                P += 4;
                return true;
            }
            if (End - P >= 5 && strncmp(P, "false", 5) == 0)
            {
                v.Type = Type::Bool;
                v.B = false;
                P += 5;
                return true;
            }
            if (End - P >= 4 && strncmp(P, "null", 4) == 0)
            {
                v.Type = Type::Null;
                P += 4;
                return true;
            }
            if (c == '-' || c == '+' || (c >= '0' && c <= '9'))
            {
                const char* start = (c == '+') ? P + 1 : P;
                double d = 0;
                auto r = std::from_chars(start, End, d);
                if (r.ec != std::errc())
                    return Fail("bad number");
                v.Type = Type::Number;
                v.N = d;
                P = r.ptr;
                return true;
            }
            return Fail("unexpected character");
        }
    };

    bool Parse(const std::string& text, Value& out, std::string* err)
    {
        Parser ps;
        ps.Begin = text.data();
        ps.P = text.data();
        ps.End = text.data() + text.size();
        // Skip a UTF-8 BOM (Notepad likes to add one).
        if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
            (unsigned char)text[2] == 0xBF)
            ps.P += 3;
        out = Value();
        bool ok = ps.ParseValue(out, 0);
        if (ok)
        {
            ps.SkipWs();
            if (ps.P != ps.End)
                ok = ps.Fail("extra text after the end");
        }
        if (!ok && err)
            *err = ps.Error;
        return ok;
    }
} // namespace Json
