#include "ui/screens/SettingsScreen.h"

#include <pgmspace.h>

namespace {
    constexpr uint8_t MENU_ITEM_BUFFER_SIZE = LCD_COLS + 1;

    // Column where a dynamically-loaded item icon (see SETTINGS_ITEM_ICONS/drawItemIcon_) lands - the
    // leading two-space placeholder built into each label below reserves this cell.
    constexpr uint8_t ICON_COL = 2;

    const char SETTINGS_ITEM_0[] PROGMEM = "  Time set";
    const char SETTINGS_ITEM_1[] PROGMEM = "  Light int.";
    const char SETTINGS_ITEM_2[] PROGMEM = "  Humidity";
    const char SETTINGS_ITEM_3[] PROGMEM = "  Watering";
    const char SETTINGS_ITEM_4[] PROGMEM = "  Temp.";
    const char SETTINGS_ITEM_5[] PROGMEM = "  Manual";
    const char SETTINGS_ITEM_6[] PROGMEM = "  Soil";
    const char SETTINGS_ITEM_7[] PROGMEM = "  Wi-Fi";
    const char SETTINGS_ITEM_8[] PROGMEM = "  Testing";
    const char SETTINGS_ITEM_9[] PROGMEM = "! Error Log";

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

    // Per-item icon, same indexing as SETTINGS_ITEMS above - nullptr means no icon (the label's own
    // two-space/literal prefix is left showing as-is). Only up to 2 of these are ever on screen at once
    // (current item + next-item preview), so drawItemIcon_ loads whichever ones are needed into the two
    // shared CGRAM slots instead of every item owning a permanent slot.
    const byte* const SETTINGS_ITEM_ICONS[] PROGMEM = {
        CLOCK,
        LAMP,
        HUMIDITY,
        WATERING,
        CELCIUS,
        BLOWER,
        SOIL,
        WIFI,
        nullptr,
        nullptr,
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

    drawItemIcon_(uiState.navigation.settingsItemIndex, 0);
    drawItemIcon_(nextItemIndex, 1);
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
            requestScreen(ScreenId::SoilSet);
            break;
        case 7:
            requestScreen(ScreenId::WifiSettings);
            break;
        case 8:
            requestScreen(ScreenId::Testing);
            break;
        case 9:
            requestScreen(ScreenId::ErrorLog);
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

    // Slots 3/4 hold whatever item icons drawItemIcon_ loads into them - CGRAM may still hold glyphs
    // left over from whichever screen ran before us, so forget what's cached and let the first render()
    // reprogram both from scratch.
    loadedIcon_[0] = nullptr;
    loadedIcon_[1] = nullptr;
}

void SettingsScreen::drawItemIcon_(const uint8_t itemIndex, const uint8_t row) {
    const auto* icon = reinterpret_cast<const byte*>(pgm_read_ptr(&SETTINGS_ITEM_ICONS[itemIndex]));
    if (icon == nullptr) {
        return;
    }

    const uint8_t slot = static_cast<uint8_t>(3 + row);
    if (icon != loadedIcon_[row]) {
        renderer.createProgmemChar(slot, icon);
        loadedIcon_[row] = icon;
    }

    renderer.write(ICON_COL, row, slot);
}
