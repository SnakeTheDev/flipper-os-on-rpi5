#pragma once
#include <stdint.h>
#include <stdbool.h>

uint8_t furi_hal_power_get_pct(void);
bool furi_hal_power_is_charging(void);
bool furi_hal_power_is_charging_done(void);
float furi_hal_power_get_battery_temperature(int temp_sensor);
