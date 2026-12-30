#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    FuriStatusOk = 0,
    FuriStatusError = -1,
    FuriStatusErrorTimeout = -2,
} FuriStatus;

typedef enum {
    InputKeyUp = 0,
    InputKeyDown,
    InputKeyRight,
    InputKeyLeft,
    InputKeyOk,
    InputKeyBack,
} InputKey;

typedef enum {
    InputTypePress = 0,
    InputTypeRelease,
    InputTypeShort,
    InputTypeLong,
    InputTypeRepeat,
} InputType;

typedef struct {
    InputKey key;
    InputType type;
} InputEvent;

typedef struct FuriMutex FuriMutex;
typedef struct FuriMessageQueue FuriMessageQueue;
typedef struct FuriThread FuriThread;
typedef int32_t (*FuriThreadCallback)(void* context);

FuriMutex* furi_mutex_alloc(void);
void furi_mutex_free(FuriMutex* mutex);
FuriStatus furi_mutex_acquire(FuriMutex* mutex);
FuriStatus furi_mutex_release(FuriMutex* mutex);

FuriMessageQueue* furi_message_queue_alloc(uint32_t msg_count, uint32_t msg_size);
void furi_message_queue_free(FuriMessageQueue* mq);
FuriStatus furi_message_queue_put(FuriMessageQueue* mq, const void* msg_ptr, uint32_t timeout_ms);
FuriStatus furi_message_queue_get(FuriMessageQueue* mq, void* msg_ptr, uint32_t timeout_ms);

uint32_t furi_get_tick(void);
void furi_delay_ms(uint32_t ms);
float furi_hal_power_get_cpu_temp(void);
