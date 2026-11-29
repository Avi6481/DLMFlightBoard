#pragma once
// Small, lenient JSON reader: accepts // and /* */ comments and trailing commas so the
// config files stay friendly to hand-edit.
#include <string>
#include <vector>

namespace json {

enum class Type { Null, Bool, Number, String, Array, Object };

struct Member;

class Value {
public:
    Type type = Type::Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Value> arr;
    std::vector<Member> obj;

    bool isNull() const { return type == Type::Null; }
    bool isNumber() const { return type == Type::Number; }
    bool isString() const { return type == Type::String; }
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }

    const Value& operator[](const char* key) const;
    const Value& operator[](size_t i) const;
    size_t size() const;
    bool has(const char* key) const;

    double num(double def = 0) const;
    std::string str(const std::string& def = std::string()) const;
    bool boolean(bool def = false) const;
};

struct Member {
    std::string key;
    Value value;
};

// Returns false and fills *err ("line N: message") on malformed input.
bool Parse(const std::string& text, Value& out, std::string* err = nullptr);

}  // namespace json
