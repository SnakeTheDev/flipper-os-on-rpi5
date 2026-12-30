#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct { uint32_t CYCCNT; } FuriHalDummyDwt;
static FuriHalDummyDwt g_flipperpi_dwt;
#ifndef DWT
#define DWT (&g_flipperpi_dwt)
#endif

static inline void furi_hal_ibutton_start_drive(void) {}
static inline void furi_hal_ibutton_start_interrupt(void) {}
static inline void furi_hal_ibutton_stop(void) {}
static inline void furi_hal_ibutton_pin_configure(void) {}
static inline void furi_hal_ibutton_pin_reset(void) {}
static inline void furi_hal_ibutton_pin_write(bool level) { (void)level; }
static inline bool furi_hal_ibutton_pin_read(void) { return true; }
static inline void furi_hal_ibutton_pin_high(void) {}
static inline void furi_hal_ibutton_pin_low(void) {}
static inline void furi_hal_ibutton_emulate_set_callback(void* cb, void* ctx) { (void)cb; (void)ctx; }
static inline void furi_hal_ibutton_emulate_set_next(uint32_t period) { (void)period; }
static inline void furi_hal_ibutton_emulate_start(uint32_t period, void* cb, void* ctx) { (void)period; (void)cb; (void)ctx; }
static inline void furi_hal_ibutton_emulate_stop(void) {}
