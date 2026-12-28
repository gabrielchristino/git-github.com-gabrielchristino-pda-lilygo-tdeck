#include "phone.h"
#include "bluetooth.h"
#include "pda/secure_link.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_random.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>
namespace pda { namespace hal {
namespace {
class DeviceCrypto : public Crypto {
public:
    void random(uint8_t *out, size_t size) override { esp_fill_random(out, size); }
    bool hmac(const uint8_t *key, size_t keySize, const uint8_t *data, size_t size, uint8_t out[32]) override {
        return !mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, keySize, data, size, out);
    }
    bool derive(const std::string &password, const std::string &salt, unsigned rounds, uint8_t out[32]) override {
        mbedtls_md_context_t md; mbedtls_md_init(&md);
        const bool ok = !mbedtls_md_setup(&md, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1) &&
            !mbedtls_pkcs5_pbkdf2_hmac(&md, bytes(password), password.size(), bytes(salt), salt.size(), rounds, 32, out);
        mbedtls_md_free(&md); return ok;
    }
    bool seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *text, size_t size, uint8_t *out) override {
        mbedtls_gcm_context gcm; mbedtls_gcm_init(&gcm);
        const bool ok = !mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256) &&
            !mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, size, nonce, 12, nullptr, 0, text, out, 16, out + size);
        mbedtls_gcm_free(&gcm); return ok;
    }
    bool open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *data, size_t size, uint8_t *out) override {
        if (size < 16) return false;
        mbedtls_gcm_context gcm; mbedtls_gcm_init(&gcm);
        const bool ok = !mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256) &&
            !mbedtls_gcm_auth_decrypt(&gcm, size - 16, nonce, 12, nullptr, 0, data + size - 16, 16, data, out);
        mbedtls_gcm_free(&gcm); return ok;
    }
private:
    static const uint8_t *bytes(const std::string &s) { return reinterpret_cast<const uint8_t *>(s.data()); }
};
DeviceCrypto crypto;
SecureLink secure;
Companion *companion = nullptr;
::Preferences settings;
bool enabled = false, wrong = false;
std::string code, line, sending;
uint32_t session = 0, received = 0, transmitted = 0, rejected = 0;
constexpr size_t maxLine = 96 * 1024;

void useCode() {
    uint8_t key[32]; if (deriveLinkKey(crypto, code, key)) secure.begin(crypto, key);
}
void newCode() {
    code = makeLinkCode(crypto); settings.putString("code", code.c_str());
    wrong = false; useCode(); phoneDrop(); companion->disconnected();
}
void start() {
    phoneLinkEnable(true); // First: the random numbers are better with the radio on.
    if (cleanLinkCode(code).empty()) { code = makeLinkCode(crypto); settings.putString("code", code.c_str()); }
    useCode();
}
void enable(bool on) {
    if (on == enabled) return;
    enabled = on; settings.putBool("on", on); wrong = false;
    if (on) start(); else { phoneLinkEnable(false); companion->disconnected(); }
}
PhoneState state() {
    return !enabled ? PhoneState::Off : companion->online() ? PhoneState::Connected : phoneConnected() ? PhoneState::Checking : PhoneState::Waiting;
}
void write(const std::string &json) { if (!json.empty()) sending += json + "\r\n"; }
void receiveLine(int battery) {
    std::string out;
    switch (secure.line(line, out)) {
    case SecureLink::Result::Reply:
        companion->disconnected(); sending.clear(); write(out); write(secure.seal("{\"t\":\"pda-ok\"}")); break;
    case SecureLink::Result::Message:
        ++received;
        if (!companion->online()) { wrong = false; phoneAccept(); companion->connected(millis(), battery); }
        companion->receive(out); break;
    case SecureLink::Result::Rejected:
        ++rejected; if (!secure.authenticated()) wrong = true;
        break;
    case SecureLink::Result::Ignored: break;
    }
    line.clear();
}
}
void phoneBegin(Companion &target) {
    companion = &target; settings.begin("pda-link", false);
    code = settings.getString("code", "").c_str(); enabled = settings.getBool("on", false);
    if (enabled) start();
}
void phonePoll(int battery) {
    if (!enabled) return;
    if (phoneSession() != session) {
        // A connection that never got to talk means that the app refused the answer: another code.
        if (secure.greeted() && !secure.authenticated()) wrong = true;
        session = phoneSession(); secure.reset(); line.clear(); sending.clear(); companion->disconnected();
    }
    char data[512]; const uint32_t started = millis();
    while (uint32_t(millis() - started) < 20) { // The screen goes on during a long synchronization.
        const size_t n = phoneReceive(data, sizeof(data)); if (!n) break;
        for (size_t i = 0; i < n; ++i) {
            if (data[i] == '\n') receiveLine(battery);
            else if (data[i] != '\r') line += data[i];
        }
        if (line.size() > maxLine) { phoneDrop(); return; }
    }
    companion->setBattery(battery); companion->tick(millis());
    static bool hurry = false; const bool updating = companion->updating();
    if (updating != hurry) { hurry = updating; phoneHurry(hurry); }
    std::string message;
    while (sending.size() < 2048 && companion->next(message)) { write(secure.seal(message)); ++transmitted; }
    if (!sending.empty()) sending.erase(0, phoneSend(sending.data(), sending.size()));
}
PhoneControl phoneControl() {
    PhoneControl c; c.state = state; c.enable = enable; c.newCode = newCode;
    c.code = [] { return code; }; c.wrongCode = [] { return wrong; };
    return c;
}
void phoneReport() {
    // The values checked by the tests on the computer and in the app.
    uint8_t key[32], mac[32], iv[12] = {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7}, sealed[18] = {}, text[2] = {};
    const uint32_t started = millis(); const bool derived = deriveLinkKey(crypto, "ABCD-EFGH-JKLM", key); const uint32_t spent = millis() - started;
    crypto.hmac(key, 32, reinterpret_cast<const uint8_t *>("pda1"), 4, mac);
    crypto.seal(key, iv, reinterpret_cast<const uint8_t *>("oi"), 2, sealed);
    const bool ok = derived && key[0] == 0xa6 && key[31] == 0xd0 && mac[0] == 0x4b && mac[31] == 0x03 && sealed[0] == 0x11 && sealed[17] == 0xd0 &&
        crypto.open(key, iv, sealed, 18, text) && text[0] == 'o' && text[1] == 'i';
    int rssi, interval; phoneRadio(rssi, interval);
    Serial.printf("PHONE STATE=%d CRYPTO=%d KEY_MS=%lu WRONG=%d RX=%lu TX=%lu REJECTED=%lu WAITING=%u NOTICES=%u LINKS=%u RSSI=%d INTERVAL_MS=%d\n", int(state()), ok, (unsigned long)spent,
        wrong, (unsigned long)received, (unsigned long)transmitted, (unsigned long)rejected, unsigned(companion ? companion->waiting() : 0),
        unsigned(companion ? companion->notices().size() : 0), unsigned(companion ? companion->sync().links() : 0), rssi, interval);
}
} }
