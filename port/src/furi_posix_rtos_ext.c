#include <furi/core/thread.h>
#include <furi/core/event_flag.h>
#include <furi/core/timer.h>
#include <furi/core/event_loop.h>
#include <furi/core/message_queue.h>
#include <furi/core/kernel.h>

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>

/* ---------- Event Flags ---------- */
struct FuriEventFlag {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    uint32_t flags;
};

static void fill_abs_ts(struct timespec* ts, uint32_t timeout_ms) {
    clock_gettime(CLOCK_REALTIME, ts);
    ts->tv_sec += timeout_ms / 1000U;
    ts->tv_nsec += (long)(timeout_ms % 1000U) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec += 1;
        ts->tv_nsec -= 1000000000L;
    }
}

FuriEventFlag* furi_event_flag_alloc(void) {
    FuriEventFlag* ef = calloc(1, sizeof(FuriEventFlag));
    pthread_mutex_init(&ef->lock, NULL);
    pthread_cond_init(&ef->cond, NULL);
    return ef;
}

void furi_event_flag_free(FuriEventFlag* instance) {
    if (!instance) return;
    pthread_cond_destroy(&instance->cond);
    pthread_mutex_destroy(&instance->lock);
    free(instance);
}

uint32_t furi_event_flag_set(FuriEventFlag* instance, uint32_t flags) {
    if (!instance) return 0;
    pthread_mutex_lock(&instance->lock);
    instance->flags |= flags;
    uint32_t ret = instance->flags;
    pthread_cond_broadcast(&instance->cond);
    pthread_mutex_unlock(&instance->lock);
    return ret;
}

uint32_t furi_event_flag_clear(FuriEventFlag* instance, uint32_t flags) {
    if (!instance) return 0;
    pthread_mutex_lock(&instance->lock);
    uint32_t ret = instance->flags;
    instance->flags &= ~flags;
    pthread_mutex_unlock(&instance->lock);
    return ret;
}

uint32_t furi_event_flag_get(FuriEventFlag* instance) {
    if (!instance) return 0;
    pthread_mutex_lock(&instance->lock);
    uint32_t ret = instance->flags;
    pthread_mutex_unlock(&instance->lock);
    return ret;
}

uint32_t furi_event_flag_wait(FuriEventFlag* instance, uint32_t flags, uint32_t options, uint32_t timeout) {
    if (!instance) return FuriFlagErrorParameter;
    bool wait_all = (options & FuriFlagWaitAll) != 0;
    bool no_clear = (options & FuriFlagNoClear) != 0;

    pthread_mutex_lock(&instance->lock);
    struct timespec ts;
    if (timeout != FuriWaitForever && timeout != 0) fill_abs_ts(&ts, timeout);

    while (1) {
        bool matched = wait_all ? ((instance->flags & flags) == flags) : ((instance->flags & flags) != 0);
        if (matched) {
            uint32_t ret = instance->flags & flags;
            if (!no_clear) instance->flags &= ~flags;
            pthread_mutex_unlock(&instance->lock);
            return ret;
        }
        if (timeout == 0) {
            pthread_mutex_unlock(&instance->lock);
            return FuriFlagErrorTimeout;
        }
        if (timeout == FuriWaitForever) {
            pthread_cond_wait(&instance->cond, &instance->lock);
        } else {
            if (pthread_cond_timedwait(&instance->cond, &instance->lock, &ts) == ETIMEDOUT) {
                pthread_mutex_unlock(&instance->lock);
                return FuriFlagErrorTimeout;
            }
        }
    }
}

/* ---------- Threads ---------- */
struct FuriThread {
    pthread_t pt;
    char* name;
    FuriThreadCallback callback;
    void* context;
    int32_t ret;
    bool started;
    pthread_mutex_t flag_lock;
    pthread_cond_t flag_cond;
    uint32_t flags;
};

static pthread_key_t g_tls_thread;
static pthread_once_t g_tls_once = PTHREAD_ONCE_INIT;
static void tls_init(void) { pthread_key_create(&g_tls_thread, NULL); }

static void* thread_trampoline(void* arg) {
    FuriThread* t = (FuriThread*)arg;
    pthread_once(&g_tls_once, tls_init);
    pthread_setspecific(g_tls_thread, t);
    if (t->callback) t->ret = t->callback(t->context);
    return NULL;
}

