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

    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);
}

void WifiProvisioning::process() {
    wifiManager_.process();

    const unsigned long now = millis();

    if (WiFi.status() == WL_CONNECTED) {
        if (wifiManager_.getConfigPortalActive()) {
            // Connected on its own (router came back) while the setup portal was still up: close the portal.
            wifiManager_.stopConfigPortal();
        }
        if (!wasConnected_) {
            // Modem power-save (the Arduino default) batches radio wake-ups: it shows up as seconds of latency
            // and dropped mDNS/TCP on a mains-powered device. It is re-enabled by some Wi-Fi mode changes, so
            // set it on every (re)connect.
            WiFi.setSleep(false);
        }
        wasConnected_ = true;
        return;
    }
    wasConnected_ = false;

    // Not connected. If the router was down when we booted (power outage: the controller is usually up before the
    // router is), WiFiManager gives up and sits in its setup portal forever - nothing retries the saved network.
    // So retry it periodically, unless someone is actually using the portal right now.
    if (now - lastReconnectAttemptAt_ >= reconnectRetryIntervalMs_) {
        lastReconnectAttemptAt_ = now;
        if (WiFi.SSID().length() > 0 && WiFi.softAPgetStationNum() == 0) {
            Serial.println(F("WIFI retrying saved network"));
            WiFi.begin();
        }
    }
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
