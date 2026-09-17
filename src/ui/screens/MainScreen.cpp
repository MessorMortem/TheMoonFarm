#include "ui/screens/MainScreen.h"

namespace {
    void renderClimateLine(ScreenRenderer& renderer, const uint8_t row, const uint8_t icon, const ClimateState& climate) {
        if (!climate.isValid) {
            renderer.print(0, row, "%c ---%%%c  --.-%c", icon, 4, 3);
            return;
        }

        char temperatureBuffer[8];
        dtostrf(climate.temperature, 5, 1, temperatureBuffer);
        renderer.print(0, row, "%c %3d%%%c  %s%c", icon, static_cast<int>(climate.humidity), 4, temperatureBuffer, 3);
    }
}

uint16_t MainScreen::calcDurationMinutes(const uint16_t startMinuteOfDay, const uint16_t endMinuteOfDay) {
    if (endMinuteOfDay >= startMinuteOfDay) {
        return static_cast<uint16_t>(endMinuteOfDay - startMinuteOfDay);
    }

    return static_cast<uint16_t>((24U * 60U) - startMinuteOfDay + endMinuteOfDay);
}

uint8_t MainScreen::toHour(const uint16_t minuteOfDay) {
    return static_cast<uint8_t>((minuteOfDay / 60U) % 24U);
}

uint8_t MainScreen::toMinute(const uint16_t minuteOfDay) {
    return static_cast<uint8_t>(minuteOfDay % 60U);
}

void MainScreen::enter() {
}

void MainScreen::tick() {

}

void MainScreen::render() {
    switch (uiState.navigation.mainPage) {
        case MainScreenPage::Time: {
            const uint8_t startHour = toHour(farm.lightSchedule.startMinuteOfDay);
            const uint8_t startMinute = toMinute(farm.lightSchedule.startMinuteOfDay);
            const uint8_t endHour = toHour(farm.lightSchedule.endMinuteOfDay);
            const uint8_t endMinute = toMinute(farm.lightSchedule.endMinuteOfDay);
            const uint16_t lightDurationMinutes = calcDurationMinutes(
                farm.lightSchedule.startMinuteOfDay,
                farm.lightSchedule.endMinuteOfDay
            );
            const auto lightDurationHours = static_cast<uint8_t>((lightDurationMinutes + 30U) / 60U);

            renderer.print(
                0,
                0,
                " %c %02d:%02d-%02d:%02d",
                1,
                startHour,
                startMinute,
                endHour,
                endMinute
            );
            renderer.print(0, 1, "%c%2dh %02d:%02d %c%2dh", 2, lightDurationHours, hour(), minute(), 3, 24-lightDurationHours);

            break;
        }
        case MainScreenPage::Fan: {
            renderer.print(0, 0, "%c%c %4d   %3d%%%c", 1, 3, farm.fanStatus.intakeRpm, farm.fanStatus.intakeDuty, 4);
            renderer.print(0, 1, "%c%c %4d   %3d%%%c", 2, 3, farm.fanStatus.exhaustRpm, farm.fanStatus.exhaustDuty, 4);

            break;
        }
        case MainScreenPage::Dht: {
            renderClimateLine(renderer, 0, 1, farm.intakeClimate);
            renderClimateLine(renderer, 1, 5, farm.plantClimate);

            break;
        }
        case MainScreenPage::Count:
        default:
            break;
    }
}

void MainScreen::onUpClick() {
    const uint8_t nextPage = (static_cast<uint8_t>(uiState.navigation.mainPage) + 1U) % static_cast<uint8_t>(MainScreenPage::Count);
    uiState.navigation.mainPage = static_cast<MainScreenPage>(nextPage);
    renderer.clear();
    loadSymbols();
}

void MainScreen::onDownClick() {
    const auto pageCount = static_cast<uint8_t>(MainScreenPage::Count);
    const uint8_t nextPage = (static_cast<uint8_t>(uiState.navigation.mainPage) + pageCount - 1U) % pageCount;
    uiState.navigation.mainPage = static_cast<MainScreenPage>(nextPage);
    renderer.clear();
    loadSymbols();
}

void MainScreen::onConfirmLongPress() {
    requestScreen(ScreenId::Settings);
}

void MainScreen::loadSymbols() {
    switch (uiState.navigation.mainPage) {
        case MainScreenPage::Time: {
            renderer.createProgmemChar(1, LAMP);
            renderer.createProgmemChar(2, SUN);
            renderer.createProgmemChar(3, MOON);

            break;
        }
        case MainScreenPage::Fan: {
            renderer.createProgmemChar(1, INTAKE);
            renderer.createProgmemChar(2, EXHAUST);
            renderer.createProgmemChar(3, BLOWER);
            renderer.createProgmemChar(4, DUTY);

            break;
        }
        case MainScreenPage::Dht: {
            renderer.createProgmemChar(1, INTAKE);
            renderer.createProgmemChar(2, EXHAUST);
            renderer.createProgmemChar(3, CELCIUS);
            renderer.createProgmemChar(4, HUMIDITY);
            renderer.createProgmemChar(5, LEAF);

            break;
        }
        case MainScreenPage::Count:
        default:
            break;
    }
}
