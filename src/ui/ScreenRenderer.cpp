#include "ui/ScreenRenderer.h"

namespace {
    uint8_t fitWidthToRow(const uint8_t col, const uint8_t requestedWidth) {
        if (col >= LCD_COLS || requestedWidth == 0) {
            return 0;
        }

        const uint8_t available = static_cast<uint8_t>(LCD_COLS - col);
        return requestedWidth < available ? requestedWidth : available;
    }
}

ScreenRenderer::Blinking ScreenRenderer::createBlinking(
    const uint8_t start,
    const uint8_t length,
    const unsigned long visibleMs,
    const unsigned long hiddenMs
) {
    Blinking blinking{};
    blinking.enabled = length > 0;
    blinking.start = start;
    blinking.length = length;
    blinking.visibleMs = visibleMs == 0 ? 1UL : visibleMs;
    blinking.hiddenMs = hiddenMs == 0 ? 1UL : hiddenMs;
    return blinking;
}

void ScreenRenderer::resetMarquee(Marquee& marquee, const unsigned long now) {
    marquee.offset = 0;
    marquee.lastStepAt = now;
}

void ScreenRenderer::tickMarquee(Marquee& marquee, const char* text, const uint8_t textCapacity, const unsigned long now) {
    if (!text || textCapacity == 0) {
        return;
    }

    const uint8_t textLen = static_cast<uint8_t>(strnlen(text, textCapacity - 1));
    if (textLen <= LCD_COLS) {
        return;
    }

    if (now - marquee.lastStepAt < marquee.stepMs) {
        return;
    }

    const uint8_t cycleLen = static_cast<uint8_t>(textLen + marquee.gap);
    marquee.offset = static_cast<uint8_t>((marquee.offset + 1U) % cycleLen);
    marquee.lastStepAt = now;
}

void ScreenRenderer::init() {
    // Run the real init here, same as always. But don't trust a single post-init probe to mean "confirmed
    // working" - a false-positive ack (PCF8574 already responding while the HD44780/level-shifter rail is
    // still settling from the same power event that may have just reset the ESP32) would otherwise mark
    // displayPresent_ true immediately, and pollDisplayHealth()'s retry/settle logic only ever engages on a
    // false-to-true transition - so a lucky-but-wrong ack here would skip all of that protection for the
    // rest of the boot. Always start "unconfirmed" and let pollDisplayHealth() be the single source of
    // truth for display health, even right at boot.
    lcd.begin(&wire_);
    lcd.display();
    lcd.backlight();
    lcd.clear();

    displayPresent_ = false;
    lastDisplayCheckAt_ = millis();
    displayAckStreakStartAt_ = 0;
    displayConsecutiveNacks_ = 0;
    Serial.println(F("DISPLAY INIT, deferring confirmation to health poll"));

    memset(currentScreen, ' ', sizeof(currentScreen));
    memset(pendingScreen, ' ', sizeof(pendingScreen));
    hasChanges = false;
    renderedAt = 0;
}

bool ScreenRenderer::probeDisplayPresent_() const {
    wire_.beginTransmission(i2cAddress_);
    return wire_.endTransmission() == 0;
}

bool ScreenRenderer::pollDisplayHealth(const unsigned long now) {
    if (now - lastDisplayCheckAt_ < DISPLAY_HEALTH_CHECK_INTERVAL_MS) {
        return false;
    }
    lastDisplayCheckAt_ = now;

    const bool present = probeDisplayPresent_();

    if (displayPresent_) {
        if (!present) {
            displayPresent_ = false;
            displayAckStreakStartAt_ = 0;
            displayConsecutiveNacks_ = 0;
            Serial.println(F("DISPLAY lost ack"));
        }
        return false;
    }

    if (!present) {
        // Tolerate isolated nacks during a noisy power-up transition (e.g. through a level shifter whose
        // own rail is also ramping) instead of restarting the settle window on every single blip.
        if (displayConsecutiveNacks_ < 255) {
            displayConsecutiveNacks_++;
        }
        if (displayConsecutiveNacks_ >= DISPLAY_ABSENT_DEBOUNCE_COUNT) {
            displayAckStreakStartAt_ = 0;
        }
        return false;
    }

    displayConsecutiveNacks_ = 0;
    if (displayAckStreakStartAt_ == 0) {
        // First ack after being absent (past the nack-debounce above): (re)run the init sequence exactly
        // once now - HD44780's own "Initializing by Instruction" sequence resynchronizes a controller left
        // in an unknown/partial state - then just wait out the settle window without touching the display
        // again. lcd.begin() physically clears the screen each time it runs, so repeating it on every poll
        // for the whole settle window was visibly disruptive (a blink per second) for no real benefit once
        // the first attempt already lands correctly.
        displayAckStreakStartAt_ = now;
        lcd.begin(&wire_);
        lcd.display();
        lcd.backlight();
        Serial.println(F("DISPLAY ack regained, re-initialized once, confirming stability"));
        return false;
    }

    if (now - displayAckStreakStartAt_ < DISPLAY_SETTLE_MS) {
        return false;
    }

    displayAckStreakStartAt_ = 0;
    displayPresent_ = true;

    // Confirmed stable. Display forgot everything while it was off - custom chars, its whole DDRAM - so
    // invalidate the render buffer; the caller reloads the current screen's symbols and forces a redraw.
    clear();
    Serial.println(F("DISPLAY recovery confirmed, forcing redraw"));
    return true;
}

