#include "net/WifiProvisioning.h"

void WifiProvisioning::init() {
    WiFi.mode(WIFI_STA);

    uint8_t mac[6];
    WiFi.macAddress(mac);
    snprintf(deviceName_, sizeof(deviceName_), "%s-%02X%02X%02X", deviceNamePrefix_, mac[3], mac[4], mac[5]);
    snprintf(apName_, sizeof(apName_), "%s-Setup", deviceName_);

    WiFi.setHostname(deviceName_);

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

const char* WifiProvisioning::deviceName() const {
    return deviceName_;
}
