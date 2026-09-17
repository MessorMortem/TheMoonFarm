#include "ui/screens/settings/WifiSettingsScreen.h"

#include <WiFi.h>

void WifiSettingsScreen::render() {
    if (wifi_.isConnected()) {
        const IPAddress ip = wifi_.localIp();
        renderer.printCentered(0, 0, 16, "WIFI CONNECTED");
        renderer.print(0, 1, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
        return;
    }

    if (wifi_.isPortalActive()) {
        const IPAddress apIp = WiFi.softAPIP();
        renderer.printCentered(0, 0, 16, "WIFI AP MODE");
        renderer.print(0, 1, "%u.%u.%u.%u", apIp[0], apIp[1], apIp[2], apIp[3]);
        return;
    }

    renderer.printCentered(0, 0, 16, "WIFI OFFLINE");
    renderer.printCentered(0, 1, 16, "CONNECTING...");
}

void WifiSettingsScreen::onConfirmLongPress() {
    wifi_.resetAndRestart();
}

void WifiSettingsScreen::onCancelClick() {
    requestScreen(ScreenId::Settings);
}
