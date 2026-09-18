#include "net/SecureChannel.h"

#include <string.h>
#include <esp_random.h>
#include <aes/esp_aes_gcm.h>
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>

// The precompiled mbedTLS shipped with this Arduino-ESP32 framework build has MBEDTLS_HKDF_C and the
// software mbedtls_gcm_* API compiled out (confirmed by inspecting libmbedcrypto.a - only
// mbedtls_gcm_self_test survives, none of init/setkey/crypt_and_tag/auth_decrypt). It does ship the
// hardware-accelerated esp_aes_gcm_* API (same shape as mbedtls_gcm_*) and mbedtls_md_hmac, so GCM runs
// on the AES hardware accelerator and HKDF (RFC 5869) is hand-rolled from HMAC-SHA256 below - only one
// expand iteration is needed since we only ever derive exactly one SHA-256-sized (32 byte) key.

namespace {
constexpr char hkdfInfo[] = "themoonfarm-network-api-session-v1";
constexpr uint8_t directionServerToClient = 0;
constexpr uint8_t directionClientToServer = 1;

uint8_t presharedKey[SecureChannel::keySize] = {0};
bool presharedKeyConfigured = false;

void writeCounterBE(uint8_t* out, const uint64_t counter) {
    for (uint8_t i = 0; i < SecureChannel::counterSize; ++i) {
        out[i] = static_cast<uint8_t>(counter >> (8 * (SecureChannel::counterSize - 1 - i)));
    }
}

uint64_t readCounterBE(const uint8_t* in) {
    uint64_t counter = 0;
    for (uint8_t i = 0; i < SecureChannel::counterSize; ++i) {
        counter = (counter << 8) | in[i];
    }
    return counter;
}

void buildNonce(uint8_t out[SecureChannel::nonceSize], const uint8_t direction, const uint64_t counter) {
    out[0] = direction;
    out[1] = 0;
    out[2] = 0;
    out[3] = 0;
    writeCounterBE(out + 4, counter);
}

bool hexDecode(const char* hex, uint8_t* out, const size_t outLen) {
    if (hex == nullptr || strlen(hex) != outLen * 2) {
        return false;
    }

    for (size_t i = 0; i < outLen; ++i) {
        int nibbles[2];
        for (uint8_t n = 0; n < 2; ++n) {
            const char c = hex[i * 2 + n];
            if (c >= '0' && c <= '9') {
                nibbles[n] = c - '0';
            } else if (c >= 'a' && c <= 'f') {
                nibbles[n] = c - 'a' + 10;
            } else if (c >= 'A' && c <= 'F') {
                nibbles[n] = c - 'A' + 10;
            } else {
                return false;
            }
        }
        out[i] = static_cast<uint8_t>((nibbles[0] << 4) | nibbles[1]);
    }
    return true;
}

void hexEncode(const uint8_t* data, const size_t dataLen, char* out) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < dataLen; ++i) {
        out[i * 2] = digits[data[i] >> 4];
        out[i * 2 + 1] = digits[data[i] & 0x0F];
    }
    out[dataLen * 2] = '\0';
}

// RFC 5869 HKDF-SHA256, specialized for an output exactly one hash length (32 bytes) long: HKDF-Expand
// then needs only its first iteration, T(1) = HMAC(PRK, info || 0x01), with no T(i-1) to prepend.
bool hkdfSha256ExtractAndExpand32(
    const uint8_t* salt, const size_t saltLen,
    const uint8_t* ikm, const size_t ikmLen,
    const uint8_t* info, const size_t infoLen,
    uint8_t okmOut[32]
) {
    const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (md == nullptr) {
        return false;
    }

    uint8_t prk[32];
    if (mbedtls_md_hmac(md, salt, saltLen, ikm, ikmLen, prk) != 0) {
        return false;
    }

    uint8_t expandInput[64];
    if (infoLen + 1 > sizeof(expandInput)) {
        return false;
    }
    memcpy(expandInput, info, infoLen);
    expandInput[infoLen] = 0x01;

    return mbedtls_md_hmac(md, prk, sizeof(prk), expandInput, infoLen + 1, okmOut) == 0;
}
}

