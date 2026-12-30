#include <furi_hal_rtc.h>
#include <furi_hal_power.h>
#include <furi_hal_resources.h>
#include <furi_hal_version.h>
#include <stdio.h>
#include <time.h>

/* Clean hardware abstraction boundary for future bare-metal Pi 5 (BCM2712/RP1). */

const InputPin input_pins[] = {
    { NULL, InputKeyUp,    true, "Up" },
    { NULL, InputKeyDown,  true, "Down" },
    { NULL, InputKeyRight, true, "Right" },
    { NULL, InputKeyLeft,  true, "Left" },
    { NULL, InputKeyOk,    true, "OK" },
    { NULL, InputKeyBack,  true, "Back" },
};
const size_t input_pins_count = sizeof(input_pins) / sizeof(input_pins[0]);

bool furi_hal_rtc_is_flag_set(FuriHalRtcFlag flag) {
    (void)flag;
    return false;
}

void furi_hal_rtc_get_datetime(DateTime* datetime) {
    if (!datetime) return;
    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    if (!tm_info) return;
    datetime->hour = (uint8_t)tm_info->tm_hour;
    datetime->minute = (uint8_t)tm_info->tm_min;
    datetime->second = (uint8_t)tm_info->tm_sec;
    datetime->day = (uint8_t)tm_info->tm_mday;
    datetime->month = (uint8_t)(tm_info->tm_mon + 1);
    datetime->year = (uint16_t)(tm_info->tm_year + 1900);
    datetime->weekday = (uint8_t)(tm_info->tm_wday == 0 ? 7 : tm_info->tm_wday);
}

FuriHalRtcLocaleTimeFormat furi_hal_rtc_get_locale_timeformat(void) {
    return FuriHalRtcLocaleTimeFormat24h;
}

FuriHalRtcLocaleDateFormat furi_hal_rtc_get_locale_dateformat(void) {
    return FuriHalRtcLocaleDateFormatDMY;
}

FuriHalRtcLocaleUnits furi_hal_rtc_get_locale_units(void) {
    return FuriHalRtcLocaleUnitsMetric;
}

uint8_t furi_hal_power_get_pct(void) {
    return 100;
}

bool furi_hal_power_is_charging(void) {
    return false;
}

bool furi_hal_power_is_charging_done(void) {
    return true;
}

float furi_hal_power_get_battery_temperature(int temp_sensor) {
    (void)temp_sensor;
    FILE* f = fopen("/sys/class/thermal/thermal_zone0/temp", "r");
    if (!f) return 0.0f;
    int millic = 0;
    if (fscanf(f, "%d", &millic) != 1) millic = 0;
    fclose(f);
    return (float)millic / 1000.0f;
}

float furi_hal_power_get_cpu_temp(void) {
    return furi_hal_power_get_battery_temperature(0);
}

/* Fallback compression stub if heatshrink source isn't linked (Flipper assets_icons uses heatshrink). */
void furi_hal_compress_icon_decode(const uint8_t* input, uint8_t* output) {
    (void)input; (void)output;
}
