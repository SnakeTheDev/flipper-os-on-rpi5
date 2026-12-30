#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct FuriHalI2cBusHandle FuriHalI2cBusHandle;
static inline void furi_hal_i2c_acquire(FuriHalI2cBusHandle* handle) { (void)handle; }
static inline void furi_hal_i2c_release(FuriHalI2cBusHandle* handle) { (void)handle; }
static inline bool furi_hal_i2c_tx(FuriHalI2cBusHandle* handle, uint8_t address, const uint8_t* data, size_t size, uint32_t timeout) {
    (void)handle; (void)address; (void)data; (void)size; (void)timeout; return false;
}
static inline bool furi_hal_i2c_rx(FuriHalI2cBusHandle* handle, uint8_t address, uint8_t* data, size_t size, uint32_t timeout) {
    (void)handle; (void)address; (void)data; (void)size; (void)timeout; return false;
}
