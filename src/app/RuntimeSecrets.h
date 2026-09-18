#ifndef THEMOONFARM_RUNTIMESECRETS_H
#define THEMOONFARM_RUNTIMESECRETS_H

#include <Arduino.h>

// Reads secrets that must never live in the compiled firmware binary out of their own small NVS
// partition ("secrets" in partitions.csv), flashed independently via
// tools/generate_secrets_partition.py - see AGENTS.md "Secure Channel". Rotating a secret is then just
// reflashing that one small partition, not rebuilding/reflashing the application.
namespace RuntimeSecrets {
    // Fills out[32] with the Network API's pre-shared key. Returns false (out left untouched) if the
    // secrets partition hasn't been flashed yet, or doesn't have this entry - callers must treat that
    // as "no key configured", not fall back to a default.
    bool loadNetworkApiPsk(uint8_t out[32]);
}

#endif //THEMOONFARM_RUNTIMESECRETS_H