FuriThread* furi_thread_alloc(void) {
    return furi_thread_alloc_ex("thread", 4096, NULL, NULL);
}

FuriThread* furi_thread_alloc_ex(const char* name, uint32_t stack_size, FuriThreadCallback callback, void* context) {
    (void)stack_size;
    FuriThread* t = calloc(1, sizeof(FuriThread));
    t->name = name ? strdup(name) : strdup("thread");
    t->callback = callback;
    t->context = context;
    pthread_mutex_init(&t->flag_lock, NULL);
    pthread_cond_init(&t->flag_cond, NULL);
    return t;
}

void furi_thread_free(FuriThread* thread) {
    if (!thread) return;
    pthread_cond_destroy(&thread->flag_cond);
    pthread_mutex_destroy(&thread->flag_lock);
    free(thread->name);
    free(thread);
}

void furi_thread_start(FuriThread* thread) {
    if (!thread || thread->started) return;
    thread->started = true;
    pthread_create(&thread->pt, NULL, thread_trampoline, thread);
}

bool furi_thread_join(FuriThread* thread) {
    if (!thread || !thread->started) return false;
    pthread_join(thread->pt, NULL);
    thread->started = false;
    return true;
}

void furi_thread_set_callback(FuriThread* thread, FuriThreadCallback callback) {
    if (thread) thread->callback = callback;
}

void furi_thread_set_context(FuriThread* thread, void* context) {
    if (thread) thread->context = context;
}

void furi_thread_set_name(FuriThread* thread, const char* name) {
    if (!thread) return;
    free(thread->name);
    thread->name = name ? strdup(name) : strdup("thread");
}

void furi_thread_set_priority(FuriThread* thread, FuriThreadPriority priority) {
    (void)thread; (void)priority;
}

void furi_thread_set_stack_size(FuriThread* thread, size_t stack_size) {
    (void)thread; (void)stack_size;
}

int32_t furi_thread_get_return_code(FuriThread* thread) {
    return thread ? thread->ret : 0;
}

uint32_t furi_thread_flags_get(void) {
    FuriThread* t = (FuriThread*)furi_thread_get_current_id();
    if (!t) return 0;
    pthread_mutex_lock(&t->flag_lock);
    uint32_t ret = t->flags;
    pthread_mutex_unlock(&t->flag_lock);
    return ret;
}

FuriThreadId furi_thread_get_current_id(void) {
    pthread_once(&g_tls_once, tls_init);
    return (FuriThreadId)pthread_getspecific(g_tls_thread);
}

FuriThreadId furi_thread_get_id(FuriThread* thread) {
    return (FuriThreadId)thread;
}

uint32_t furi_thread_flags_set(FuriThreadId thread_id, uint32_t flags) {
    FuriThread* t = (FuriThread*)thread_id;
    if (!t) return 0;
    pthread_mutex_lock(&t->flag_lock);
    t->flags |= flags;
    uint32_t ret = t->flags;
    pthread_cond_broadcast(&t->flag_cond);
    pthread_mutex_unlock(&t->flag_lock);
    return ret;
}

uint32_t furi_thread_flags_clear(uint32_t flags) {
    FuriThread* t = (FuriThread*)furi_thread_get_current_id();
    if (!t) return 0;
    pthread_mutex_lock(&t->flag_lock);
    uint32_t ret = t->flags;
    t->flags &= ~flags;
    pthread_mutex_unlock(&t->flag_lock);
    return ret;
}

uint32_t furi_thread_flags_wait(uint32_t flags, uint32_t options, uint32_t timeout) {
    FuriThread* t = (FuriThread*)furi_thread_get_current_id();
    if (!t) return FuriFlagErrorParameter;
    bool wait_all = (options & FuriFlagWaitAll) != 0;
    bool no_clear = (options & FuriFlagNoClear) != 0;
    pthread_mutex_lock(&t->flag_lock);
    struct timespec ts;
    if (timeout != FuriWaitForever && timeout != 0) fill_abs_ts(&ts, timeout);
    while (1) {
        bool matched = wait_all ? ((t->flags & flags) == flags) : ((t->flags & flags) != 0);
        if (matched) {
            uint32_t ret = t->flags & flags;
            if (!no_clear) t->flags &= ~flags;
            pthread_mutex_unlock(&t->flag_lock);
            return ret;
        }
        if (timeout == 0) {
            pthread_mutex_unlock(&t->flag_lock);
            return FuriFlagErrorTimeout;
        }
        if (timeout == FuriWaitForever) {
            pthread_cond_wait(&t->flag_cond, &t->flag_lock);
        } else {
            if (pthread_cond_timedwait(&t->flag_cond, &t->flag_lock, &ts) == ETIMEDOUT) {
                pthread_mutex_unlock(&t->flag_lock);
                return FuriFlagErrorTimeout;
            }
        }
    }
}

