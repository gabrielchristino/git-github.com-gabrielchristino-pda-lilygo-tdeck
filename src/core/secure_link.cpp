#include "pda/secure_link.h"
#include "pda/json.h"
#include <cstring>
#include <vector>
namespace pda {
namespace {
const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
constexpr uint8_t fromPhone = 1, fromPda = 2;
void nonce(uint8_t out[12], uint8_t direction, uint64_t counter) {
    memset(out, 0, 12); out[0] = direction;
    for (int i = 0; i < 8; ++i) out[4 + i] = uint8_t(counter >> (56 - i * 8));
}
}
std::string base64(const uint8_t *data, size_t size) {
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out; out.reserve((size + 2) / 3 * 4);
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t v = uint32_t(data[i]) << 16 | (i + 1 < size ? uint32_t(data[i + 1]) << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
        out += digits[v >> 18]; out += digits[v >> 12 & 63];
        out += i + 1 < size ? digits[v >> 6 & 63] : '='; out += i + 2 < size ? digits[v & 63] : '=';
    }
    return out;
}
bool unbase64(const std::string &text, std::string &out) {
    out.clear(); if (text.size() % 4) return false;
    out.reserve(text.size() / 4 * 3);
    for (size_t i = 0; i < text.size(); i += 4) {
        uint32_t v = 0; int pad = 0;
        for (int j = 0; j < 4; ++j) {
            const char c = text[i + j];
            int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
            if (c == '=' && i + 4 == text.size() && j >= 2) { ++pad; d = 0; } else if (pad) return false;
            if (d < 0) return false;
            v = v << 6 | uint32_t(d);
        }
        out += char(v >> 16); if (pad < 2) out += char(v >> 8); if (pad < 1) out += char(v);
    }
    return true;
}
std::string makeLinkCode(Crypto &crypto) {
    uint8_t bytes[12]; crypto.random(bytes, sizeof(bytes)); std::string code;
    for (int i = 0; i < 12; ++i) { if (i && i % 4 == 0) code += '-'; code += alphabet[bytes[i] & 31]; }
    return code;
}
std::string cleanLinkCode(const std::string &text) {
    std::string code;
    for (char c : text) {
        if (c >= 'a' && c <= 'z') c = char(c - 32);
        if (c == ' ' || c == '-') continue;
        if (!c || !strchr(alphabet, c)) return "";
        code += c;
    }
    return code.size() == 12 ? code : "";
}
bool deriveLinkKey(Crypto &crypto, const std::string &code, uint8_t key[32]) {
    const std::string clean = cleanLinkCode(code);
    return !clean.empty() && crypto.derive(clean, "T-Deck PDA", 4096, key);
}
void SecureLink::begin(Crypto &crypto, const uint8_t key[32]) { crypto_ = &crypto; memcpy(key_, key, 32); reset(); }
void SecureLink::reset() { greeted_ = authenticated_ = false; sent_ = highest_ = window_ = 0; memset(session_, 0, sizeof(session_)); }
SecureLink::Result SecureLink::line(const std::string &line, std::string &out) {
    out.clear(); if (!crypto_) return Result::Ignored;
    const size_t start = line.find("GB("), end = line.rfind(')');
    if (start == std::string::npos || start > 1 || end == std::string::npos || end < start + 3) return Result::Ignored;
    json::Value m; if (!json::parse(line.substr(start + 3, end - start - 3), m)) return Result::Ignored;
    if (m.text("t") == "pda") {
        std::string phone; if (!unbase64(m.text("n"), phone) || phone.size() != 16) return Result::Ignored;
        reset();
        uint8_t mix[36]; memcpy(mix, "pda1", 4); crypto_->random(mix + 4, 16); memcpy(mix + 20, phone.data(), 16);
        if (!crypto_->hmac(key_, 32, mix, sizeof(mix), session_)) return Result::Ignored;
        greeted_ = true;
        out = json::Object().put("t", "pda-hi").put("v", 1).put("n", base64(mix + 4, 16)).str(); return Result::Reply;
    }
    if (m.text("t") != "x" || !greeted_) return Result::Ignored;
    const uint64_t counter = uint64_t(m.integer("c")); std::string data;
    if (!counter || !unbase64(m.text("d"), data) || data.size() < 17) return Result::Rejected;
    // Each number is accepted once; the phone's threads may swap close lines.
    if (counter <= highest_ && (highest_ - counter >= 64 || (window_ >> (highest_ - counter) & 1))) return Result::Rejected;
    uint8_t iv[12]; nonce(iv, fromPhone, counter);
    std::string text(data.size() - 16, '\0');
    if (!crypto_->open(session_, iv, reinterpret_cast<const uint8_t *>(data.data()), data.size(), reinterpret_cast<uint8_t *>(&text[0]))) return Result::Rejected;
    if (counter > highest_) { const uint64_t step = counter - highest_; window_ = step >= 64 ? 1 : window_ << step | 1; highest_ = counter; }
    else window_ |= uint64_t(1) << (highest_ - counter);
    authenticated_ = true; out.swap(text); return Result::Message;
}
std::string SecureLink::seal(const std::string &text) {
    if (!greeted_ || text.empty()) return "";
    uint8_t iv[12]; nonce(iv, fromPda, ++sent_);
    std::vector<uint8_t> data(text.size() + 16);
    if (!crypto_->seal(session_, iv, reinterpret_cast<const uint8_t *>(text.data()), text.size(), data.data())) return "";
    return json::Object().put("t", "x").put("c", int64_t(sent_)).put("d", base64(data.data(), data.size())).str();
}
}