void ScreenRenderer::update(const bool force) {
    const unsigned long now = millis();

    if (!force && now - renderedAt < RENDER_DELAY_MS) {
        return;
    }

    if (!hasChanges) {
        return;
    }

    for (uint8_t y = 0; y < LCD_ROWS; ++y) {
        const uint16_t rowOffset = y * LCD_COLS;
        uint8_t x = 0;

        while (x < LCD_COLS) {
            while (x < LCD_COLS && currentScreen[rowOffset + x] == pendingScreen[rowOffset + x]) {
                x++;
            }

            if (x >= LCD_COLS) {
                break;
            }

            lcd.setCursor(x, y);

            while (x < LCD_COLS && currentScreen[rowOffset + x] != pendingScreen[rowOffset + x]) {
                const uint8_t value = pendingScreen[rowOffset + x];

                lcd.write(value);
                currentScreen[rowOffset + x] = value;

                x++;
            }
        }
    }

    renderedAt = now;
    hasChanges = false;
}

void ScreenRenderer::createChar(uint8_t memory_location, uint8_t charmap[]) const {
    lcd.createChar(memory_location, charmap);
}

void ScreenRenderer::createProgmemChar(uint8_t memory_location, const uint8_t *symbol) const {
    uint8_t buffer[8];
    for (uint8_t i = 0; i < 8; i++) {
        buffer[i] = pgm_read_byte(&(symbol[i]));
    }
    lcd.createChar(memory_location, buffer);
}

void ScreenRenderer::write(uint8_t col, uint8_t row, uint8_t value) {
    if (col >= LCD_COLS || row >= LCD_ROWS) {
        return;
    }

    const uint16_t index = row * LCD_COLS + col;

    if (pendingScreen[index] != value) {
        pendingScreen[index] = value;
        hasChanges = true;
    }
}

void ScreenRenderer::print(uint8_t col, uint8_t row, const char *fmt, ...) {
    if (!fmt || col >= LCD_COLS || row >= LCD_ROWS) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    formatAndWrite_(col, row, static_cast<uint8_t>(LCD_COLS - col), TextAlign::Left, nullptr, fmt, args);
    va_end(args);
}

void ScreenRenderer::print(const uint8_t col, const uint8_t row, const Blinking& blinking, const char* fmt, ...) {
    if (!fmt || col >= LCD_COLS || row >= LCD_ROWS) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    formatAndWrite_(col, row, static_cast<uint8_t>(LCD_COLS - col), TextAlign::Left, &blinking, fmt, args);
    va_end(args);
}

void ScreenRenderer::printAligned(
    const uint8_t col,
    const uint8_t row,
    const uint8_t width,
    const TextAlign align,
    const char* fmt,
    ...
) {
    if (!fmt || col >= LCD_COLS || row >= LCD_ROWS || width == 0) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    formatAndWrite_(col, row, width, align, nullptr, fmt, args);
    va_end(args);
}

void ScreenRenderer::printAligned(
    const uint8_t col,
    const uint8_t row,
    const uint8_t width,
    const TextAlign align,
    const Blinking& blinking,
    const char* fmt,
    ...
) {
    if (!fmt || col >= LCD_COLS || row >= LCD_ROWS || width == 0) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    formatAndWrite_(col, row, width, align, &blinking, fmt, args);
    va_end(args);
}

void ScreenRenderer::printCentered(const uint8_t col, const uint8_t row, const uint8_t width, const char* fmt, ...) {
    if (!fmt || col >= LCD_COLS || row >= LCD_ROWS || width == 0) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    formatAndWrite_(col, row, width, TextAlign::Center, nullptr, fmt, args);
    va_end(args);
}

