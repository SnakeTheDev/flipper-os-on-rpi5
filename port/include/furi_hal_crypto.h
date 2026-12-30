#pragma once
#include <stdint.h>
#include <stdbool.h>

static inline bool furi_hal_crypto_enclave_verify(uint8_t* keys_total, uint8_t* keys_valid) {
    if (keys_total) *keys_total = 10;
    if (keys_valid) *keys_valid = 10;
    return true;
}
