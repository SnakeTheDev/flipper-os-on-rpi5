#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct FuriHalSpiBusHandle FuriHalSpiBusHandle;
static inline bool furi_hal_spi_bus_handle_init(FuriHalSpiBusHandle* handle) { (void)handle; return true; }
static inline bool furi_hal_spi_bus_handle_deinit(FuriHalSpiBusHandle* handle) { (void)handle; return true; }
static inline void furi_hal_spi_acquire(FuriHalSpiBusHandle* handle) { (void)handle; }
static inline void furi_hal_spi_release(FuriHalSpiBusHandle* handle) { (void)handle; }
static inline bool furi_hal_spi_bus_tx(FuriHalSpiBusHandle* handle, const uint8_t* buffer, size_t size, uint32_t timeout) {
    (void)handle; (void)buffer; (void)size; (void)timeout; return true;
}
static inline bool furi_hal_spi_bus_rx(FuriHalSpiBusHandle* handle, uint8_t* buffer, size_t size, uint32_t timeout) {
    (void)handle; (void)buffer; (void)size; (void)timeout; return true;
}
