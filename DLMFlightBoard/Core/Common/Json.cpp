#include "Core/Common/Json.h"

#include <charconv>
#include <cstring>

namespace json {

static const Value& NullValue() {
    static const Value v;
    return v;
}

const Value& Value::operator[](const char* key) const {
    if (type != Type::Object) return NullValue();
    for (const auto& m : obj)
        if (m.key == key) return m.value;
    return NullValue();
}

const Value& Value::operator[](size_t i) const {
    if (type != Type::Array || i >= arr.size()) return NullValue();
    return arr[i];
}

size_t Value::size() const {
    if (type == Type::Array) return arr.size();
    if (type == Type::Object) return obj.size();
    return 0;
}

bool Value::has(const char* key) const {
    if (type != Type::Object) return false;
    for (const auto& m : obj)
        if (m.key == key) return true;
    return false;
}

double Value::num(double def) const {
    if (type == Type::Number) return n;
    if (type == Type::String && !s.empty()) {
        double v = 0;
        auto r = std::from_chars(s.data(), s.data() + s.size(), v);
        if (r.ec == std::errc()) return v;
    }
    return def;
}

std::string Value::str(const std::string& def) const {
    if (type == Type::String) return s;
    if (type == Type::Number) {
        char buf[64];
        auto r = std::to_chars(buf, buf + sizeof(buf), n);
        return std::string(buf, r.ptr);
    }
    return def;
}

bool Value::boolean(bool def) const {
    if (type == Type::Bool) return b;
    if (type == Type::Number) return n != 0;
    return def;
}

namespace {

struct Parser {
    const char* p;
    const char* end;
    const char* begin;
    std::string error;

    int Line(const char* at) const {
        int line = 1;
        for (const char* c = begin; c < at && c < end; ++c)
            if (*c == '\n') ++line;
        return line;
    }

    bool Fail(const char* msg) {
        if (error.empty()) error = "line " + std::to_string(Line(p)) + ": " + msg;
        return false;
    }

    void SkipWs() {
        for (;;) {
            while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
            if (p + 1 < end && p[0] == '/' && p[1] == '/') {
                while (p < end && *p != '\n') ++p;
                continue;
            }
            if (p + 1 < end && p[0] == '/' && p[1] == '*') {
                p += 2;
                while (p + 1 < end && !(p[0] == '*' && p[1] == '/')) ++p;
                p = (p + 1 < end) ? p + 2 : end;
                continue;
            }
            break;
        }
    }

    static void AppendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out += (char)cp;
        } else if (cp < 0x800) {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        } else {
            out += (char)(0xF0 | (cp >> 18));
            out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }

    bool Hex4(unsigned& v) {
        if (end - p < 4) return Fail("bad \\u escape");
        v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = *p++;
            v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0';
            else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
            else return Fail("bad \\u escape");
        }
        return true;
    }

    bool ParseString(std::string& out) {
        ++p;  // opening quote
        out.clear();
        while (p < end) {
            char c = *p++;
            if (c == '"') return true;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (p >= end) break;
            char e = *p++;
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp;
                    if (!Hex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                        p += 2;
                        unsigned lo;
                        if (!Hex4(lo)) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default: return Fail("bad escape in string");
            }
        }
        return Fail("unterminated string");
    }

    bool ParseValue(Value& v, int depth) {
        if (depth > 200) return Fail("nesting too deep");
        SkipWs();
        if (p >= end) return Fail("unexpected end of file");
        char c = *p;
        if (c == '{') {
            v.type = Type::Object;
            ++p;
            for (;;) {
                SkipWs();
                if (p < end && *p == '}') { ++p; return true; }
                if (p >= end || *p != '"') return Fail("expected \"key\"");
                Member m;
                if (!ParseString(m.key)) return false;
                SkipWs();
                if (p >= end || *p != ':') return Fail("expected ':'");
                ++p;
                if (!ParseValue(m.value, depth + 1)) return false;
                v.obj.push_back(std::move(m));
                SkipWs();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == '}') { ++p; return true; }
                return Fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            v.type = Type::Array;
            ++p;
            for (;;) {
                SkipWs();
                if (p < end && *p == ']') { ++p; return true; }
                Value item;
                if (!ParseValue(item, depth + 1)) return false;
                v.arr.push_back(std::move(item));
                SkipWs();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == ']') { ++p; return true; }
                return Fail("expected ',' or ']'");
            }
        }
        if (c == '"') {
            v.type = Type::String;
            return ParseString(v.s);
        }
        if (end - p >= 4 && strncmp(p, "true", 4) == 0) { v.type = Type::Bool; v.b = true; p += 4; return true; }
        if (end - p >= 5 && strncmp(p, "false", 5) == 0) { v.type = Type::Bool; v.b = false; p += 5; return true; }
        if (end - p >= 4 && strncmp(p, "null", 4) == 0) { v.type = Type::Null; p += 4; return true; }
        if (c == '-' || c == '+' || (c >= '0' && c <= '9')) {
            const char* start = (c == '+') ? p + 1 : p;
            double d = 0;
            auto r = std::from_chars(start, end, d);
            if (r.ec != std::errc()) return Fail("bad number");
            v.type = Type::Number;
            v.n = d;
            p = r.ptr;
            return true;
        }
        return Fail("unexpected character");
    }
};

}  // namespace

bool Parse(const std::string& text, Value& out, std::string* err) {
    Parser ps;
    ps.begin = text.data();
    ps.p = text.data();
    ps.end = text.data() + text.size();
    // Skip a UTF-8 BOM (Notepad likes to add one).
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF)
        ps.p += 3;
    out = Value();
    bool ok = ps.ParseValue(out, 0);
    if (ok) {
        ps.SkipWs();
        if (ps.p != ps.end) ok = ps.Fail("extra text after the end");
    }
    if (!ok && err) *err = ps.error;
    return ok;
}

}  // namespace json