/* ---------- Timers ---------- */
struct FuriTimer {
    FuriTimerCallback cb;
    void* ctx;
    FuriTimerType type;
    pthread_t pt;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    uint32_t ticks;
    bool running;
    bool destroy;
};

static void* timer_worker(void* arg) {
    FuriTimer* tm = (FuriTimer*)arg;
    pthread_mutex_lock(&tm->lock);
    while (!tm->destroy) {
        if (!tm->running) {
            pthread_cond_wait(&tm->cond, &tm->lock);
            continue;
        }
        struct timespec ts;
        fill_abs_ts(&ts, tm->ticks > 0 ? tm->ticks : 1);
        int rc = pthread_cond_timedwait(&tm->cond, &tm->lock, &ts);
        if (rc == ETIMEDOUT && tm->running && !tm->destroy) {
            FuriTimerCallback cb = tm->cb;
            void* ctx = tm->ctx;
            if (tm->type == FuriTimerTypeOnce) tm->running = false;
            pthread_mutex_unlock(&tm->lock);
            if (cb) cb(ctx);
            pthread_mutex_lock(&tm->lock);
        }
    }
    pthread_mutex_unlock(&tm->lock);
    return NULL;
}

FuriTimer* furi_timer_alloc(FuriTimerCallback func, FuriTimerType type, void* context) {
    FuriTimer* tm = calloc(1, sizeof(FuriTimer));
    tm->cb = func;
    tm->ctx = context;
    tm->type = type;
    pthread_mutex_init(&tm->lock, NULL);
    pthread_cond_init(&tm->cond, NULL);
    pthread_create(&tm->pt, NULL, timer_worker, tm);
    return tm;
}

void furi_timer_free(FuriTimer* instance) {
    if (!instance) return;
    pthread_mutex_lock(&instance->lock);
    instance->destroy = true;
    instance->running = false;
    pthread_cond_broadcast(&instance->cond);
    pthread_mutex_unlock(&instance->lock);
    pthread_join(instance->pt, NULL);
    pthread_cond_destroy(&instance->cond);
    pthread_mutex_destroy(&instance->lock);
    free(instance);
}

FuriStatus furi_timer_start(FuriTimer* instance, uint32_t ticks) {
    if (!instance) return FuriStatusErrorParameter;
    pthread_mutex_lock(&instance->lock);
    instance->ticks = ticks;
    instance->running = true;
    pthread_cond_broadcast(&instance->cond);
    pthread_mutex_unlock(&instance->lock);
    return FuriStatusOk;
}

FuriStatus furi_timer_stop(FuriTimer* instance) {
    if (!instance) return FuriStatusErrorParameter;
    pthread_mutex_lock(&instance->lock);
    instance->running = false;
    pthread_cond_broadcast(&instance->cond);
    pthread_mutex_unlock(&instance->lock);
    return FuriStatusOk;
}

/* ---------- Minimal real POSIX EventLoop ---------- */
typedef struct {
    void* obj;
    FuriEventLoopEvent event;
    FuriEventLoopEventCallback cb;
    void* ctx;
} LoopSub;

typedef struct {
    FuriEventLoopPendingCallback cb;
    void* ctx;
} PendingCb;

struct FuriEventLoop {
    pthread_mutex_t lock;
    volatile bool stopped;
    LoopSub subs[32];
    int sub_count;
    PendingCb pending[32];
    int pending_head;
    int pending_tail;
    int pending_count;
    FuriEventLoopTickCallback tick_cb;
    void* tick_ctx;
    uint32_t tick_ms;
    uint32_t last_tick;
};

void furi_event_loop_pend_callback(
    FuriEventLoop* instance,
    FuriEventLoopPendingCallback callback,
    void* context) {
    if (!callback) return;
    if (!instance) {
        callback(context);
        return;
    }
    pthread_mutex_lock(&instance->lock);
    if (instance->pending_count < 32) {
        instance->pending[instance->pending_tail].cb = callback;
        instance->pending[instance->pending_tail].ctx = context;
        instance->pending_tail = (instance->pending_tail + 1) % 32;
        instance->pending_count++;
    }
    pthread_mutex_unlock(&instance->lock);
}

