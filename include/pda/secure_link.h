#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
namespace pda {
// Primitives of the platform (mbedTLS on the device, Windows CNG in the tests).
class Crypto {
public:
    virtual ~Crypto() = default;
    virtual void random(uint8_t *out, size_t size) = 0;
    virtual bool hmac(const uint8_t *key, size_t keySize, const uint8_t *data, size_t size, uint8_t out[32]) = 0;
    virtual bool derive(const std::string &password, const std::string &salt, unsigned rounds, uint8_t out[32]) = 0; // PBKDF2-HMAC-SHA256
    // AES-256-GCM with the 16-byte tag after the text.
    virtual bool seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *text, size_t size, uint8_t *out) = 0;
    virtual bool open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *data, size_t size, uint8_t *out) = 0;
};
std::string base64(const uint8_t *data, size_t size);
bool unbase64(const std::string &text, std::string &out);
// Pairing code: 12 letters and digits without 0/O and 1/I, shown as ABCD-EFGH-JKLM.
std::string makeLinkCode(Crypto &crypto);
std::string cleanLinkCode(const std::string &text);
bool deriveLinkKey(Crypto &crypto, const std::string &code, uint8_t key[32]);
// Encrypted lines over the UART service (docs/ECOSSISTEMA.md). The Bluetooth
// link itself is open, so nothing but the greeting is accepted in the clear.
class SecureLink {
public:
    enum class Result { Ignored, Reply, Message, Rejected };
    void begin(Crypto &crypto, const uint8_t key[32]);
    void reset(); // New connection.
    // One received line. Reply: send out as it is. Message: out is the JSON text.
    Result line(const std::string &line, std::string &out);
    std::string seal(const std::string &json); // Empty before the greeting.
    bool greeted() const { return greeted_; }
    bool authenticated() const { return authenticated_; }
private:
    Crypto *crypto_ = nullptr;
    uint8_t key_[32] = {}, session_[32] = {};
    bool greeted_ = false, authenticated_ = false;
    uint64_t sent_ = 0, highest_ = 0, window_ = 0;
};
}
