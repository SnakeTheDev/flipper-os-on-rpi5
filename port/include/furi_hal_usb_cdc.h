#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    CdcStateDisconnected = 0,
    CdcStateConnected,
} CdcState;

typedef struct {
    void (*tx_ep_callback)(void* context);
    void (*rx_ep_callback)(void* context);
    void (*state_callback)(void* context, CdcState state);
    void (*ctrl_line_callback)(void* context, uint8_t state);
    void (*config_callback)(void* context, void* config);
} CdcCallbacks;

static inline void furi_hal_cdc_set_callbacks(uint8_t if_num, CdcCallbacks* cb, void* ctx) { (void)if_num; (void)cb; (void)ctx; }
static inline void* furi_hal_cdc_get_port_settings(uint8_t if_num) { (void)if_num; return NULL; }
static inline uint8_t furi_hal_cdc_get_ctrl_line_state(uint8_t if_num) { (void)if_num; return 0; }
static inline void furi_hal_cdc_send(uint8_t if_num, uint8_t* buf, uint16_t len) { (void)if_num; (void)buf; (void)len; }
static inline int32_t furi_hal_cdc_receive(uint8_t if_num, uint8_t* buf, uint16_t max_len) { (void)if_num; (void)buf; (void)max_len; return 0; }
