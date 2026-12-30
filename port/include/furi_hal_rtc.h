#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <datetime/datetime.h>

typedef enum {
    FuriHalRtcFlagDebug = (1 << 0),
    FuriHalRtcFlagStealthMode = (1 << 1),
    FuriHalRtcFlagLock = (1 << 2),
    FuriHalRtcFlagHandOrient = (1 << 3),
    FuriHalRtcFlagStorageFormatInternal = (1 << 4),
} FuriHalRtcFlag;

typedef enum {
    FuriHalRtcLocaleUnitsMetric = 0,
    FuriHalRtcLocaleUnitsImperial,
} FuriHalRtcLocaleUnits;

typedef enum {
    FuriHalRtcLocaleTimeFormat24h = 0,
    FuriHalRtcLocaleTimeFormat12h,
} FuriHalRtcLocaleTimeFormat;

typedef enum {
    FuriHalRtcLocaleDateFormatDMY = 0,
    FuriHalRtcLocaleDateFormatMDY,
    FuriHalRtcLocaleDateFormatYMD,
} FuriHalRtcLocaleDateFormat;

bool furi_hal_rtc_is_flag_set(FuriHalRtcFlag flag);
void furi_hal_rtc_get_datetime(DateTime* datetime);
FuriHalRtcLocaleTimeFormat furi_hal_rtc_get_locale_timeformat(void);
FuriHalRtcLocaleDateFormat furi_hal_rtc_get_locale_dateformat(void);
typedef enum {
    FuriHalRtcBootModeNormal = 0,
    FuriHalRtcBootModeDfu,
    FuriHalRtcBootModePreUpdate,
    FuriHalRtcBootModePostUpdate,
} FuriHalRtcBootMode;

static inline FuriHalRtcBootMode furi_hal_rtc_get_boot_mode(void) { return FuriHalRtcBootModeNormal; }

typedef void (*FuriHalRtcAlarmCallback)(void* context);
static inline void furi_hal_rtc_set_alarm_callback(FuriHalRtcAlarmCallback cb, void* ctx) { (void)cb; (void)ctx; }
static inline void furi_hal_rtc_set_alarm(DateTime* datetime, bool enabled) { (void)datetime; (void)enabled; }
static inline bool furi_hal_rtc_get_alarm(DateTime* datetime) { (void)datetime; return false; }
static inline void furi_hal_rtc_set_datetime(DateTime* datetime) { (void)datetime; }
static inline void furi_hal_rtc_set_flag(FuriHalRtcFlag flag) { (void)flag; }
static inline void furi_hal_rtc_reset_flag(FuriHalRtcFlag flag) { (void)flag; }
static inline void furi_hal_rtc_reset_registers(void) {}
static inline void furi_hal_rtc_set_locale_timeformat(FuriHalRtcLocaleTimeFormat format) { (void)format; }
static inline void furi_hal_rtc_set_locale_dateformat(FuriHalRtcLocaleDateFormat format) { (void)format; }
static inline void furi_hal_rtc_set_locale_units(FuriHalRtcLocaleUnits units) { (void)units; }

FuriHalRtcLocaleUnits furi_hal_rtc_get_locale_units(void);
