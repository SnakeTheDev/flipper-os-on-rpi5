#include "furi_posix.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>

struct FuriMutex {
    pthread_mutex_t m;
};

struct FuriMessageQueue {
    pthread_mutex_t lock;
    pthread_cond_t not_empty;
    uint8_t* buf;
    uint32_t capacity;
    uint32_t msg_size;
    uint32_t head;
    uint32_t tail;
    uint32_t count;
};

FuriMutex* furi_mutex_alloc(void) {
    FuriMutex* m = calloc(1, sizeof(FuriMutex));
    pthread_mutex_init(&m->m, NULL);
    return m;
}

void furi_mutex_free(FuriMutex* mutex) {
    if (!mutex) return;
    pthread_mutex_destroy(&mutex->m);
    free(mutex);
}

FuriStatus furi_mutex_acquire(FuriMutex* mutex) {
    return pthread_mutex_lock(&mutex->m) == 0 ? FuriStatusOk : FuriStatusError;
}

FuriStatus furi_mutex_release(FuriMutex* mutex) {
    return pthread_mutex_unlock(&mutex->m) == 0 ? FuriStatusOk : FuriStatusError;
}

FuriMessageQueue* furi_message_queue_alloc(uint32_t msg_count, uint32_t msg_size) {
    FuriMessageQueue* mq = calloc(1, sizeof(FuriMessageQueue));
    pthread_mutex_init(&mq->lock, NULL);
    pthread_cond_init(&mq->not_empty, NULL);
    mq->capacity = msg_count;
    mq->msg_size = msg_size;
    mq->buf = calloc(msg_count, msg_size);
    return mq;
}

void furi_message_queue_free(FuriMessageQueue* mq) {
    if (!mq) return;
    pthread_cond_destroy(&mq->not_empty);
    pthread_mutex_destroy(&mq->lock);
    free(mq->buf);
    free(mq);
}

FuriStatus furi_message_queue_put(FuriMessageQueue* mq, const void* msg_ptr, uint32_t timeout_ms) {
    (void)timeout_ms;
    pthread_mutex_lock(&mq->lock);
    if (mq->count >= mq->capacity) {
        pthread_mutex_unlock(&mq->lock);
        return FuriStatusErrorTimeout;
    }
    memcpy(mq->buf + (mq->tail * mq->msg_size), msg_ptr, mq->msg_size);
    mq->tail = (mq->tail + 1) % mq->capacity;
    mq->count++;
    pthread_cond_signal(&mq->not_empty);
    pthread_mutex_unlock(&mq->lock);
    return FuriStatusOk;
}

FuriStatus furi_message_queue_get(FuriMessageQueue* mq, void* msg_ptr, uint32_t timeout_ms) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += timeout_ms / 1000;
    ts.tv_nsec += (timeout_ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }

    pthread_mutex_lock(&mq->lock);
    while (mq->count == 0) {
        int rc = pthread_cond_timedwait(&mq->not_empty, &mq->lock, &ts);
        if (rc == ETIMEDOUT) {
            pthread_mutex_unlock(&mq->lock);
            return FuriStatusErrorTimeout;
        }
    }
    memcpy(msg_ptr, mq->buf + (mq->head * mq->msg_size), mq->msg_size);
    mq->head = (mq->head + 1) % mq->capacity;
    mq->count--;
    pthread_mutex_unlock(&mq->lock);
    return FuriStatusOk;
}

uint32_t furi_get_tick(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000U + ts.tv_nsec / 1000000U);
}

void furi_delay_ms(uint32_t ms) {
    struct timespec ts = { ms / 1000U, (long)(ms % 1000U) * 1000000L };
    nanosleep(&ts, NULL);
}

float furi_hal_power_get_cpu_temp(void) {
    FILE* f = fopen("/sys/class/thermal/thermal_zone0/temp", "r");
    if (!f) return 0.0f;
    int millic = 0;
    if (fscanf(f, "%d", &millic) != 1) millic = 0;
    fclose(f);
    return (float)millic / 1000.0f;
}
