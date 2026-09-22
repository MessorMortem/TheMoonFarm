#include "ui/screens/SettingsScreen.h"

#include <pgmspace.h>

namespace {
    constexpr uint8_t MENU_ITEM_BUFFER_SIZE = LCD_COLS + 1;

    // DO NOT FIX \x08 char to \x00, cause \x00 will be interpreted as a line terminator
    // library automatically does % 8 to such values so it's a hack how to keep code clean
    // still using custom characters
    const char SETTINGS_ITEM_0[] PROGMEM = "\x08 Time set";
    const char SETTINGS_ITEM_1[] PROGMEM = "\x03 Light int.";
    const char SETTINGS_ITEM_2[] PROGMEM = "\x04 Humidity";
    const char SETTINGS_ITEM_3[] PROGMEM = "\x05 Watering";
    const char SETTINGS_ITEM_4[] PROGMEM = "\x06 Temp.";
    const char SETTINGS_ITEM_5[] PROGMEM = "\x07 Manual";
    const char SETTINGS_ITEM_6[] PROGMEM = "! Error Log";
    const char SETTINGS_ITEM_7[] PROGMEM = "  Testing";
    const char SETTINGS_ITEM_8[] PROGMEM = "W Wi-Fi";
    const char SETTINGS_ITEM_9[] PROGMEM = "  Soil";

    const char* const SETTINGS_ITEMS[] PROGMEM = {
        SETTINGS_ITEM_0,
        SETTINGS_ITEM_1,
        SETTINGS_ITEM_2,
        SETTINGS_ITEM_3,
        SETTINGS_ITEM_4,
        SETTINGS_ITEM_5,
        SETTINGS_ITEM_6,
        SETTINGS_ITEM_7,
        SETTINGS_ITEM_8,
        SETTINGS_ITEM_9,
    };

    constexpr uint8_t SETTINGS_ITEM_COUNT = sizeof(SETTINGS_ITEMS) / sizeof(SETTINGS_ITEMS[0]);

    void loadMenuItem(const uint8_t itemIndex, char* outBuffer, const uint8_t outBufferSize) {
        const char* itemPtr = reinterpret_cast<const char*>(pgm_read_ptr(&SETTINGS_ITEMS[itemIndex]));
        strncpy_P(outBuffer, itemPtr, outBufferSize - 1);
        outBuffer[outBufferSize - 1] = '\0';
    }
}

void SettingsScreen::enter() {
}

void SettingsScreen::render() {
    char currentItem[MENU_ITEM_BUFFER_SIZE];
    loadMenuItem(uiState.navigation.settingsItemIndex, currentItem, sizeof(currentItem));

    const uint8_t nextItemIndex = (uiState.navigation.settingsItemIndex + 1) % SETTINGS_ITEM_COUNT;
    char nextItem[MENU_ITEM_BUFFER_SIZE];
    loadMenuItem(nextItemIndex, nextItem, sizeof(nextItem));

    renderer.print(0, 0, "%c %-12s %c", 1, currentItem, 2);
    renderer.print(0, 1, "  %s", nextItem);
}

void SettingsScreen::onUpClick() {
    uiState.navigation.settingsItemIndex = (uiState.navigation.settingsItemIndex + 1) % SETTINGS_ITEM_COUNT;
}

void SettingsScreen::onConfirmClick() {
    switch (uiState.navigation.settingsItemIndex) {
        case 0:
            requestScreen(ScreenId::TimeSet);
            break;
        case 1:
            requestScreen(ScreenId::LightInterval);
            break;
        case 2:
            requestScreen(ScreenId::HumiditySet);
            break;
        case 3:
            requestScreen(ScreenId::WateringSet);
            break;
        case 4:
            requestScreen(ScreenId::TemperatureSet);
            break;
        case 5:
            requestScreen(ScreenId::ManualFanSet);
            break;
        case 6:
            requestScreen(ScreenId::ErrorLog);
            break;
        case 7:
            requestScreen(ScreenId::Testing);
            break;
        case 8:
            requestScreen(ScreenId::WifiSettings);
            break;
        case 9:
            requestScreen(ScreenId::SoilSet);
            break;
        default:
            break;
    }
}

void SettingsScreen::onDownClick() {
    uiState.navigation.settingsItemIndex = (uiState.navigation.settingsItemIndex + SETTINGS_ITEM_COUNT - 1) % SETTINGS_ITEM_COUNT;
}

void SettingsScreen::onCancelClick() {
    requestScreen(ScreenId::Main);
}

void SettingsScreen::loadSymbols() {
    renderer.createProgmemChar(1, ARROW_RIGHT);
    renderer.createProgmemChar(2, ARROW_LEFT);
    renderer.createProgmemChar(3, LAMP);
    renderer.createProgmemChar(4, HUMIDITY);
    renderer.createProgmemChar(5, WATERING);
    renderer.createProgmemChar(6, CELCIUS);
    renderer.createProgmemChar(7, BLOWER);
    renderer.createProgmemChar(8, CLOCK);
}
