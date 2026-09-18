#ifndef THEMOONFARM_SECURECHANNEL_H
#define THEMOONFARM_SECURECHANNEL_H

#include <Arduino.h>

// Per-connection authenticated-encryption state for the Network API's WebSocket clients. Deliberately
// not TLS: ESP32's Arduino framework has no mature story for *server-side* TLS (WiFiClientSecure is
// built for outbound/client connections - see AGENTS.md "Secure Channel" for the full reasoning and
// tradeoffs). Instead, a session key is derived per connection from a pre-shared secret via
// HKDF-SHA256, and every message after the handshake is AES-256-GCM sealed - real confidentiality and
// integrity, without a generic TLS record layer or X.509.
class SecureChannel {
public:
    static constexpr uint8_t nonceSize = 12;
    static constexpr uint8_t tagSize = 16;
    static constexpr uint8_t keySize = 32;
    static constexpr uint8_t counterSize = 8;
    static constexpr uint8_t handshakeNonceSize = 16;
    static constexpr uint8_t handshakeNonceHexSize = handshakeNonceSize * 2;

    // Sets the pre-shared key every subsequent beginHandshake() call (on any SecureChannel instance)
    // derives session keys from - call this once at boot with the key loaded via
    // RuntimeSecrets::loadNetworkApiPsk(), before the network API starts accepting connections.
    // Returns false (leaving no key configured, so every beginHandshake() fails closed) if psk is null
    // or pskLen != keySize.
    static bool configurePresharedKey(const uint8_t* psk, size_t pskLen);

    // Derives the session key from the client's handshake nonce (exactly handshakeNonceHexSize hex
    // chars) plus a freshly generated server nonce, written to serverNonceHexOut (needs at least
    // handshakeNonceHexSize + 1 bytes). Resets both message counters. Returns false (leaving the
    // channel not established) if clientNonceHex is malformed or no pre-shared key has been configured.
    bool beginHandshake(const char* clientNonceHex, char* serverNonceHexOut, size_t serverNonceHexCap);

    // Encrypts plaintext (plaintextLen bytes) into outBuf as counter(8) || ciphertext || tag(16), using
    // this connection's server->client direction and its own monotonic send counter. Returns the total
    // bytes written, or 0 if the channel isn't established or outBufCap is too small.
    size_t encrypt(const char* plaintext, size_t plaintextLen, uint8_t* outBuf, size_t outBufCap);

    // Decrypts a client->server frame produced the same way (counter(8) || ciphertext || tag(16)) into
    // outBuf as a NUL-terminated string. Requires the counter to exactly match this connection's next
    // expected value (replay/reorder protection - the WS/TCP stream is already ordered, so anything
    // else is either a duplicate or a forged/corrupted frame). Returns the plaintext length (excluding
    // the NUL), or 0 on any failure - the caller must treat 0 as "drop this frame, don't trust it".
    size_t decrypt(const uint8_t* inBuf, size_t inLen, char* outBuf, size_t outBufCap);

    bool established() const { return established_; }

private:
    uint8_t key_[keySize] = {0};
    uint64_t sendCounter_ = 0;
    uint64_t recvCounter_ = 0;
    bool established_ = false;
};

#endif //THEMOONFARM_SECURECHANNEL_H
