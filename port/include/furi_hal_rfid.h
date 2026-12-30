#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef void (*FuriHalRfidReadCaptureCallback)(bool level, uint32_t duration, void* context);
typedef struct { uint32_t duration; uint32_t pulse; } FuriHalRfidEmulateCallbackResult;

static inline void furi_hal_rfid_init(void) {}
static inline void furi_hal_rfid_pins_read(void) {}
static inline void furi_hal_rfid_pins_emulate(void) {}
static inline void furi_hal_rfid_pins_reset(void) {}
static inline void furi_hal_rfid_tim_read_start(float freq, float duty_cycle) { (void)freq; (void)duty_cycle; }
static inline void furi_hal_rfid_tim_read_stop(void) {}
static inline void furi_hal_rfid_tim_read_capture_start(FuriHalRfidReadCaptureCallback cb, void* ctx) { (void)cb; (void)ctx; }
static inline void furi_hal_rfid_tim_read_capture_stop(void) {}
static inline void furi_hal_rfid_tim_emulate_start(float freq) { (void)freq; }
static inline void furi_hal_rfid_tim_emulate_stop(void) {}
static inline void furi_hal_rfid_tim_reset(void) {}
static inline void furi_hal_rfid_field_detect_start(void) {}
static inline void furi_hal_rfid_field_detect_stop(void) {}
static inline bool furi_hal_rfid_field_is_present(uint32_t* freq) { if (freq) *freq = 0; return false; }
static inline void furi_hal_rfid_comp_start(void) {}
static inline void furi_hal_rfid_comp_stop(void) {}
static inline void furi_hal_rfid_comp_set_callback(void* cb, void* ctx) { (void)cb; (void)ctx; }
static inline bool furi_hal_rfid_is_field_detected(void) { return false; }
static inline void furi_hal_rfid_set_read_period(uint32_t period) { (void)period; }
static inline void furi_hal_rfid_set_read_pulse(uint32_t pulse) { (void)pulse; }
static inline void furi_hal_rfid_change_read_config(float freq, float duty_cycle) { (void)freq; (void)duty_cycle; }
static inline void furi_hal_rfid_tim_read_continue(void) {}
static inline void furi_hal_rfid_tim_read_pause(void) {}
static inline void furi_hal_rfid_tim_read_tx(uint32_t duration, uint32_t pulse) { (void)duration; (void)pulse; }
static inline void furi_hal_rfid_pin_pull_pulldown(void) {}
static inline void furi_hal_rfid_pin_pull_none(void) {}
static inline void furi_hal_rfid_pin_pull_release(void) {}
