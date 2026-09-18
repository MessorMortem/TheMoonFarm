#ifndef THEMOONFARM_SECRETS_H
#define THEMOONFARM_SECRETS_H

#include <Arduino.h>

// Copy this file to Secrets.h (gitignored - never commit the real key) and replace the placeholder
// bytes below with your own random 32 bytes, e.g.:
//   python3 -c "import secrets; print(', '.join(f'0x{b:02x}' for b in secrets.token_bytes(32)))"
// Every trusted client must be configured with this exact same key - see docs/network-api.md
// "Secure Channel" and AGENTS.md.
namespace Secrets {
    constexpr uint8_t networkApiPskSize = 32;
    constexpr uint8_t networkApiPsk[networkApiPskSize] = {
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
}

#endif //THEMOONFARM_SECRETS_H
