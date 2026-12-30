#pragma once
#include <stdint.h>
#include <stdbool.h>

static inline bool furi_hal_bt_is_active(void) { return true; }
static inline bool furi_hal_bt_is_alive(void) { return true; }
static inline bool furi_hal_bt_start_advertising(void) { return true; }
static inline void furi_hal_bt_stop_advertising(void) {}
