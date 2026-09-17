#include "net/WifiProvisioning.h"

void WifiProvisioning::init() {
    WiFi.mode(WIFI_STA);

    wifiManager_.setConfigPortalBlocking(false);
    wifiManager_.autoConnect(apName_);
}

void WifiProvisioning::process() {
    wifiManager_.process();
}

void WifiProvisioning::resetAndRestart() {
    wifiManager_.resetSettings();
    ESP.restart();
}

bool WifiProvisioning::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}

bool WifiProvisioning::isPortalActive() {
    return wifiManager_.getConfigPortalActive();
}

IPAddress WifiProvisioning::localIp() const {
    return WiFi.localIP();
}
