#include <furi_hal_subghz.h>
#include <furi_hal_region.h>
#include <furi_hal_resources.h>
#include <furi_hal_power.h>
#include <furi_hal_speaker.h>
#include <furi_hal_spi.h>
#include <string.h>

/* Linux Sub-GHz HAL backend for FlipperPi.
 * Allows the REAL unmodified applications/main/subghz/ app to run 1:1.
 * - Frequency validity covers Flipper's standard bands (300-348, 387-464, 779-928 MHz).
 * - TX operations cleanly no-op without altering the stock UI.
 * - RX/RSSI hooks into the attached RTL-SDR Blog V4 (0bda:2838) when present.
 */

static uint32_t g_subghz_freq = 433920000u;
static FuriHalSubGhzPath g_subghz_path = FuriHalSubGhzPathIsolate;
static volatile bool g_async_rx_active = false;
static FuriHalSubGhzCaptureCallback g_async_rx_cb = NULL;
static void* g_async_rx_ctx = NULL;
static int g_last_sdr_rx_count = 0;

/* Real RTL-SDR Blog V4 (0bda:2838) receive-only backend from subghz_sdr.c */
extern void subghz_sdr_start(int freq_idx);
extern void subghz_sdr_stop(void);
extern void subghz_sdr_set_freq(int freq_idx);
extern void subghz_sdr_get_status(int* rx_count, char* model_out, size_t model_sz);

static int freq_to_sdr_idx(uint32_t hz) {
    if(hz >= 300000000u && hz <= 350000000u) return 1; /* 315.00 MHz */
    if(hz >= 840000000u && hz <= 890000000u) return 2; /* 868.35 MHz */
    if(hz >= 890000000u && hz <= 940000000u) return 3; /* 915.00 MHz */
    return 0; /* 433.92 MHz */
}

/* SPI handle placeholder for CC1101 internal device */
const FuriHalSpiBusHandle furi_hal_spi_bus_handle_subghz = {0};

void furi_hal_subghz_set_async_mirror_pin(const GpioPin* pin) { (void)pin; }
const GpioPin* furi_hal_subghz_get_data_gpio(void) { return &gpio_speaker; }
void furi_hal_subghz_init(void) {}
void furi_hal_subghz_sleep(void) { g_async_rx_active = false; }
void furi_hal_subghz_dump_state(void) {}
void furi_hal_subghz_load_custom_preset(const uint8_t* preset_data) { (void)preset_data; }
void furi_hal_subghz_load_registers(const uint8_t* data) { (void)data; }
void furi_hal_subghz_load_patable(const uint8_t data[8]) { (void)data; }
void furi_hal_subghz_write_packet(const uint8_t* data, uint8_t size) { (void)data; (void)size; }
bool furi_hal_subghz_rx_pipe_not_empty(void) { return false; }
bool furi_hal_subghz_is_rx_data_crc_valid(void) { return false; }
void furi_hal_subghz_read_packet(uint8_t* data, uint8_t* size) {
    (void)data;
    if(size) *size = 0;
}
void furi_hal_subghz_flush_rx(void) {}
void furi_hal_subghz_flush_tx(void) {}
void furi_hal_subghz_shutdown(void) { g_async_rx_active = false; }
void furi_hal_subghz_reset(void) { g_async_rx_active = false; }
void furi_hal_subghz_idle(void) { g_async_rx_active = false; }
void furi_hal_subghz_rx(void) {}

/* TX cleanly no-ops on receive-only RTL-SDR hardware */
bool furi_hal_subghz_tx(void) { return false; }

float furi_hal_subghz_get_rssi(void) {
    int rx = 0;
    char model[32];
    subghz_sdr_get_status(&rx, model, sizeof(model));
    if(rx > g_last_sdr_rx_count) {
        g_last_sdr_rx_count = rx;
        return -42.0f; /* Active signal decoded by rtl_433 */
    }
    return -94.0f;
}
uint8_t furi_hal_subghz_get_lqi(void) { return 0; }

bool furi_hal_subghz_is_frequency_valid(uint32_t value) {
    return (value >= 300000000u && value <= 348000000u) ||
           (value >= 387000000u && value <= 464000000u) ||
           (value >= 779000000u && value <= 928000000u);
}

uint32_t furi_hal_subghz_set_frequency_and_path(uint32_t value) {
    g_subghz_freq = value;
    if(value >= 300000000u && value <= 348000000u) {
        g_subghz_path = FuriHalSubGhzPath315;
    } else if(value >= 387000000u && value <= 464000000u) {
        g_subghz_path = FuriHalSubGhzPath433;
    } else {
        g_subghz_path = FuriHalSubGhzPath868;
    }
    if(g_async_rx_active) subghz_sdr_set_freq(freq_to_sdr_idx(value));
    return g_subghz_freq;
}

uint32_t furi_hal_subghz_set_frequency(uint32_t value) {
    g_subghz_freq = value;
    if(g_async_rx_active) subghz_sdr_set_freq(freq_to_sdr_idx(value));
    return g_subghz_freq;
}

