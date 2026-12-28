#pragma once
#include <stdint.h>
#include <string>
#include <utility>
#include <vector>
namespace pda { namespace json {
// Small JSON reader for the messages of the phone link. Missing members read
// as an empty value, so callers never test for presence before reading.
class Value {
public:
    enum class Type : uint8_t { Null, Bool, Number, Text, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<Value> items;
    std::vector<std::string> names; // Members of an object, parallel to items.
    const Value &operator[](const char *name) const;
    const Value &at(size_t index) const;
    size_t size() const { return items.size(); }
    bool has(const char *name) const { return (*this)[name].type != Type::Null; }
    std::string text(const char *name) const { return (*this)[name].string; }
    int64_t integer(int64_t fallback = 0) const;
    int64_t integer(const char *name, int64_t fallback = 0) const { return (*this)[name].integer(fallback); }
    bool flag(const char *name) const; // true or a number other than zero.
};
bool parse(const std::string &text, Value &value);
std::string quote(const std::string &text);
// {"name":value,...} in the order of the calls.
class Object {
public:
    Object &put(const char *name, const std::string &value) { return raw(name, quote(value)); }
    Object &put(const char *name, const char *value) { return raw(name, quote(value)); }
    Object &put(const char *name, int64_t value) { return raw(name, std::to_string((long long)value)); }
    Object &put(const char *name, uint32_t value) { return put(name, int64_t(value)); }
    Object &put(const char *name, int value) { return put(name, int64_t(value)); }
    Object &put(const char *name, bool value) { return raw(name, value ? "true" : "false"); }
    Object &raw(const char *name, const std::string &value);
    std::string str() const { return text_ + "}"; }
private:
    std::string text_ = "{";
};
} }
