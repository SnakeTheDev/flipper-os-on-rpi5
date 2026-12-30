#pragma once
#include <furi_hal_gpio.h>
#include <furi_hal_resources.h>
#include <furi_hal_rtc.h>
#include <furi_hal_power.h>
#include <furi_hal_clock.h>
#include <furi_hal_version.h>
#include <furi_hal_spi.h>
#include <furi_hal_i2c.h>
#include <furi_hal_subghz.h>
#include <furi_hal_region.h>
#include <furi_hal_speaker.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_hid.h>
#include <furi_hal_nfc.h>

void furi_hal_power_suppress_charge_enter(void);
void furi_hal_power_suppress_charge_exit(void);
bool furi_hal_power_is_otg_enabled(void);

static inline uint32_t furi_hal_cortex_instructions_per_microsecond(void) { return 64; }
static inline void furi_hal_cortex_delay_us(uint32_t us) { (void)us; }
typedef struct { uint32_t start; uint32_t value; } FuriHalCortexTimer;
static inline FuriHalCortexTimer furi_hal_cortex_timer_get(uint32_t timeout_us) {
    FuriHalCortexTimer t = { 0, timeout_us * 64U };
    return t;
}
static inline bool furi_hal_cortex_timer_is_expired(FuriHalCortexTimer timer) { (void)timer; return true; }
static inline void furi_hal_cortex_timer_wait(FuriHalCortexTimer timer) { (void)timer; }
