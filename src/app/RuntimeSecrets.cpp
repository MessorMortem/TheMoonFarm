#include "app/RuntimeSecrets.h"

#include <Preferences.h>

namespace {
constexpr const char* secretsPartitionLabel = "secrets";
constexpr const char* secretsNamespace = "secrets";
constexpr const char* authTokenKey = "token";
constexpr const char* certKey = "cert";
constexpr const char* privateKeyKey = "privkey";
constexpr size_t authTokenSize = 32;

size_t loadPemEntry(const char* key, char* out, const size_t outCap) {
    if (outCap == 0) {
        return 0;
    }

    Preferences prefs;
    if (!prefs.begin(secretsNamespace, true, secretsPartitionLabel)) {
        return 0;
    }

    // Leave room for the NUL terminator mbedTLS/esp_https_server require to be included in the
    // reported PEM length.
    const size_t readLen = prefs.getBytes(key, out, outCap - 1);
    prefs.end();

    if (readLen == 0) {
        return 0;
    }

    out[readLen] = '\0';
    return readLen + 1;
}
}

bool RuntimeSecrets::loadNetworkApiAuthToken(uint8_t out[32]) {
    Preferences prefs;
    if (!prefs.begin(secretsNamespace, true, secretsPartitionLabel)) {
        return false;
    }

    const size_t readLen = prefs.getBytes(authTokenKey, out, authTokenSize);
    prefs.end();
    return readLen == authTokenSize;
}

size_t RuntimeSecrets::loadNetworkApiCert(char* out, const size_t outCap) {
    return loadPemEntry(certKey, out, outCap);
}

size_t RuntimeSecrets::loadNetworkApiPrivateKey(char* out, const size_t outCap) {
    return loadPemEntry(privateKeyKey, out, outCap);
}
