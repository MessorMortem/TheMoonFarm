#ifndef THEMOONFARM_RUNTIMESECRETS_H
#define THEMOONFARM_RUNTIMESECRETS_H

#include <Arduino.h>

// Reads secrets that must never live in the compiled firmware binary out of their own small NVS
// partition ("secrets" in partitions.csv), flashed independently via
// tools/generate_secrets_partition.py - see AGENTS.md "Secure Channel". Rotating a secret is then just
// reflashing that one small partition, not rebuilding/reflashing the application.
namespace RuntimeSecrets {
    // Fills out[32] with the Network API's auth token (compared as-is against the client's `auth`
    // message - see NetworkApiServer). Returns false (out left untouched) if the secrets partition
    // hasn't been flashed yet or doesn't have this entry - callers must treat that as "no token
    // configured", not fall back to a default.
    bool loadNetworkApiAuthToken(uint8_t out[32]);

    // Fills out with the Network API's TLS server certificate/private key, PEM-encoded and
    // NUL-terminated (ready to hand straight to httpd_ssl_config_t's cacert_len/prvtkey_len, which
    // must include the terminator). Returns the length including the NUL, or 0 (out left untouched) if
    // the entry is missing or outCap is too small.
    size_t loadNetworkApiCert(char* out, size_t outCap);
    size_t loadNetworkApiPrivateKey(char* out, size_t outCap);
}

#endif //THEMOONFARM_RUNTIMESECRETS_H
