#include "pda/json.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
namespace pda { namespace json {
namespace {
const Value none;
constexpr int maxDepth = 8;
struct Parser {
    const std::string &s;
    size_t pos = 0;
    explicit Parser(const std::string &text) : s(text) {}
    void space() { while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) ++pos; }
    bool take(char c) { space(); if (pos < s.size() && s[pos] == c) { ++pos; return true; } return false; }
    bool word(const char *w) { const size_t n = strlen(w); if (s.compare(pos, n, w)) return false; pos += n; return true; }
    bool hex(uint32_t &out) {
        if (pos + 4 > s.size()) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s[pos++];
            const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (v < 0) return false;
            out = out << 4 | uint32_t(v);
        }
        return true;
    }
    static void utf8(std::string &out, uint32_t c) {
        if (!c) return; // The storage keeps text without NUL.
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
        else { out += char(0xF0 | c >> 18); out += char(0x80 | (c >> 12 & 63)); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    }
    bool text(std::string &out) {
        if (!take('"')) return false;
        while (pos < s.size()) {
            const char c = s[pos++];
            if (c == '"') return true;
            if (c != '\\') { if (c) out += c; continue; }
            if (pos >= s.size()) return false;
            const char e = s[pos++];
            switch (e) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': break; // Text uses \n alone.
            case 'b': case 'f': break;
            case 'u': {
                uint32_t code; if (!hex(code)) return false;
                if (code >= 0xD800 && code < 0xDC00 && s.compare(pos, 2, "\\u") == 0) {
                    pos += 2; uint32_t low; if (!hex(low)) return false;
                    if (low >= 0xDC00 && low < 0xE000) code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                    else code = 0xFFFD;
                } else if (code >= 0xD800 && code < 0xE000) code = 0xFFFD;
                utf8(out, code); break;
            }
            case '"': case '\\': case '/': out += e; break;
            default: return false;
            }
        }
        return false;
    }
    bool value(Value &v, int depth) {
        space(); if (pos >= s.size() || depth > maxDepth) return false;
        const char c = s[pos];
        if (c == '"') { v.type = Value::Type::Text; return text(v.string); }
        if (c == '{') {
            ++pos; v.type = Value::Type::Object; if (take('}')) return true;
            do {
                std::string name; space(); if (!text(name) || !take(':')) return false;
                Value item; if (!value(item, depth + 1)) return false;
                v.names.push_back(std::move(name)); v.items.push_back(std::move(item));
            } while (take(','));
            return take('}');
        }
        if (c == '[') {
            ++pos; v.type = Value::Type::Array; if (take(']')) return true;
            do { Value item; if (!value(item, depth + 1)) return false; v.items.push_back(std::move(item)); } while (take(','));
            return take(']');
        }
        if (c == 't') { v.type = Value::Type::Bool; v.boolean = true; return word("true"); }
        if (c == 'f') { v.type = Value::Type::Bool; return word("false"); }
        if (c == 'n') return word("null");
        if (c != '-' && (c < '0' || c > '9')) return false;
        const char *start = s.c_str() + pos; char *end = nullptr;
        v.type = Value::Type::Number; v.number = strtod(start, &end);
        if (end == start || !std::isfinite(v.number)) return false;
        pos += size_t(end - start); return true;
    }
};
}
const Value &Value::operator[](const char *name) const {
    for (size_t i = 0; i < names.size() && i < items.size(); ++i) if (names[i] == name) return items[i];
    return none;
}
const Value &Value::at(size_t index) const { return index < items.size() ? items[index] : none; }
int64_t Value::integer(int64_t fallback) const {
    if (type == Type::Bool) return boolean;
    return type == Type::Number && std::fabs(number) <= 9007199254740992.0 ? int64_t(number) : fallback;
}
bool Value::flag(const char *name) const { return (*this)[name].integer() != 0; }
bool parse(const std::string &text, Value &value) {
    value = Value(); Parser p(text);
    if (!p.value(value, 0)) { value = Value(); return false; }
    p.space(); return p.pos == text.size();
}
std::string quote(const std::string &text) {
    static const char digits[] = "0123456789abcdef";
    std::string out = "\"";
    for (const char c : text) {
        const uint8_t u = uint8_t(c);
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c == '\n') out += "\\n";
        else if (u < 32 || u == 127) { out += "\\u00"; out += digits[u >> 4]; out += digits[u & 15]; }
        else out += c;
    }
    return out + '"';
}
Object &Object::raw(const char *name, const std::string &value) {
    if (text_.size() > 1) text_ += ',';
    text_ += '"'; text_ += name; text_ += "\":"; text_ += value; return *this;
}
} }
