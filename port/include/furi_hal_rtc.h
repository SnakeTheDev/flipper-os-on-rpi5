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
    FuriHalRtcFlagLegacySleep = (1 << 5),
    FuriHalRtcFlagDetailedFilename = (1 << 6),
} FuriHalRtcFlag;

typedef enum {
    FuriHalRtcLogDeviceUsart = 0,
    FuriHalRtcLogDeviceLpuart,
    FuriHalRtcLogDeviceNone,
} FuriHalRtcLogDevice;

typedef enum {
    FuriHalRtcLogBaudRate9600 = 0,
    FuriHalRtcLogBaudRate38400,
    FuriHalRtcLogBaudRate57600,
    FuriHalRtcLogBaudRate115200,
    FuriHalRtcLogBaudRate230400,
    FuriHalRtcLogBaudRate460800,
    FuriHalRtcLogBaudRate921600,
    FuriHalRtcLogBaudRate1843200,
} FuriHalRtcLogBaudRate;

typedef enum {
    FuriHalRtcHeapTrackModeNone = 0,
    FuriHalRtcHeapTrackModeMain,
    FuriHalRtcHeapTrackModeTree,
    FuriHalRtcHeapTrackModeAll,
} FuriHalRtcHeapTrackMode;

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
static inline void furi_hal_rtc_set_log_level(uint8_t level) { (void)level; }
static inline uint8_t furi_hal_rtc_get_log_level(void) { return 3; }
static inline void furi_hal_rtc_set_log_device(FuriHalRtcLogDevice d) { (void)d; }
static inline FuriHalRtcLogDevice furi_hal_rtc_get_log_device(void) { return FuriHalRtcLogDeviceUsart; }
static inline void furi_hal_rtc_set_log_baud_rate(FuriHalRtcLogBaudRate b) { (void)b; }
static inline FuriHalRtcLogBaudRate furi_hal_rtc_get_log_baud_rate(void) { return FuriHalRtcLogBaudRate115200; }
static inline void furi_hal_rtc_set_heap_track_mode(FuriHalRtcHeapTrackMode m) { (void)m; }
static inline FuriHalRtcHeapTrackMode furi_hal_rtc_get_heap_track_mode(void) { return FuriHalRtcHeapTrackModeNone; }
static inline void furi_hal_rtc_set_pin_fails(uint32_t fails) { (void)fails; }
static inline uint32_t furi_hal_rtc_get_pin_fails(void) { return 0; }
static inline void furi_hal_rtc_set_pin_value(uint32_t value) { (void)value; }
static inline uint32_t furi_hal_rtc_get_pin_value(void) { return 0; }
static inline uint32_t furi_hal_rtc_get_fault_data(void) { return 0; }
static inline void furi_hal_rtc_set_fault_data(uint32_t data) { (void)data; }

FuriHalRtcLocaleUnits furi_hal_rtc_get_locale_units(void);
