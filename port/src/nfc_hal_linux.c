#include <furi_hal_nfc.h>
#include <furi/core/thread.h>
#include <furi/core/timer.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

/* Linux NFC HAL no-ops (ST25R3916/PN532 SPI hardware not attached on Pi 5).
 * Allows the REAL unmodified applications/main/nfc/ app (169 files + 90 lib/nfc files)
 * to run its exact 1:1 stock menus, scenes, views, protocol parsers, and file storage.
 */

FuriHalNfcError furi_hal_nfc_is_hal_ready(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_acquire(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_release(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_low_power_mode_start(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_low_power_mode_stop(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_set_mode(FuriHalNfcMode mode, FuriHalNfcTech tech) { (void)mode; (void)tech; return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_reset_mode(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_trx_reset(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_abort(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_event_start(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_poller_field_on(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_poller_tx(const uint8_t* tx_data, size_t tx_bits) { (void)tx_data; (void)tx_bits; return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_poller_rx(uint8_t* rx_data, size_t rx_capacity_bits, size_t* rx_bits) { (void)rx_data; (void)rx_capacity_bits; if(rx_bits) *rx_bits = 0; return FuriHalNfcErrorNone; }
FuriHalNfcEvent furi_hal_nfc_poller_wait_event(uint32_t timeout_ms) { (void)timeout_ms; return 0; }
FuriHalNfcError furi_hal_nfc_listener_enable_rx(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_listener_idle(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_listener_rx(uint8_t* rx_data, size_t rx_capacity_bits, size_t* rx_bits) { (void)rx_data; (void)rx_capacity_bits; if(rx_bits) *rx_bits = 0; return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_listener_sleep(void) { return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_listener_tx(const uint8_t* tx_data, size_t tx_bits) { (void)tx_data; (void)tx_bits; return FuriHalNfcErrorNone; }
FuriHalNfcEvent furi_hal_nfc_listener_wait_event(uint32_t timeout_ms) { (void)timeout_ms; return 0; }
FuriHalNfcError furi_hal_nfc_felica_listener_set_sensf_res_data(const uint8_t* idm, uint8_t idm_len, const uint8_t* pmm, uint8_t pmm_len, uint16_t sys_code) { (void)idm; (void)idm_len; (void)pmm; (void)pmm_len; (void)sys_code; return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_iso14443a_listener_set_col_res_data(uint8_t* uid, uint8_t uid_len, uint8_t* atqa, uint8_t sak) { (void)uid; (void)uid_len; (void)atqa; (void)sak; return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_iso14443a_listener_tx_custom_parity(const uint8_t* tx_data, const uint8_t* tx_parity, size_t tx_bits) { (void)tx_data; (void)tx_parity; (void)tx_bits; return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_iso14443a_poller_trx_short_frame(FuriHalNfcaShortFrame frame) { (void)frame; return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_iso14443a_poller_tx_custom_parity(const uint8_t* tx_data, size_t tx_bits) { (void)tx_data; (void)tx_bits; return FuriHalNfcErrorNone; }
FuriHalNfcError furi_hal_nfc_iso14443a_tx_sdd_frame(const uint8_t* tx_data, size_t tx_bits) { (void)tx_data; (void)tx_bits; return FuriHalNfcErrorNone; }
bool furi_hal_nfc_timer_block_tx_is_running(void) { return false; }
void furi_hal_nfc_timer_block_tx_start(uint32_t fc) { (void)fc; }
void furi_hal_nfc_timer_block_tx_start_us(uint32_t us) { (void)us; }
void furi_hal_nfc_timer_block_tx_stop(void) {}
void furi_hal_nfc_timer_fwt_start(uint32_t fc) { (void)fc; }
void furi_hal_nfc_timer_fwt_stop(void) {}

/* Plugin / composite API resolver no-ops (dynamic .fal supported_cards plugins not loaded on Linux) */
#include <storage/storage.h>
const void* firmware_api_interface = NULL;
const void* nfc_application_api_interface = NULL;
FS_Error storage_common_copy(Storage* storage, const char* old_path, const char* new_path) {
    if(!storage || !old_path || !new_path) return FSE_INVALID_PARAMETER;
    File* src = storage_file_alloc(storage);
    File* dst = storage_file_alloc(storage);
    FS_Error err = FSE_INTERNAL;
    if(storage_file_open(src, old_path, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_open(dst, new_path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        uint8_t buf[512];
        size_t n;
        err = FSE_OK;
        while((n = storage_file_read(src, buf, sizeof(buf))) > 0) {
            if(storage_file_write(dst, buf, n) != n) {
                err = FSE_INTERNAL;
                break;
            }
        }
    } else {
        err = storage_file_get_error(src) != FSE_OK ? storage_file_get_error(src) : storage_file_get_error(dst);
    }
    storage_file_close(src);
    storage_file_close(dst);
    storage_file_free(src);
    storage_file_free(dst);
    return err;
}
bool loader_enqueue_launch(void* loader, const char* name, const char* args, int flags) {
    (void)loader; (void)name; (void)args; (void)flags;
    return false;
}
void* loader_get_application_launch_path(void* loader) {
    (void)loader;
    return NULL;
}
void* composite_api_resolver_alloc(void) { return calloc(1, 16); }
void composite_api_resolver_free(void* r) { free(r); }
void composite_api_resolver_add(void* r, const void* api) { (void)r; (void)api; }
const void* composite_api_resolver_get(void* r) { (void)r; return NULL; }
void* flipper_application_alloc(void* storage, const void* api) { (void)storage; (void)api; return calloc(1, 16); }
void flipper_application_free(void* app) { free(app); }
bool flipper_application_is_plugin(const void* app) { (void)app; return false; }
int flipper_application_preload(void* app, const char* path) { (void)app; (void)path; return 1; }
int flipper_application_map_to_memory(void* app) { (void)app; return 1; }
const void* flipper_application_plugin_get_descriptor(void* app) { (void)app; return NULL; }

/* Thread / Timer configuration no-ops used by NFC worker */
void furi_thread_set_context(FuriThread* thread, void* context) { (void)thread; (void)context; }
void furi_thread_set_name(FuriThread* thread, const char* name) { (void)thread; (void)name; }
void furi_thread_set_priority(FuriThread* thread, FuriThreadPriority priority) { (void)thread; (void)priority; }
void furi_thread_set_stack_size(FuriThread* thread, size_t stack_size) { (void)thread; (void)stack_size; }
void furi_timer_set_thread_priority(FuriTimerThreadPriority priority) { (void)priority; }
