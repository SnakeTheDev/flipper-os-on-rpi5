#include <furi/core/mutex.h>
#include <furi/core/semaphore.h>
#include <furi/core/message_queue.h>
#include <furi/core/event_flag.h>
#include <furi/core/thread.h>
#include <furi/core/timer.h>
#include <furi/core/kernel.h>
#include <furi/core/check.h>
#include <furi/core/log.h>

#include <pthread.h>
#include <semaphore.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <errno.h>

static void fill_timespec(struct timespec* ts, uint32_t timeout_ms) {
    clock_gettime(CLOCK_REALTIME, ts);
    ts->tv_sec += timeout_ms / 1000U;
    ts->tv_nsec += (long)(timeout_ms % 1000U) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec += 1;
        ts->tv_nsec -= 1000000000L;
    }
}

/* ---------- Check / Crash / Log ---------- */
static FuriLogLevel g_log_level = FuriLogLevelInfo;

void furi_log_set_level(FuriLogLevel level) { g_log_level = level; }
FuriLogLevel furi_log_get_level(void) { return g_log_level; }

void furi_log_print_format(FuriLogLevel level, const char* tag, const char* format, ...) {
    if (level > g_log_level) return;
    static const char* names[] = {"", "E", "W", "I", "D", "T"};
    const char* lv = (level >= 1 && level <= 5) ? names[level] : "?";
    fprintf(stderr, "[%s][%s] ", lv, tag ? tag : "furi");
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

void furi_log_puts(const char* data) {
    if (data) fputs(data, stderr);
}

void furi_log_tx(const uint8_t* data, size_t size) {
    if (data && size) fwrite(data, 1, size, stderr);
}

#include <execinfo.h>
void __attribute__((noreturn)) __furi_crash_implementation(void) {
    fprintf(stderr, "\n[FURI CRASH] backtrace:\n");
    void* bt[16];
    int n = backtrace(bt, 16);
    backtrace_symbols_fd(bt, n, 2);
    abort();
}

void __attribute__((noreturn)) __furi_halt_implementation(void) {
    fprintf(stderr, "\n[FURI HALT]\n");
    abort();
}

/* ---------- Kernel ---------- */
uint32_t furi_get_tick(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000U + ts.tv_nsec / 1000000U);
}

uint32_t furi_ms_to_ticks(uint32_t ms) { return ms; }
uint32_t furi_kernel_get_tick_frequency(void) { return 1000U; }
bool furi_kernel_is_irq_or_masked(void) { return false; }

void furi_delay_tick(uint32_t ticks) {
    struct timespec ts = { ticks / 1000U, (long)(ticks % 1000U) * 1000000L };
    nanosleep(&ts, NULL);
}

void furi_delay_ms(uint32_t ms) { furi_delay_tick(ms); }

void furi_delay_us(uint32_t us) {
    struct timespec ts = { us / 1000000U, (long)(us % 1000000U) * 1000L };
    nanosleep(&ts, NULL);
}

/* ---------- Mutex ---------- */
struct FuriMutex {
    pthread_mutex_t m;
};

FuriMutex* furi_mutex_alloc(FuriMutexType type) {
    FuriMutex* mutex = calloc(1, sizeof(FuriMutex));
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    if (type == FuriMutexTypeRecursive) {
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    }
    pthread_mutex_init(&mutex->m, &attr);
    pthread_mutexattr_destroy(&attr);
    return mutex;
}

void furi_mutex_free(FuriMutex* instance) {
    if (!instance) return;
    pthread_mutex_destroy(&instance->m);
    free(instance);
}