FuriEventLoop* furi_event_loop_alloc(void) {
    FuriEventLoop* el = calloc(1, sizeof(FuriEventLoop));
    pthread_mutex_init(&el->lock, NULL);
    return el;
}

void furi_event_loop_free(FuriEventLoop* instance) {
    if (!instance) return;
    pthread_mutex_destroy(&instance->lock);
    free(instance);
}

void furi_event_loop_stop(FuriEventLoop* instance) {
    if (!instance) return;
    pthread_mutex_lock(&instance->lock);
    instance->stopped = true;
    pthread_mutex_unlock(&instance->lock);
}

void furi_event_loop_subscribe_message_queue(
    FuriEventLoop* instance,
    FuriMessageQueue* message_queue,
    FuriEventLoopEvent event,
    FuriEventLoopEventCallback callback,
    void* context) {
    if (!instance) return;
    pthread_mutex_lock(&instance->lock);
    if (instance->sub_count < 32) {
        LoopSub* s = &instance->subs[instance->sub_count++];
        s->obj = message_queue;
        s->event = event;
        s->cb = callback;
        s->ctx = context;
    }
    pthread_mutex_unlock(&instance->lock);
}

void furi_event_loop_unsubscribe(FuriEventLoop* instance, void* object) {
    if (!instance) return;
    pthread_mutex_lock(&instance->lock);
    for (int i = 0; i < instance->sub_count; i++) {
        if (instance->subs[i].obj == object) {
            instance->subs[i] = instance->subs[--instance->sub_count];
            break;
        }
    }
    pthread_mutex_unlock(&instance->lock);
}

void furi_event_loop_tick_set(
    FuriEventLoop* instance,
    uint32_t interval,
    FuriEventLoopTickCallback callback,
    void* context) {
    if (!instance) return;
    pthread_mutex_lock(&instance->lock);
    instance->tick_ms = interval;
    instance->tick_cb = callback;
    instance->tick_ctx = context;
    instance->last_tick = furi_get_tick();
    pthread_mutex_unlock(&instance->lock);
}

void furi_event_loop_run(FuriEventLoop* instance) {
    if (!instance) return;
    pthread_mutex_lock(&instance->lock);
    instance->stopped = false;
    pthread_mutex_unlock(&instance->lock);
    while (1) {
        pthread_mutex_lock(&instance->lock);
        if (instance->stopped) {
            pthread_mutex_unlock(&instance->lock);
            break;
        }
        int n = instance->sub_count;
        LoopSub local_subs[32];
        memcpy(local_subs, instance->subs, (size_t)n * sizeof(LoopSub));
        FuriEventLoopTickCallback tick_cb = instance->tick_cb;
        void* tick_ctx = instance->tick_ctx;
        uint32_t tick_ms = instance->tick_ms;
        uint32_t last_tick = instance->last_tick;
        pthread_mutex_unlock(&instance->lock);

        bool did_work = false;
        while (1) {
            PendingCb pcb = {0};
            pthread_mutex_lock(&instance->lock);
            if (instance->pending_count > 0) {
                pcb = instance->pending[instance->pending_head];
                instance->pending_head = (instance->pending_head + 1) % 32;
                instance->pending_count--;
            }
            pthread_mutex_unlock(&instance->lock);
            if (!pcb.cb) break;
            did_work = true;
            pcb.cb(pcb.ctx);
        }
        for (int i = 0; i < n; i++) {
            FuriMessageQueue* mq = (FuriMessageQueue*)local_subs[i].obj;
            if (mq && furi_message_queue_get_count(mq) > 0 && local_subs[i].cb) {
                did_work = true;
                local_subs[i].cb(mq, local_subs[i].ctx);
            }
        }
        uint32_t now = furi_get_tick();
        if (tick_cb && tick_ms > 0 && (now - last_tick) >= tick_ms) {
            pthread_mutex_lock(&instance->lock);
            instance->last_tick = now;
            pthread_mutex_unlock(&instance->lock);
            tick_cb(tick_ctx);
            did_work = true;
        }
        if (!did_work) furi_delay_ms(5);
    }
}
