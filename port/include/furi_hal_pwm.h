#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    FuriHalPwmOutputIdTim1PA7 = 0,
    FuriHalPwmOutputIdLptim2PA4,
} FuriHalPwmOutputId;

static inline void furi_hal_pwm_start(FuriHalPwmOutputId channel, uint32_t freq, uint8_t duty) {
    (void)channel; (void)freq; (void)duty;
}
static inline void furi_hal_pwm_stop(FuriHalPwmOutputId channel) { (void)channel; }
static inline bool furi_hal_pwm_is_running(FuriHalPwmOutputId channel) { (void)channel; return false; }