FuriStatus furi_mutex_acquire(FuriMutex* instance, uint32_t timeout) {
    if (!instance) return FuriStatusErrorParameter;
    if (timeout == FuriWaitForever) {
        return pthread_mutex_lock(&instance->m) == 0 ? FuriStatusOk : FuriStatusError;
    }
    if (timeout == 0) {
        return pthread_mutex_trylock(&instance->m) == 0 ? FuriStatusOk : FuriStatusErrorTimeout;
    }
    struct timespec ts;
    fill_timespec(&ts, timeout);
    int rc = pthread_mutex_timedlock(&instance->m, &ts);
    if (rc == 0) return FuriStatusOk;
    return rc == ETIMEDOUT ? FuriStatusErrorTimeout : FuriStatusError;
}

FuriStatus furi_mutex_release(FuriMutex* instance) {
    if (!instance) return FuriStatusErrorParameter;
    return pthread_mutex_unlock(&instance->m) == 0 ? FuriStatusOk : FuriStatusError;
}

/* ---------- Semaphore ---------- */
struct FuriSemaphore {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    uint32_t count;
    uint32_t max_count;
};

FuriSemaphore* furi_semaphore_alloc(uint32_t max_count, uint32_t initial_count) {
    FuriSemaphore* s = calloc(1, sizeof(FuriSemaphore));
    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->cond, NULL);
    s->max_count = max_count;
    s->count = initial_count;
    return s;
}

void furi_semaphore_free(FuriSemaphore* instance) {
    if (!instance) return;
    pthread_cond_destroy(&instance->cond);
    pthread_mutex_destroy(&instance->lock);
    free(instance);
}

FuriStatus furi_semaphore_acquire(FuriSemaphore* instance, uint32_t timeout) {
    if (!instance) return FuriStatusErrorParameter;
    pthread_mutex_lock(&instance->lock);
    if (timeout == FuriWaitForever) {
        while (instance->count == 0) pthread_cond_wait(&instance->cond, &instance->lock);
    } else if (timeout == 0) {
        if (instance->count == 0) {
            pthread_mutex_unlock(&instance->lock);
            return FuriStatusErrorTimeout;
        }
    } else {
        struct timespec ts;
        fill_timespec(&ts, timeout);
        while (instance->count == 0) {
            int rc = pthread_cond_timedwait(&instance->cond, &instance->lock, &ts);
            if (rc == ETIMEDOUT) {
                pthread_mutex_unlock(&instance->lock);
                return FuriStatusErrorTimeout;
            }
        }
    }
    instance->count--;
    pthread_mutex_unlock(&instance->lock);
    return FuriStatusOk;
}

FuriStatus furi_semaphore_release(FuriSemaphore* instance) {
    if (!instance) return FuriStatusErrorParameter;
    pthread_mutex_lock(&instance->lock);
    if (instance->count < instance->max_count) {
        instance->count++;
        pthread_cond_signal(&instance->cond);
    }
    pthread_mutex_unlock(&instance->lock);
    return FuriStatusOk;
}

uint32_t furi_semaphore_get_count(FuriSemaphore* instance) {
    if (!instance) return 0;
    pthread_mutex_lock(&instance->lock);
    uint32_t c = instance->count;
    pthread_mutex_unlock(&instance->lock);
    return c;
}

/* ---------- Message Queue ---------- */
struct FuriMessageQueue {
    pthread_mutex_t lock;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
    uint8_t* buf;
    uint32_t capacity;
    uint32_t msg_size;
    uint32_t head;
    uint32_t tail;
    uint32_t count;
};

FuriMessageQueue* furi_message_queue_alloc(uint32_t msg_count, uint32_t msg_size) {
    FuriMessageQueue* mq = calloc(1, sizeof(FuriMessageQueue));
    pthread_mutex_init(&mq->lock, NULL);
    pthread_cond_init(&mq->not_empty, NULL);
    pthread_cond_init(&mq->not_full, NULL);
    mq->capacity = msg_count;
    mq->msg_size = msg_size;
    mq->buf = calloc(msg_count, msg_size);
    return mq;
}

void furi_message_queue_free(FuriMessageQueue* instance) {
    if (!instance) return;
    pthread_cond_destroy(&instance->not_empty);
    pthread_cond_destroy(&instance->not_full);
    pthread_mutex_destroy(&instance->lock);
    free(instance->buf);
    free(instance);
}

