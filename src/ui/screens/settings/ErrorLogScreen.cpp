#include "ui/screens/settings/ErrorLogScreen.h"

#include <TimeLib.h>

#include "app/ErrorLog.h"

namespace {
    constexpr uint8_t lcdWidth = 16;
    constexpr unsigned long marqueeStepMs = 520UL;
    constexpr uint8_t marqueeGap = 7;
}

void ErrorLogScreen::enter() {
    viewOffset_ = 0;
    resetScroll_();
}

void ErrorLogScreen::tick() {
    if (farm.errorLog.count == 0) {
        return;
    }

    const uint8_t index = nthNewestIndex_(farm.errorLog, viewOffset_);
    char message[48];
    errorCodeToText(farm.errorLog.entries[index].code, message, sizeof(message));
    const uint8_t messageLen = static_cast<uint8_t>(strnlen(message, sizeof(message) - 1));
    if (messageLen <= lcdWidth) {
        return;
    }

    ScreenRenderer::tickMarquee(marquee_, message, sizeof(message), millis());
}

void ErrorLogScreen::render() {
    if (farm.errorLog.count == 0) {
        renderer.printCentered(0, 0, 16, "ERROR MEMORY");
        renderer.printCentered(0, 1, 16, "NO ERRORS");
        return;
    }

    const uint8_t index = nthNewestIndex_(farm.errorLog, viewOffset_);
    const ErrorLogState::Entry& entry = farm.errorLog.entries[index];

    tmElements_t detectedAt{};
    breakTime(static_cast<time_t>(entry.lastSeenAt), detectedAt);
    renderer.print(
        0, 0,
        "ST:%c %02u:%02u %02u.%02u",
        entry.present ? 'P' : 'N',
        detectedAt.Hour,
        detectedAt.Minute,
        detectedAt.Day,
        detectedAt.Month
    );

    char message[48];
    errorCodeToText(entry.code, message, sizeof(message));

    const uint8_t messageLen = static_cast<uint8_t>(strnlen(message, sizeof(message) - 1));
    if (messageLen <= lcdWidth) {
        renderer.print(0, 1, "%-16s", message);
        return;
    }
    renderer.printMarquee(0, 1, lcdWidth, marquee_, message);
}

void ErrorLogScreen::onUpClick() {
    if (farm.errorLog.count == 0) {
        return;
    }

    viewOffset_ = static_cast<uint8_t>((viewOffset_ + 1U) % farm.errorLog.count);
    resetScroll_();
}

void ErrorLogScreen::onDownClick() {
    if (farm.errorLog.count == 0) {
        return;
    }

    viewOffset_ = static_cast<uint8_t>((viewOffset_ + farm.errorLog.count - 1U) % farm.errorLog.count);
    resetScroll_();
}

void ErrorLogScreen::onConfirmLongPress() {
    clear_();
}

void ErrorLogScreen::onCancelClick() {
    requestScreen(ScreenId::Settings);
}

uint8_t ErrorLogScreen::nthNewestIndex_(const ErrorLogState& log, const uint8_t offset) {
    const uint8_t target = offset < log.count ? offset : static_cast<uint8_t>(log.count - 1U);
    bool used[ErrorLogState::capacity]{};
    uint8_t selected = 0;

    for (uint8_t n = 0; n <= target; ++n) {
        uint8_t newestIndex = 0;
        bool found = false;
        uint32_t newestSeen = 0;

        for (uint8_t i = 0; i < log.count; ++i) {
            if (used[i]) {
                continue;
            }
            if (!found || log.entries[i].lastSeenAt > newestSeen) {
                newestSeen = log.entries[i].lastSeenAt;
                newestIndex = i;
                found = true;
            }
        }

        selected = newestIndex;
        used[selected] = true;
    }

    return selected;
}

void ErrorLogScreen::clear_() {
    clearAllErrors(farm.errorLog);

    viewOffset_ = 0;
    resetScroll_();
}

void ErrorLogScreen::resetScroll_() {
    ScreenRenderer::resetMarquee(marquee_, millis());
    marquee_.stepMs = marqueeStepMs;
    marquee_.gap = marqueeGap;
}
