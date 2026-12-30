#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    void* port;
    uint16_t pin;
} GpioPin;

typedef enum {
    GpioModeInput = 0,
    GpioModeOutputPushPull,
    GpioModeOutputOpenDrain,
    GpioModeAltFunctionPushPull,
    GpioModeAltFunctionOpenDrain,
    GpioModeAnalog,
    GpioModeInterruptRise,
    GpioModeInterruptFall,
    GpioModeInterruptRiseFall,
    GpioModeEventRise,
    GpioModeEventFall,
    GpioModeEventRiseFall,
} GpioMode;

typedef enum {
    GpioPullNo = 0,
    GpioPullUp,
    GpioPullDown,
} GpioPull;

typedef enum {
    GpioSpeedLow = 0,
    GpioSpeedMedium,
    GpioSpeedHigh,
    GpioSpeedVeryHigh,
} GpioSpeed;

static inline void furi_hal_gpio_write(const GpioPin* gpio, const bool state) { (void)gpio; (void)state; }
static inline bool furi_hal_gpio_read(const GpioPin* gpio) { (void)gpio; return false; }
static inline void furi_hal_gpio_init(const GpioPin* gpio, const GpioMode mode, const GpioPull pull, const GpioSpeed speed) {
    (void)gpio; (void)mode; (void)pull; (void)speed;
}
static inline void furi_hal_gpio_init_simple(const GpioPin* gpio, const GpioMode mode) { (void)gpio; (void)mode; }
typedef void (*GpioExtiCallback)(void* ctx);
static inline void furi_hal_gpio_add_int_callback(const GpioPin* gpio, GpioExtiCallback cb, void* ctx) {
    (void)gpio; (void)cb; (void)ctx;
}
#define INPUT_DEBOUNCE_TICKS 4
