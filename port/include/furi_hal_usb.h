#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <usb.h>

typedef struct FuriHalUsbInterface {
    void (*init)(usbd_device* dev, struct FuriHalUsbInterface* intf);
    void (*deinit)(usbd_device* dev);
    void (*wakeup)(usbd_device* dev);
    void (*suspend)(usbd_device* dev);
    void* dev_descr;
    void* str_manuf_descr;
    void* str_prod_descr;
    void* str_serial_descr;
    void* cfg_descr;
} FuriHalUsbInterface;

static inline bool furi_hal_usb_is_locked(void) { return false; }
static inline void furi_hal_usb_unlock(void) {}
static inline void furi_hal_usb_lock(void) {}
static inline bool furi_hal_usb_set_config(FuriHalUsbInterface* new_if, void* ctx) { (void)new_if; (void)ctx; return true; }
static inline FuriHalUsbInterface* furi_hal_usb_get_config(void) { return NULL; }
static inline void furi_hal_usb_disable(void) {}
static inline void furi_hal_usb_enable(void) {}
static inline void furi_hal_usb_reinit(void) {}

extern FuriHalUsbInterface usb_hid;
extern FuriHalUsbInterface usb_hid_u2f;
extern FuriHalUsbInterface usb_cdc_single;
extern FuriHalUsbInterface usb_cdc_dual;