FuriStatus furi_message_queue_put(FuriMessageQueue* instance, const void* msg_ptr, uint32_t timeout) {
    if (!instance || !msg_ptr) return FuriStatusErrorParameter;
    pthread_mutex_lock(&instance->lock);
    if (timeout == 0 && instance->count >= instance->capacity) {
        pthread_mutex_unlock(&instance->lock);
        return FuriStatusErrorTimeout;
    }
    if (timeout == FuriWaitForever) {
        while (instance->count >= instance->capacity) {
            pthread_cond_wait(&instance->not_full, &instance->lock);
        }
    } else if (timeout > 0) {
        struct timespec ts;
        fill_timespec(&ts, timeout);
        while (instance->count >= instance->capacity) {
            if (pthread_cond_timedwait(&instance->not_full, &instance->lock, &ts) == ETIMEDOUT) {
                pthread_mutex_unlock(&instance->lock);
                return FuriStatusErrorTimeout;
            }
        }
    }
    memcpy(instance->buf + (instance->tail * instance->msg_size), msg_ptr, instance->msg_size);
    instance->tail = (instance->tail + 1) % instance->capacity;
    instance->count++;
    pthread_cond_signal(&instance->not_empty);
    pthread_mutex_unlock(&instance->lock);
    return FuriStatusOk;
}

FuriStatus furi_message_queue_get(FuriMessageQueue* instance, void* msg_ptr, uint32_t timeout) {
    if (!instance || !msg_ptr) return FuriStatusErrorParameter;
    pthread_mutex_lock(&instance->lock);
    if (timeout == 0 && instance->count == 0) {
        pthread_mutex_unlock(&instance->lock);
        return FuriStatusErrorTimeout;
    }
    if (timeout == FuriWaitForever) {
        while (instance->count == 0) {
            pthread_cond_wait(&instance->not_empty, &instance->lock);
        }
    } else if (timeout > 0) {
        struct timespec ts;
        fill_timespec(&ts, timeout);
        while (instance->count == 0) {
            if (pthread_cond_timedwait(&instance->not_empty, &instance->lock, &ts) == ETIMEDOUT) {
                pthread_mutex_unlock(&instance->lock);
                return FuriStatusErrorTimeout;
            }
        }
    }
    memcpy(msg_ptr, instance->buf + (instance->head * instance->msg_size), instance->msg_size);
    instance->head = (instance->head + 1) % instance->capacity;
    instance->count--;
    pthread_cond_signal(&instance->not_full);
    pthread_mutex_unlock(&instance->lock);
    return FuriStatusOk;
}

uint32_t furi_message_queue_get_capacity(FuriMessageQueue* instance) {
    return instance ? instance->capacity : 0;
}
uint32_t furi_message_queue_get_message_size(FuriMessageQueue* instance) {
    return instance ? instance->msg_size : 0;
}
uint32_t furi_message_queue_get_count(FuriMessageQueue* instance) {
    if (!instance) return 0;
    pthread_mutex_lock(&instance->lock);
    uint32_t c = instance->count;
    pthread_mutex_unlock(&instance->lock);
    return c;
}
uint32_t furi_message_queue_get_space(FuriMessageQueue* instance) {
    if (!instance) return 0;
    pthread_mutex_lock(&instance->lock);
    uint32_t s = instance->capacity - instance->count;
    pthread_mutex_unlock(&instance->lock);
    return s;
}
FuriStatus furi_message_queue_reset(FuriMessageQueue* instance) {
    if (!instance) return FuriStatusErrorParameter;
    pthread_mutex_lock(&instance->lock);
    instance->head = instance->tail = instance->count = 0;
    pthread_cond_broadcast(&instance->not_full);
    pthread_mutex_unlock(&instance->lock);
    return FuriStatusOk;
}