void ScreenRenderer::printCentered(
    const uint8_t col,
    const uint8_t row,
    const uint8_t width,
    const Blinking& blinking,
    const char* fmt,
    ...
) {
    if (!fmt || col >= LCD_COLS || row >= LCD_ROWS || width == 0) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    formatAndWrite_(col, row, width, TextAlign::Center, &blinking, fmt, args);
    va_end(args);
}

void ScreenRenderer::printMarquee(
    const uint8_t col,
    const uint8_t row,
    const uint8_t width,
    const Marquee& marquee,
    const char* text
) {
    if (!text || col >= LCD_COLS || row >= LCD_ROWS || width == 0) {
        return;
    }

    const uint8_t drawWidth = fitWidthToRow(col, width);
    if (drawWidth == 0) {
        return;
    }

    const uint8_t textLen = static_cast<uint8_t>(strnlen(text, LCD_COLS + 31));
    if (textLen <= drawWidth) {
        writeTextToArea_(col, row, drawWidth, text, TextAlign::Left);
        return;
    }

    const uint8_t cycleLen = static_cast<uint8_t>(textLen + marquee.gap);
    char buffer[LCD_COLS + 1];
    for (uint8_t i = 0; i < drawWidth; ++i) {
        const uint8_t pos = static_cast<uint8_t>((marquee.offset + i) % cycleLen);
        buffer[i] = pos < textLen ? text[pos] : ' ';
    }
    buffer[drawWidth] = '\0';
    writeTextToArea_(col, row, drawWidth, buffer, TextAlign::Left);
}

void ScreenRenderer::applyBlinkMask_(char* text, const uint8_t textCapacity, const Blinking* blinking) {
    if (!text || !blinking || !blinking->enabled || blinking->length == 0 || textCapacity == 0) {
        return;
    }

    const unsigned long visibleMs = blinking->visibleMs == 0 ? 1UL : blinking->visibleMs;
    const unsigned long hiddenMs = blinking->hiddenMs == 0 ? 1UL : blinking->hiddenMs;
    const unsigned long cycleMs = visibleMs + hiddenMs;
    const unsigned long phaseMs = millis() % cycleMs;
    const bool isVisible = phaseMs < visibleMs;
    if (isVisible) {
        return;
    }

    const uint8_t maxLen = static_cast<uint8_t>(strnlen(text, textCapacity - 1));
    if (blinking->start >= maxLen) {
        return;
    }

    const uint8_t end = static_cast<uint8_t>(blinking->start + blinking->length);
    for (uint8_t i = blinking->start; i < maxLen && i < end; ++i) {
        text[i] = ' ';
    }
}

void ScreenRenderer::formatAndWrite_(
    const uint8_t col,
    const uint8_t row,
    const uint8_t width,
    const TextAlign align,
    const Blinking* blinking,
    const char* fmt,
    va_list args
) {
    if (!fmt || row >= LCD_ROWS || width == 0) {
        return;
    }

    char buffer[LCD_COLS + 1];
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    applyBlinkMask_(buffer, sizeof(buffer), blinking);
    writeTextToArea_(col, row, width, buffer, align);
}

void ScreenRenderer::writeTextToArea_(
    const uint8_t col,
    const uint8_t row,
    const uint8_t width,
    const char* text,
    const TextAlign align
) {
    if (!text || row >= LCD_ROWS) {
        return;
    }

    const uint8_t drawWidth = fitWidthToRow(col, width);
    if (drawWidth == 0) {
        return;
    }

    const uint8_t textLen = static_cast<uint8_t>(strnlen(text, drawWidth));
    uint8_t leftPadding = 0;

    if (align == TextAlign::Center && textLen < drawWidth) {
        leftPadding = static_cast<uint8_t>((drawWidth - textLen) / 2);
    } else if (align == TextAlign::Right && textLen < drawWidth) {
        leftPadding = static_cast<uint8_t>(drawWidth - textLen);
    }

    const uint8_t rowOffset = row * LCD_COLS;
    bool changed = false;

    for (uint8_t i = 0; i < drawWidth; ++i) {
        const char ch = (i >= leftPadding && (i - leftPadding) < textLen)
            ? text[i - leftPadding]
            : ' ';
        const uint8_t index = rowOffset + col + i;

        if (pendingScreen[index] != static_cast<uint8_t>(ch)) {
            pendingScreen[index] = static_cast<uint8_t>(ch);
            changed = true;
        }
    }

    if (changed) {
        hasChanges = true;
    }
}

void ScreenRenderer::clear() {
    memset(currentScreen, ' ', sizeof(currentScreen));
    memset(pendingScreen, ' ', sizeof(pendingScreen));

    lcd.clear();
    hasChanges = true;
}
