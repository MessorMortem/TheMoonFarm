#ifndef THEMOONFARM_WIFIPROVISIONING_H
#define THEMOONFARM_WIFIPROVISIONING_H

#include <Arduino.h>
#include <WiFiManager.h>

// Wraps WiFiManager in non-blocking mode. WiFiManager's default autoConnect() blocks the whole
// sketch while its captive portal is up, which would stop FarmController/UI (relays, fans, climate
// diagnostics) for as long as Wi-Fi is unconfigured - unacceptable for a physical grow-box
// controller. Non-blocking mode keeps loop() running normally the entire time, including while the
// portal is active.
class WifiProvisioning {
public:
    void init();
    void process();

    // Clears saved credentials and restarts the device, so it comes back up in setup/portal mode.
    void resetAndRestart();

    bool isConnected() const;
    bool isPortalActive();
    IPAddress localIp() const;
    const char* deviceName() const;

private:
    static constexpr const char* deviceNamePrefix_ = "MoonController";
    static constexpr unsigned long reconnectRetryIntervalMs_ = 30000UL;

    // Station hostname (shown in router client lists) and the setup AP's SSID, both derived from
    // this chip's MAC so every physical device gets a stable, unique name with no extra storage -
    // e.g. "MoonController-F53A68" / "MoonController-F53A68-Setup". Filled in init().
    char deviceName_[24]{};
    char apName_[32]{};

    WiFiManager wifiManager_;
    bool wasConnected_ = false;
    unsigned long lastReconnectAttemptAt_ = 0;
};

#endif //THEMOONFARM_WIFIPROVISIONING_H
