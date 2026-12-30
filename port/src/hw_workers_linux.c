#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <storage/storage.h>
#include <furi/core/common_defines.h>
#include <furi/core/stream_buffer.h>

/* ---------- Linux no-op hardware workers for stock Flipper apps ----------
 * These allow the REAL unmodified Flipper Zero apps (iButton, 125 kHz RFID, etc.)
 * to compile and run their exact 1:1 stock menus, scenes, views, protocol parsers,
 * and file save/load logic on a Raspberry Pi 5 without physical STM32 radio/coil hardware.
 */

/* iButton worker (physical 1-Wire probe not attached) */
void* ibutton_worker_alloc(void* protocols) { (void)protocols; return calloc(1, 16); }
void ibutton_worker_free(void* worker) { free(worker); }
void ibutton_worker_start_thread(void* worker) { (void)worker; }
void ibutton_worker_stop_thread(void* worker) { (void)worker; }
void ibutton_worker_stop(void* worker) { (void)worker; }
void ibutton_worker_read_set_callback(void* w, void* cb, void* ctx) { (void)w; (void)cb; (void)ctx; }
void ibutton_worker_read_start(void* w, void* key) { (void)w; (void)key; }
void ibutton_worker_emulate_set_callback(void* w, void* cb, void* ctx) { (void)w; (void)cb; (void)ctx; }
void ibutton_worker_emulate_start(void* w, void* key) { (void)w; (void)key; }
void ibutton_worker_write_set_callback(void* w, void* cb, void* ctx) { (void)w; (void)cb; (void)ctx; }
void ibutton_worker_write_copy_start(void* w, void* key) { (void)w; (void)key; }
void ibutton_worker_write_id_start(void* w, void* key) { (void)w; (void)key; }

/* 125 kHz RFID worker (physical 125 kHz coil not attached) */
void* lfrfid_worker_alloc(void* dict) { (void)dict; return calloc(1, 16); }
void lfrfid_worker_free(void* worker) { free(worker); }
void lfrfid_worker_start_thread(void* worker) { (void)worker; }
void lfrfid_worker_stop_thread(void* worker) { (void)worker; }
void lfrfid_worker_stop(void* worker) { (void)worker; }
void lfrfid_worker_read_start(void* w, int type, void* cb, void* ctx) { (void)w; (void)type; (void)cb; (void)ctx; }
void lfrfid_worker_read_raw_start(void* w, const char* path, int type, void* cb, void* ctx) { (void)w; (void)path; (void)type; (void)cb; (void)ctx; }
void lfrfid_worker_emulate_start(void* w, int protocol) { (void)w; (void)protocol; }
void lfrfid_worker_write_start(void* w, int protocol, void* cb, void* ctx) { (void)w; (void)protocol; (void)cb; (void)ctx; }

/* RPC app system helpers */
void rpc_system_app_set_callback(void* ctx, void* cb, void* arg) { (void)ctx; (void)cb; (void)arg; }
void rpc_system_app_send_started(void* ctx) { (void)ctx; }
void rpc_system_app_send_exited(void* ctx) { (void)ctx; }
void rpc_system_app_confirm(void* ctx, int cmd, bool res) { (void)ctx; (void)cmd; (void)res; }
void rpc_system_app_set_error_code(void* ctx, uint32_t code) { (void)ctx; (void)code; }
void rpc_system_app_set_error_text(void* ctx, const char* text) { (void)ctx; (void)text; }

