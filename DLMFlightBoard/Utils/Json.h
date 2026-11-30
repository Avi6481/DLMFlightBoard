#pragma once
// Small, lenient JSON reader: accepts // and /* */ comments and trailing commas so the
// config files stay friendly to hand-edit.
#include <string>
#include <vector>

namespace Json
{
    enum class Type
    {
        Null,
        Bool,
        Number,
        String,
        Array,
        Object
    };

    struct Member;

    class Value
    {
    public:
        Type Type = Type::Null;
        bool B = false;
        double N = 0;
        std::string S;
        std::vector<Value> Arr;
        std::vector<Member> Obj;

        bool IsNull() const
        {
            return Type == Type::Null;
        }
        bool IsNumber() const
        {
            return Type == Type::Number;
        }
        bool IsString() const
        {
            return Type == Type::String;
        }
        bool IsArray() const
        {
            return Type == Type::Array;
        }
        bool IsObject() const
        {
            return Type == Type::Object;
        }

        const Value& operator[](const char* key) const;
        const Value& operator[](size_t i) const;
        size_t Size() const;
        bool Has(const char* key) const;

        double Num(double def = 0) const;
        std::string Str(const std::string& def = std::string()) const;
        bool Boolean(bool def = false) const;
    };

    struct Member
    {
        std::string Key;
        Value Value;
    };

    // Returns false and fills *err ("line N: message") on malformed input.
    bool Parse(const std::string& text, Value& out, std::string* err = nullptr);
} // namespace Json
