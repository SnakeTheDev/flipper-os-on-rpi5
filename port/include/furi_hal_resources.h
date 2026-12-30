#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <furi_hal_gpio.h>

typedef enum {
    InputKeyUp,
    InputKeyDown,
    InputKeyRight,
    InputKeyLeft,
    InputKeyOk,
    InputKeyBack,
    InputKeyMAX,
} InputKey;

typedef struct {
    const GpioPin* gpio;
    const InputKey key;
    const bool inverted;
    const char* name;
} InputPin;

extern const InputPin input_pins[];
extern const size_t input_pins_count;

typedef struct {
    const GpioPin* pin;
    const char* name;
    const uint8_t channel;
    const bool debug;
} GpioPinRecord;

extern const GpioPinRecord gpio_pins[];
extern const size_t gpio_pins_count;

typedef enum {
    LightRed = (1 << 0),
    LightGreen = (1 << 1),
    LightBlue = (1 << 2),
    LightBacklight = (1 << 3),
} Light;