bool SecureChannel::configurePresharedKey(const uint8_t* psk, const size_t pskLen) {
    if (psk == nullptr || pskLen != keySize) {
        return false;
    }
    memcpy(presharedKey, psk, keySize);
    presharedKeyConfigured = true;
    return true;
}

bool SecureChannel::beginHandshake(
    const char* clientNonceHex,
    char* serverNonceHexOut,
    const size_t serverNonceHexCap
) {
    if (!presharedKeyConfigured || serverNonceHexCap < static_cast<size_t>(handshakeNonceHexSize) + 1) {
        return false;
    }

    uint8_t clientNonce[handshakeNonceSize];
    if (!hexDecode(clientNonceHex, clientNonce, handshakeNonceSize)) {
        return false;
    }

    uint8_t serverNonce[handshakeNonceSize];
    esp_fill_random(serverNonce, handshakeNonceSize);

    uint8_t salt[handshakeNonceSize * 2];
    memcpy(salt, clientNonce, handshakeNonceSize);
    memcpy(salt + handshakeNonceSize, serverNonce, handshakeNonceSize);

    const bool derived = hkdfSha256ExtractAndExpand32(
        salt, sizeof(salt),
        presharedKey, keySize,
        reinterpret_cast<const uint8_t*>(hkdfInfo), sizeof(hkdfInfo) - 1,
        key_
    );
    if (!derived) {
        return false;
    }

    hexEncode(serverNonce, handshakeNonceSize, serverNonceHexOut);
    sendCounter_ = 0;
    recvCounter_ = 0;
    established_ = true;
    return true;
}

size_t SecureChannel::encrypt(
    const char* plaintext,
    const size_t plaintextLen,
    uint8_t* outBuf,
    const size_t outBufCap
) {
    if (!established_ || outBufCap < static_cast<size_t>(counterSize) + plaintextLen + tagSize) {
        return 0;
    }

    uint8_t nonce[nonceSize];
    buildNonce(nonce, directionServerToClient, sendCounter_);
    writeCounterBE(outBuf, sendCounter_);

    esp_gcm_context ctx;
    esp_aes_gcm_init(&ctx);
    int result = esp_aes_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key_, keySize * 8);
    if (result == 0) {
        result = esp_aes_gcm_crypt_and_tag(
            &ctx, MBEDTLS_GCM_ENCRYPT, plaintextLen,
            nonce, nonceSize,
            nullptr, 0,
            reinterpret_cast<const uint8_t*>(plaintext), outBuf + counterSize,
            tagSize, outBuf + counterSize + plaintextLen
        );
    }
    esp_aes_gcm_free(&ctx);

    if (result != 0) {
        return 0;
    }

    sendCounter_++;
    return static_cast<size_t>(counterSize) + plaintextLen + tagSize;
}

size_t SecureChannel::decrypt(const uint8_t* inBuf, const size_t inLen, char* outBuf, const size_t outBufCap) {
    if (!established_ || inLen < static_cast<size_t>(counterSize) + tagSize) {
        return 0;
    }

    const size_t ciphertextLen = inLen - counterSize - tagSize;
    if (outBufCap < ciphertextLen + 1) {
        return 0;
    }

    const uint64_t counter = readCounterBE(inBuf);
    if (counter != recvCounter_) {
        return 0;
    }

    uint8_t nonce[nonceSize];
    buildNonce(nonce, directionClientToServer, counter);

    esp_gcm_context ctx;
    esp_aes_gcm_init(&ctx);
    int result = esp_aes_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key_, keySize * 8);
    if (result == 0) {
        result = esp_aes_gcm_auth_decrypt(
            &ctx, ciphertextLen,
            nonce, nonceSize,
            nullptr, 0,
            inBuf + counterSize + ciphertextLen, tagSize,
            inBuf + counterSize, reinterpret_cast<uint8_t*>(outBuf)
        );
    }
    esp_aes_gcm_free(&ctx);

    if (result != 0) {
        return 0;
    }

    recvCounter_++;
    outBuf[ciphertextLen] = '\0';
    return ciphertextLen;
}
