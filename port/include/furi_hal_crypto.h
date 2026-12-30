#pragma once
#include <stdint.h>
#include <stdbool.h>

#define FURI_HAL_CRYPTO_ENCLAVE_UNIQUE_KEY_SLOT 1

static inline bool furi_hal_crypto_enclave_verify(uint8_t* keys_total, uint8_t* keys_valid) {
    if (keys_total) *keys_total = 10;
    if (keys_valid) *keys_valid = 10;
    return true;
}

static inline bool furi_hal_crypto_enclave_load_key(uint8_t slot, const uint8_t* iv) {
    (void)slot; (void)iv;
    return false;
}

static inline bool furi_hal_crypto_enclave_unload_key(uint8_t slot) {
    (void)slot;
    return true;
}

static inline bool furi_hal_crypto_enclave_ensure_key(uint8_t slot) {
    (void)slot;
    return false;
}

static inline bool furi_hal_crypto_decrypt(const uint8_t* input, uint8_t* output, size_t size) {
    (void)input; (void)output; (void)size;
    return false;
}

static inline bool furi_hal_crypto_encrypt(const uint8_t* input, uint8_t* output, size_t size) {
    (void)input; (void)output; (void)size;
    return false;
}
