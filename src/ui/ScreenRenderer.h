#ifndef THEMOONFARM_SCREEN_READER_H
#define THEMOONFARM_SCREEN_READER_H

#include <Arduino.h>
#include <LCD-I2C.h>
#include <Wire.h>

#ifndef LCD_COLS
#define LCD_COLS 16
#endif

#ifndef DISPLAY_HEALTH_CHECK_INTERVAL_MS
#define DISPLAY_HEALTH_CHECK_INTERVAL_MS 1000UL
#endif

#if DISPLAY_HEALTH_CHECK_INTERVAL_MS <= 0
#error "DISPLAY_HEALTH_CHECK_INTERVAL_MS must be greater than 0"
#endif

#ifndef DISPLAY_SETTLE_MS
#define DISPLAY_SETTLE_MS 5000UL
#endif

#if DISPLAY_SETTLE_MS <= 0
#error "DISPLAY_SETTLE_MS must be greater than 0"
#endif

#ifndef DISPLAY_ABSENT_DEBOUNCE_COUNT
#define DISPLAY_ABSENT_DEBOUNCE_COUNT 3
#endif

#if DISPLAY_ABSENT_DEBOUNCE_COUNT <= 0
#error "DISPLAY_ABSENT_DEBOUNCE_COUNT must be greater than 0"
#endif

#ifndef LCD_ROWS
#define LCD_ROWS 2
#endif

#if LCD_ROWS <= 0
#error "LCD_ROWS must be greater than 0"
#endif

#if LCD_COLS <= 0
#error "LCD_COLS must be greater than 0"
#endif

#ifndef RENDER_DELAY_MS
#define RENDER_DELAY_MS 100UL
#endif

#if RENDER_DELAY_MS <= 0
#error "RENDER_DELAY_MS must be greater than 0"
#endif

class ScreenRenderer {
public:
    enum class TextAlign : uint8_t {
        Left = 0,
        Center = 1,
        Right = 2,
    };

    struct Blinking {
        bool enabled = false;
        uint8_t start = 0;
        uint8_t length = 0;
        unsigned long visibleMs = 650UL;
        unsigned long hiddenMs = 250UL;
    };

    struct Marquee {
        uint8_t offset = 0;
        unsigned long lastStepAt = 0;
        unsigned long stepMs = 300UL;
        uint8_t gap = 3;
    };

    static Blinking createBlinking(uint8_t start, uint8_t length, unsigned long visibleMs = 650UL, unsigned long hiddenMs = 250UL);
    static void resetMarquee(Marquee& marquee, unsigned long now = millis());
    static void tickMarquee(Marquee& marquee, const char* text, uint8_t textCapacity = LCD_COLS + 1, unsigned long now = millis());

    explicit ScreenRenderer(LCD_I2C& display, TwoWire& wire, uint8_t i2cAddress)
        : lcd(display), wire_(wire), i2cAddress_(i2cAddress) {
        memset(currentScreen, ' ', sizeof(currentScreen));
        memset(pendingScreen, ' ', sizeof(pendingScreen));
    }

    void init();

    void update(bool force = false);

    // Detects the display losing/regaining I2C ACK (e.g. it has separate power from the ESP32 and wasn't powered
    // at boot). Call once per UI tick. Returns true exactly when the display just came back, after re-running its
    // init sequence and invalidating the render buffer — the caller must reload symbols and force a full redraw.
    bool pollDisplayHealth(unsigned long now);

    void createChar(uint8_t memory_location, uint8_t charmap[]) const;

    void createProgmemChar(uint8_t memory_location, const uint8_t* symbol) const;

    void write(uint8_t col, uint8_t row, uint8_t value);

    void print(uint8_t col, uint8_t row, const char* fmt, ...);
    void print(uint8_t col, uint8_t row, const Blinking& blinking, const char* fmt, ...);

    void printAligned(uint8_t col, uint8_t row, uint8_t width, TextAlign align, const char* fmt, ...);
    void printAligned(uint8_t col, uint8_t row, uint8_t width, TextAlign align, const Blinking& blinking, const char* fmt, ...);

    void printCentered(uint8_t col, uint8_t row, uint8_t width, const char* fmt, ...);
    void printCentered(uint8_t col, uint8_t row, uint8_t width, const Blinking& blinking, const char* fmt, ...);
    void printMarquee(uint8_t col, uint8_t row, uint8_t width, const Marquee& marquee, const char* text);

    void clear();
private:
    void applyBlinkMask_(char* text, uint8_t textCapacity, const Blinking* blinking);
    void formatAndWrite_(uint8_t col, uint8_t row, uint8_t width, TextAlign align, const Blinking* blinking, const char* fmt, va_list args);
    void writeTextToArea_(uint8_t col, uint8_t row, uint8_t width, const char* text, TextAlign align);
    bool probeDisplayPresent_() const;

    LCD_I2C& lcd;
    TwoWire& wire_;
    uint8_t i2cAddress_;

    bool hasChanges = false;
    unsigned long renderedAt = 0;

    bool displayPresent_ = true;
    unsigned long lastDisplayCheckAt_ = 0;
    unsigned long displayAckStreakStartAt_ = 0;
    uint8_t displayConsecutiveNacks_ = 0;

    uint8_t currentScreen[LCD_COLS*LCD_ROWS]{};
    uint8_t pendingScreen[LCD_COLS*LCD_ROWS]{};
};


#endif //THEMOONFARM_SCREEN_READER_H
