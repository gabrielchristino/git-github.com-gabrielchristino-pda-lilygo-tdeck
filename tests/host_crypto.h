#pragma once
#include "pda/secure_link.h"
#include <windows.h>
#include <bcrypt.h>
// Windows CNG version of the primitives, independent from the one on the device.
class HostCrypto : public pda::Crypto {
public:
    void random(uint8_t *out, size_t size) override { BCryptGenRandom(nullptr, out, ULONG(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG); }
    bool hmac(const uint8_t *key, size_t keySize, const uint8_t *data, size_t size, uint8_t out[32]) override {
        BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr;
        bool ok = !BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) &&
            !BCryptCreateHash(a, &h, nullptr, 0, const_cast<uint8_t *>(key), ULONG(keySize), 0) &&
            !BCryptHashData(h, const_cast<uint8_t *>(data), ULONG(size), 0) && !BCryptFinishHash(h, out, 32, 0);
        if (h) BCryptDestroyHash(h);
        if (a) BCryptCloseAlgorithmProvider(a, 0);
        return ok;
    }
    bool derive(const std::string &password, const std::string &salt, unsigned rounds, uint8_t out[32]) override {
        BCRYPT_ALG_HANDLE a = nullptr;
        bool ok = !BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) &&
            !BCryptDeriveKeyPBKDF2(a, bytes(password), ULONG(password.size()), bytes(salt), ULONG(salt.size()), rounds, out, 32, 0);
        if (a) BCryptCloseAlgorithmProvider(a, 0);
        return ok;
    }
    bool seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *text, size_t size, uint8_t *out) override { return gcm(key, nonce, text, size, out, out + size, true); }
    bool open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *data, size_t size, uint8_t *out) override {
        return size >= 16 && gcm(key, nonce, data, size - 16, out, const_cast<uint8_t *>(data) + size - 16, false);
    }
private:
    static uint8_t *bytes(const std::string &s) { return reinterpret_cast<uint8_t *>(const_cast<char *>(s.data())); }
    static bool gcm(const uint8_t *key, const uint8_t *nonce, const uint8_t *in, size_t size, uint8_t *out, uint8_t *tag, bool seal) {
        BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_KEY_HANDLE k = nullptr; ULONG done = 0;
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info; BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = const_cast<uint8_t *>(nonce); info.cbNonce = 12; info.pbTag = tag; info.cbTag = 16;
        bool ok = !BCryptOpenAlgorithmProvider(&a, BCRYPT_AES_ALGORITHM, nullptr, 0) &&
            !BCryptSetProperty(a, BCRYPT_CHAINING_MODE, reinterpret_cast<uint8_t *>(const_cast<wchar_t *>(BCRYPT_CHAIN_MODE_GCM)), sizeof(BCRYPT_CHAIN_MODE_GCM), 0) &&
            !BCryptGenerateSymmetricKey(a, &k, nullptr, 0, const_cast<uint8_t *>(key), 32, 0) &&
            !(seal ? BCryptEncrypt(k, const_cast<uint8_t *>(in), ULONG(size), &info, nullptr, 0, out, ULONG(size), &done, 0)
                   : BCryptDecrypt(k, const_cast<uint8_t *>(in), ULONG(size), &info, nullptr, 0, out, ULONG(size), &done, 0));
        if (k) BCryptDestroyKey(k);
        if (a) BCryptCloseAlgorithmProvider(a, 0);
        return ok;
    }
};
