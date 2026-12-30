#include <furi_hal_rtc.h>
#include <furi_hal_power.h>
#include <furi_hal_resources.h>
#include <furi_hal_version.h>
#include <furi_hal_usb.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define RTC_SETTINGS_PATH "/home/pi/flipperpi/int_root/.rtc_settings"

typedef struct {
    uint32_t flags;
    uint8_t time_fmt;
    uint8_t date_fmt;
    uint8_t units;
} RtcSettings;

static RtcSettings g_rtc = { 0, FuriHalRtcLocaleTimeFormat24h, FuriHalRtcLocaleDateFormatDMY, FuriHalRtcLocaleUnitsMetric };
static bool g_rtc_loaded = false;

static void rtc_load(void) {
    if (g_rtc_loaded) return;
    g_rtc_loaded = true;
    FILE* f = fopen(RTC_SETTINGS_PATH, "rb");
    if (f) {
        size_t n = fread(&g_rtc, 1, sizeof(g_rtc), f);
        (void)n;
        fclose(f);
    }
}

static void rtc_save(void) {
    FILE* f = fopen(RTC_SETTINGS_PATH, "wb");
    if (f) {
        fwrite(&g_rtc, 1, sizeof(g_rtc), f);
        fclose(f);
    }
}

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

static const GpioPin g_dummy_pin = { NULL, 0 };
const GpioPin gpio_ibutton = { NULL, 0 };
const GpioPin gpio_speaker = { NULL, 0 };
const GpioPin gpio_infrared_rx = { NULL, 0 };
const GpioPin gpio_infrared_tx = { NULL, 0 };
const GpioPin gpio_cc1101_g0 = { NULL, 0 };
const GpioPinRecord gpio_pins[] = {
    { &g_dummy_pin, "PA7",  0, false },
    { &g_dummy_pin, "PA6",  1, false },
    { &g_dummy_pin, "PA4",  2, false },
    { &g_dummy_pin, "PB3",  3, false },
    { &g_dummy_pin, "PB2",  4, false },
    { &g_dummy_pin, "PC3",  5, false },
    { &g_dummy_pin, "PC1",  6, false },
    { &g_dummy_pin, "PC0",  7, false },
};
const size_t gpio_pins_count = sizeof(gpio_pins) / sizeof(gpio_pins[0]);

FuriHalUsbInterface usb_hid = {0};
FuriHalUsbInterface usb_cdc_single = {0};
FuriHalUsbInterface usb_cdc_dual = {0};

bool furi_hal_rtc_is_flag_set(FuriHalRtcFlag flag) {
    rtc_load();
    return (g_rtc.flags & (uint32_t)flag) != 0;
}

void furi_hal_rtc_set_flag(FuriHalRtcFlag flag) {
    rtc_load();
    g_rtc.flags |= (uint32_t)flag;
    rtc_save();
}

void furi_hal_rtc_reset_flag(FuriHalRtcFlag flag) {
    rtc_load();
    g_rtc.flags &= ~(uint32_t)flag;
    rtc_save();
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
    rtc_load();
    return (FuriHalRtcLocaleTimeFormat)g_rtc.time_fmt;
}

void furi_hal_rtc_set_locale_timeformat(FuriHalRtcLocaleTimeFormat format) {
    rtc_load();
    g_rtc.time_fmt = (uint8_t)format;
    rtc_save();
}

FuriHalRtcLocaleDateFormat furi_hal_rtc_get_locale_dateformat(void) {
    rtc_load();
    return (FuriHalRtcLocaleDateFormat)g_rtc.date_fmt;
}

void furi_hal_rtc_set_locale_dateformat(FuriHalRtcLocaleDateFormat format) {
    rtc_load();
    g_rtc.date_fmt = (uint8_t)format;
    rtc_save();
}

FuriHalRtcLocaleUnits furi_hal_rtc_get_locale_units(void) {
    rtc_load();
    return (FuriHalRtcLocaleUnits)g_rtc.units;
}

void furi_hal_rtc_set_locale_units(FuriHalRtcLocaleUnits units) {
    rtc_load();
    g_rtc.units = (uint8_t)units;
    rtc_save();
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