/* 1-Wire host/slave stubs for pure-C Dallas iButton protocol group */
void* onewire_host_alloc(const void* gpio_pin) { (void)gpio_pin; return calloc(1, 16); }
void onewire_host_free(void* host) { free(host); }
void onewire_host_start(void* host) { (void)host; }
void onewire_host_stop(void* host) { (void)host; }
bool onewire_host_reset(void* host) { (void)host; return false; }
void onewire_host_write(void* host, uint8_t value) { (void)host; (void)value; }
void onewire_host_write_bytes(void* host, const uint8_t* buf, size_t count) { (void)host; (void)buf; (void)count; }
uint8_t onewire_host_read(void* host) { (void)host; return 0; }
void onewire_host_read_bytes(void* host, uint8_t* buf, size_t count) { (void)host; (void)buf; (void)count; }
bool onewire_host_search(void* host, uint8_t* new_addr, int mode) { (void)host; (void)new_addr; (void)mode; return false; }
void onewire_host_reset_search(void* host) { (void)host; }
void onewire_host_target_search(void* host, uint8_t family_code) { (void)host; (void)family_code; }
void* onewire_slave_alloc(const void* gpio_pin) { (void)gpio_pin; return calloc(1, 16); }
void onewire_slave_free(void* slave) { free(slave); }
void onewire_slave_start(void* slave) { (void)slave; }
void onewire_slave_stop(void* slave) { (void)slave; }
void onewire_slave_set_reset_callback(void* s, void* cb, void* ctx) { (void)s; (void)cb; (void)ctx; }
void onewire_slave_set_command_callback(void* s, void* cb, void* ctx) { (void)s; (void)cb; (void)ctx; }
void onewire_slave_set_overdrive(void* s, bool od) { (void)s; (void)od; }
bool onewire_slave_send(void* s, const uint8_t* data, size_t len) { (void)s; (void)data; (void)len; return false; }
bool onewire_slave_receive(void* s, uint8_t* data, size_t len) { (void)s; (void)data; (void)len; return false; }
void* maxim_crc8(const uint8_t* data, uint8_t len, uint8_t crc) { (void)data; (void)len; return (void*)(uintptr_t)crc; }
void onewire_host_set_timings_default(void* host) { (void)host; }
void onewire_host_set_timings_tm01x(void* host) { (void)host; }
void onewire_host_write_bit(void* host, bool value) { (void)host; (void)value; }
bool onewire_host_read_bit(void* host) { (void)host; return true; }
void onewire_host_set_overdrive(void* host, bool od) { (void)host; (void)od; }
bool onewire_slave_send_bit(void* s, bool bit) { (void)s; (void)bit; return false; }
bool onewire_slave_receive_bit(void* s) { (void)s; return true; }

/* Critical section & stream buffer stubs for hardware-less Linux workers */
__FuriCriticalInfo __furi_critical_enter(void) {
    __FuriCriticalInfo info = {0};
    return info;
}
void __furi_critical_exit(__FuriCriticalInfo info) { (void)info; }
FuriStreamBuffer* furi_stream_buffer_alloc(size_t size, size_t trigger_level) {
    (void)size; (void)trigger_level;
    return (FuriStreamBuffer*)calloc(1, 16);
}
void furi_stream_buffer_free(FuriStreamBuffer* stream_buffer) { free(stream_buffer); }
size_t furi_stream_buffer_send(FuriStreamBuffer* stream_buffer, const void* tx_data, size_t length, uint32_t timeout) {
    (void)stream_buffer; (void)tx_data; (void)length; (void)timeout;
    return 0;
}
size_t furi_stream_buffer_receive(FuriStreamBuffer* stream_buffer, void* rx_data, size_t length, uint32_t timeout) {
    (void)stream_buffer; (void)rx_data; (void)length; (void)timeout;
    return 0;
}
size_t furi_stream_buffer_spaces_available(FuriStreamBuffer* stream_buffer) {
    (void)stream_buffer;
    return 1024;
}
FuriStatus furi_stream_buffer_reset(FuriStreamBuffer* stream_buffer) {
    (void)stream_buffer;
    return FuriStatusOk;
}
bool furi_stream_buffer_is_full(FuriStreamBuffer* stream_buffer) {
    (void)stream_buffer;
    return false;
}
bool furi_stream_set_trigger_level(FuriStreamBuffer* stream_buffer, size_t trigger_level) {
    (void)stream_buffer; (void)trigger_level;
    return true;
}
uint32_t furi_thread_flags_get(void) { return 0; }
void furi_thread_set_callback(FuriThread* thread, FuriThreadCallback callback) { (void)thread; (void)callback; }
int32_t furi_thread_get_return_code(FuriThread* thread) { (void)thread; return 0; }

/* Infrared HAL no-ops (receive/transmit IR diode not populated on Pi 5) */
bool furi_hal_infrared_is_busy(void) { return false; }
int furi_hal_infrared_detect_tx_output(void) { return 0; }
void furi_hal_infrared_set_tx_output(int pin) { (void)pin; }
void furi_hal_infrared_async_rx_start(void) {}
void furi_hal_infrared_async_rx_stop(void) {}
void furi_hal_infrared_async_rx_set_capture_isr_callback(void* cb, void* ctx) { (void)cb; (void)ctx; }
void furi_hal_infrared_async_rx_set_timeout_isr_callback(void* cb, void* ctx) { (void)cb; (void)ctx; }
void furi_hal_infrared_async_rx_set_timeout(uint32_t timeout_us) { (void)timeout_us; }
void furi_hal_infrared_async_tx_start(uint32_t freq, float duty_cycle) { (void)freq; (void)duty_cycle; }
void furi_hal_infrared_async_tx_stop(void) {}
void furi_hal_infrared_async_tx_wait_termination(void) {}
void furi_hal_infrared_async_tx_set_data_isr_callback(void* cb, void* ctx) { (void)cb; (void)ctx; }
void furi_hal_infrared_async_tx_set_signal_sent_isr_callback(void* cb, void* ctx) { (void)cb; (void)ctx; }

