#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define FURI_HAL_VERSION_NAME_LENGTH 8
#define FURI_HAL_VERSION_DEVICE_NAME_LENGTH 18
#define FURI_HAL_VERSION_ARRAY_NAME_LENGTH 9
#define FURI_HAL_BT_ADV_NAME_LENGTH 18

typedef enum {
    FuriHalVersionColorUnknown = 0,
    FuriHalVersionColorBlack = 1,
    FuriHalVersionColorWhite = 2,
} FuriHalVersionColor;

typedef enum {
    FuriHalVersionRegionUnknown = 0,
    FuriHalVersionRegionEuRu = 1,
    FuriHalVersionRegionUsCaAu = 2,
    FuriHalVersionRegionJp = 3,
} FuriHalVersionRegion;

static inline const char* furi_hal_version_get_name_ptr(void) { return "Pi0"; }
static inline const char* furi_hal_version_get_device_name_ptr(void) { return "Flipper Pi0"; }
static inline const char* furi_hal_version_get_model_name(void) { return "Flipper Zero"; }
static inline const char* furi_hal_version_get_model_code(void) { return "FZ.1-RPi5"; }
static inline const char* furi_hal_version_get_fcc_id(void) { return "RPI5-DEV"; }
static inline const char* furi_hal_version_get_ic_id(void) { return "RPI5-DEV"; }
static inline const char* furi_hal_version_get_mic_id(void) { return "RPI5-DEV"; }
static inline const char* furi_hal_version_get_ncc_id(void) { return "RPI5-DEV"; }
static inline const char* furi_hal_version_get_cmiit_id(void) { return "RPI5-DEV"; }
static inline const char* furi_hal_version_get_srrc_id(void) { return "RPI5-DEV"; }
static inline const uint8_t* furi_hal_version_uid(void) {
    static const uint8_t uid[8] = {0x52, 0x50, 0x49, 0x35, 0x00, 0x00, 0x00, 0x01};
    return uid;
}
static inline const uint8_t* furi_hal_version_get_ble_mac(void) {
    static const uint8_t mac[6] = {0x80, 0xE1, 0x26, 0x50, 0x69, 0x30};
    return mac;
}
static inline void furi_hal_bt_start_advertising(void) {}
static inline void furi_hal_bt_stop_advertising(void) {}
static inline bool furi_hal_bt_is_active(void) { return true; }
static inline bool furi_hal_bt_start_app(uint8_t mode, void* event_cb, void* context) { (void)mode; (void)event_cb; (void)context; return true; }
typedef struct Version Version;
typedef struct {
    uint8_t VersionMajor;
    uint8_t VersionMinor;
    uint8_t VersionSub;
    uint8_t VersionBranch;
    uint8_t VersionReleaseType;
    uint8_t StackType;
    const char* StackTypeString;
} BleGlueC2Info;
static inline const Version* furi_hal_version_get_firmware_version(void) { return NULL; }
static inline const BleGlueC2Info* ble_glue_get_c2_info(void) {
    static const BleGlueC2Info info = {1, 20, 0, 0, 0, 1, "BlueZ"};
    return &info;
}
static inline uint8_t furi_hal_version_get_hw_version(void) { return 12; }
static inline uint8_t furi_hal_version_get_hw_target(void) { return 7; }
static inline uint8_t furi_hal_version_get_hw_body(void) { return 9; }
static inline uint8_t furi_hal_version_get_hw_connect(void) { return 6; }
static inline const char* furi_hal_version_get_hw_region_name(void) { return "US"; }
static inline size_t furi_hal_version_uid_size(void) { return 8; }
static inline FuriHalVersionColor furi_hal_version_get_hw_color(void) { return FuriHalVersionColorWhite; }
static inline FuriHalVersionRegion furi_hal_version_get_hw_region(void) { return FuriHalVersionRegionUsCaAu; }
static inline bool furi_hal_version_do_i_belong_here(void) { return true; }
uint8_t version_get_target(const Version* v);
const char* furi_hal_region_get_name(void);
static inline void furi_hal_info_get_api_version(uint16_t* major, uint16_t* minor) {
    if (major) *major = 0;
    if (minor) *minor = 25;
}
