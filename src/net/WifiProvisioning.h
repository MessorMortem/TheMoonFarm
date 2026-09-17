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

private:
    static constexpr const char* apName_ = "TheMoonFarm-Setup";

    WiFiManager wifiManager_;
};

#endif //THEMOONFARM_WIFIPROVISIONING_H