/* USB HID / BLE HID / U2F gadget no-ops (Pi 5 runs in host mode without dwc2 gadget) */
const struct { int dummy; } usb_hid_u2f = {0};
const struct { int dummy; } ble_profile_hid = {0};
bool furi_hal_hid_is_connected(void) { return false; }
bool furi_hal_hid_kb_press(uint16_t button) { (void)button; return true; }
bool furi_hal_hid_kb_release(uint16_t button) { (void)button; return true; }
bool furi_hal_hid_kb_release_all(void) { return true; }
bool furi_hal_hid_mouse_press(uint8_t button) { (void)button; return true; }
bool furi_hal_hid_mouse_release(uint8_t button) { (void)button; return true; }
bool furi_hal_hid_mouse_move(int8_t dx, int8_t dy) { (void)dx; (void)dy; return true; }
bool furi_hal_hid_mouse_scroll(int8_t delta) { (void)delta; return true; }
bool furi_hal_hid_consumer_key_press(uint16_t button) { (void)button; return true; }
bool furi_hal_hid_consumer_key_release(uint16_t button) { (void)button; return true; }
bool furi_hal_hid_consumer_key_release_all(void) { return true; }
uint8_t furi_hal_hid_get_led_state(void) { return 0; }
void furi_hal_hid_set_state_callback(void* cb, void* ctx) { (void)cb; (void)ctx; }
void furi_hal_hid_u2f_set_callback(void* cb, void* ctx) { (void)cb; (void)ctx; }
void furi_hal_hid_u2f_send_response(uint8_t* data, uint32_t len) { (void)data; (void)len; }
uint32_t furi_hal_hid_u2f_get_request(uint8_t* data) { (void)data; return 0; }
void furi_hal_hid_u2f_set_state_callback(void* cb, void* ctx) { (void)cb; (void)ctx; }
bool furi_hal_hid_u2f_is_connected(void) { return false; }

/* BLE HID profile & BT service no-ops for Bad USB */
void bt_disconnect(void* bt) { (void)bt; }
void bt_keys_storage_set_storage_path(void* bt, const char* path) { (void)bt; (void)path; }
void bt_keys_storage_set_default_path(void* bt) { (void)bt; }
void* bt_profile_start(void* bt, const void* profile, void* params) { (void)bt; (void)profile; (void)params; return NULL; }
bool bt_profile_restore_default(void* bt) { (void)bt; return true; }
void bt_set_status_changed_callback(void* bt, void* cb, void* ctx) { (void)bt; (void)cb; (void)ctx; }
void bt_forget_bonded_devices(void* bt) { (void)bt; }
bool ble_profile_hid_kb_press(void* p, uint16_t b) { (void)p; (void)b; return true; }
bool ble_profile_hid_kb_release(void* p, uint16_t b) { (void)p; (void)b; return true; }
bool ble_profile_hid_kb_release_all(void* p) { (void)p; return true; }
bool ble_profile_hid_mouse_press(void* p, uint8_t b) { (void)p; (void)b; return true; }
bool ble_profile_hid_mouse_release(void* p, uint8_t b) { (void)p; (void)b; return true; }
bool ble_profile_hid_mouse_release_all(void* p) { (void)p; return true; }
bool ble_profile_hid_mouse_scroll(void* p, int8_t d) { (void)p; (void)d; return true; }
bool ble_profile_hid_mouse_move(void* p, int8_t dx, int8_t dy) { (void)p; (void)dx; (void)dy; return true; }
bool ble_profile_hid_consumer_key_press(void* p, uint16_t b) { (void)p; (void)b; return true; }
bool ble_profile_hid_consumer_key_release(void* p, uint16_t b) { (void)p; (void)b; return true; }
bool ble_profile_hid_consumer_key_release_all(void* p) { (void)p; return true; }

/* Storage convenience helpers */
bool storage_simply_mkdir(Storage* storage, const char* path) {
    FS_Error err = storage_common_mkdir(storage, path);
    return (err == FSE_OK || err == FSE_EXIST);
}
bool storage_simply_remove(Storage* storage, const char* path) {
    FS_Error err = storage_common_remove(storage, path);
    return (err == FSE_OK || err == FSE_NOT_EXIST);
}
