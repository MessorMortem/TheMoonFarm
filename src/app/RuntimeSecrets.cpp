#include "app/RuntimeSecrets.h"

#include <Preferences.h>

namespace {
constexpr const char* secretsPartitionLabel = "secrets";
constexpr const char* secretsNamespace = "secrets";
constexpr const char* networkApiPskKey = "psk";
constexpr size_t networkApiPskSize = 32;
}

bool RuntimeSecrets::loadNetworkApiPsk(uint8_t out[32]) {
    Preferences prefs;
    if (!prefs.begin(secretsNamespace, true, secretsPartitionLabel)) {
        return false;
    }

    const size_t readLen = prefs.getBytes(networkApiPskKey, out, networkApiPskSize);
    prefs.end();
    return readLen == networkApiPskSize;
}
