#include "ui/screens/testing/TestingScreen.h"

namespace {
    constexpr uint8_t testingPageCount = static_cast<uint8_t>(TestingScreenPage::Count);
}

void TestingScreen::loadSymbols() {
    renderer.createProgmemChar(8, WATERING);
    renderer.createProgmemChar(1, HUMIDITY);
    renderer.createProgmemChar(2, LAMP);
    renderer.createProgmemChar(3, BLOWER);
    renderer.createProgmemChar(4, ARROW_RIGHT);
    renderer.createProgmemChar(5, ARROW_LEFT);
}

void TestingScreen::render() {
    const ScreenRenderer::Blinking valueBlink = valueBlink_();

    switch (uiState.navigation.testingPage) {
        case TestingScreenPage::Pump:
            renderer.printCentered(0, 0, 16, "%s", "\x08 PUMP RELAY");
            renderer.printCentered(0, 1, 16, valueBlink, "Val: %-3s", farm.testingControl.relays.pumpEnabled ? "ON " : "OFF");

            break;
        case TestingScreenPage::Humidifier:
            renderer.printCentered(0, 0, 16, "%s", "\x01 HUMID RELAY");
            renderer.printCentered(0, 1, 16, valueBlink, "Val: %-3s", farm.testingControl.relays.humidifierEnabled ? "ON " : "OFF");

            break;
        case TestingScreenPage::Lamp:
            renderer.printCentered(0, 0, 16, "%s", "\x02 LAMP RELAY");
            renderer.printCentered(0, 1, 16, valueBlink, "Val: %-3s", farm.testingControl.relays.lampEnabled ? "ON " : "OFF");

            break;
        case TestingScreenPage::Fans:
            renderer.printCentered(0, 0, 16, "%s", "\x03 FAN DEBUG");
            renderer.printCentered(0, 1, 16, valueBlink, "\x04 ENTER SCREEN \x05");

            break;
        case TestingScreenPage::Count:
        default:
            break;
    }
}

void TestingScreen::onUpClick() {
    advancePage_(1);
}

void TestingScreen::onDownClick() {
    advancePage_(-1);
}

void TestingScreen::onConfirmClick() {
    switch (uiState.navigation.testingPage) {
        case TestingScreenPage::Pump:
            farm.testingControl.relays.pumpEnabled = !farm.testingControl.relays.pumpEnabled;
            break;
        case TestingScreenPage::Humidifier:
            farm.testingControl.relays.humidifierEnabled = !farm.testingControl.relays.humidifierEnabled;
            break;
        case TestingScreenPage::Lamp:
            farm.testingControl.relays.lampEnabled = !farm.testingControl.relays.lampEnabled;
            break;
        case TestingScreenPage::Fans:
            requestScreen(ScreenId::FanTesting);
            break;
        case TestingScreenPage::Count:
        default:
            break;
    }
}

void TestingScreen::onCancelClick() {
    requestScreen(ScreenId::Settings);
}

void TestingScreen::advancePage_(const int8_t delta) {
    const uint8_t current = static_cast<uint8_t>(uiState.navigation.testingPage);
    const uint8_t next = static_cast<uint8_t>((current + testingPageCount + delta) % testingPageCount);
    uiState.navigation.testingPage = static_cast<TestingScreenPage>(next);
    renderer.clear();
}

ScreenRenderer::Blinking TestingScreen::valueBlink_() const {
    switch (uiState.navigation.testingPage) {
        case TestingScreenPage::Pump:
        case TestingScreenPage::Humidifier:
        case TestingScreenPage::Lamp:
            return ScreenRenderer::createBlinking(5, 3);
        case TestingScreenPage::Fans:
            return ScreenRenderer::createBlinking(2, 12);
        case TestingScreenPage::Count:
        default:
            return ScreenRenderer::Blinking{};
    }
}