void furi_hal_subghz_set_path(FuriHalSubGhzPath path) { g_subghz_path = path; }

void furi_hal_subghz_start_async_rx(FuriHalSubGhzCaptureCallback callback, void* context) {
    g_async_rx_cb = callback;
    g_async_rx_ctx = context;
    g_async_rx_active = true;
    subghz_sdr_start(freq_to_sdr_idx(g_subghz_freq));
}

void furi_hal_subghz_stop_async_rx(void) {
    g_async_rx_active = false;
    g_async_rx_cb = NULL;
    g_async_rx_ctx = NULL;
    subghz_sdr_stop();
}

bool furi_hal_subghz_start_async_tx(FuriHalSubGhzAsyncTxCallback callback, void* context) {
    (void)callback;
    (void)context;
    return false;
}

bool furi_hal_subghz_is_async_tx_complete(void) { return true; }
void furi_hal_subghz_stop_async_tx(void) {}

/* Supporting HAL stubs required by unmodified Sub-GHz */
bool furi_hal_region_is_provisioned(void) { return true; }
bool furi_hal_region_is_frequency_allowed(uint32_t frequency) {
    return furi_hal_subghz_is_frequency_valid(frequency);
}
const FuriHalRegion* furi_hal_region_get(void) { return NULL; }

void furi_hal_power_suppress_charge_enter(void) {}
void furi_hal_power_suppress_charge_exit(void) {}
bool furi_hal_power_is_otg_enabled(void) { return false; }

bool furi_hal_speaker_acquire(uint32_t timeout) { (void)timeout; return true; }
void furi_hal_speaker_release(void) {}
bool furi_hal_speaker_is_mine(void) { return true; }
void furi_hal_speaker_start(float frequency, float volume) { (void)frequency; (void)volume; }
void furi_hal_speaker_stop(void) {}
void furi_hal_speaker_set_volume(float volume) { (void)volume; }

/* Portable C replacement for subghz_keystore.c (upstream contains ARMv7-M ldrd/uadd8 asm). */
#include <lib/subghz/subghz_keystore.h>
struct SubGhzKeystore {
    SubGhzKeyArray_t data;
};
SubGhzKeystore* subghz_keystore_alloc(void) {
    SubGhzKeystore* instance = malloc(sizeof(SubGhzKeystore));
    SubGhzKeyArray_init(instance->data);
    return instance;
}
void subghz_keystore_free(SubGhzKeystore* instance) {
    if(!instance) return;
    SubGhzKeyArray_clear(instance->data);
    free(instance);
}
bool subghz_keystore_load(SubGhzKeystore* instance, const char* filename) {
    (void)instance; (void)filename;
    return false;
}
bool subghz_keystore_save(SubGhzKeystore* instance, const char* filename, uint8_t* iv) {
    (void)instance; (void)filename; (void)iv;
    return false;
}
SubGhzKeyArray_t* subghz_keystore_get_data(SubGhzKeystore* instance) {
    return &instance->data;
}
bool subghz_keystore_raw_encrypted_save(const char* in, const char* out, uint8_t* iv) {
    (void)in; (void)out; (void)iv;
    return false;
}
bool subghz_keystore_raw_get_data(const char* file_name, size_t offset, uint8_t* data, size_t len) {
    (void)file_name; (void)offset;
    if(data && len) memset(data, 0, len);
    return false;
}

/* Additional Linux helpers required by unmodified Sub-GHz */
#include <math.h>
bool float_is_equal(float a, float b) { return fabsf(a - b) < 1e-5f; }
size_t memmgr_get_free_heap(void) { return 64u * 1024u * 1024u; }

/* CC1101 register-level no-ops (receive-only RTL-SDR used instead of CC1101 SPI) */
void cc1101_flush_rx(const void* h) { (void)h; }
void cc1101_flush_tx(const void* h) { (void)h; }
void cc1101_write_reg(const void* h, uint8_t reg, uint8_t data) { (void)h; (void)reg; (void)data; }
void cc1101_switch_to_idle(const void* h) { (void)h; }
uint32_t cc1101_set_frequency(const void* h, uint32_t value) { (void)h; g_subghz_freq = value; return value; }
void cc1101_calibrate(const void* h) { (void)h; }
bool cc1101_wait_status_state(const void* h, uint8_t state, uint32_t timeout_us) { (void)h; (void)state; (void)timeout_us; return true; }
void cc1101_switch_to_rx(const void* h) { (void)h; }

/* Sub-GHz device registry shim (returns built-in cc1101_int device) */
extern const void* subghz_device_cc1101_int_get(void);
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
static bool g_subghz_reg_valid = false;
bool subghz_device_registry_is_valid(void) { return g_subghz_reg_valid; }
void subghz_device_registry_init(void) { g_subghz_reg_valid = true; }
void subghz_device_registry_deinit(void) { g_subghz_reg_valid = false; }
const void* subghz_device_registry_get_by_name(const char* name) {
    (void)name;
    return &subghz_device_cc1101_int;
}
