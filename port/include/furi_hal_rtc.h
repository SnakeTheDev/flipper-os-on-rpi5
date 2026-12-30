#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <datetime/datetime.h>

typedef enum {
    FuriHalRtcFlagDebug = (1 << 0),
    FuriHalRtcFlagStealthMode = (1 << 1),
    FuriHalRtcFlagLock = (1 << 2),
    FuriHalRtcFlagHandOrient = (1 << 3),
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

FuriHalRtcLocaleUnits furi_hal_rtc_get_locale_units(void);
