#include <furi.h>
#include <furi/core/event_loop.h>
#include <furi/core/pubsub.h>
#include <storage/storage.h>
#include <u8g2.h>
#include <assets_icons.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ---------- Missing EventLoop / Timer helpers ---------- */
typedef struct {
    FuriEventLoopTimerCallback cb;
    void* ctx;
    uint32_t expiry;
    uint32_t interval;
    FuriEventLoopTimerType type;
    bool active;
} PosixLoopTimer;

void furi_event_loop_pend_callback(
    FuriEventLoop* instance,
    FuriEventLoopPendingCallback callback,
    void* context) {
    (void)instance;
    if (callback) callback(context);
}

FuriEventLoopTimer* furi_event_loop_timer_alloc(
    FuriEventLoop* instance,
    FuriEventLoopTimerCallback callback,
    FuriEventLoopTimerType type,
    void* context) {
    (void)instance;
    PosixLoopTimer* t = calloc(1, sizeof(PosixLoopTimer));
    t->cb = callback;
    t->ctx = context;
    t->type = type;
    return (FuriEventLoopTimer*)t;
}

void furi_event_loop_timer_start(FuriEventLoopTimer* instance, uint32_t interval) {
    PosixLoopTimer* t = (PosixLoopTimer*)instance;
    if (!t) return;
    t->interval = interval;
    t->expiry = furi_get_tick() + interval;
    t->active = true;
}

uint32_t furi_event_loop_timer_get_remaining_time(const FuriEventLoopTimer* instance) {
    const PosixLoopTimer* t = (const PosixLoopTimer*)instance;
    if (!t || !t->active) return 0;
    uint32_t now = furi_get_tick();
    return (t->expiry > now) ? (t->expiry - now) : 0;
}

uint32_t furi_timer_is_running(FuriTimer* instance) {
    (void)instance;
    return 0;
}

/* ---------- Storage helpers ---------- */
static FuriPubSub* g_storage_pubsub = NULL;
FuriPubSub* storage_get_pubsub(Storage* storage) {
    (void)storage;
    if (!g_storage_pubsub) g_storage_pubsub = furi_pubsub_alloc();
    return g_storage_pubsub;
}

bool storage_file_exists(Storage* storage, const char* path) {
    return storage_common_exists(storage, path);
}

bool file_info_is_dir(const FileInfo* file_info) {
    return file_info && ((file_info->flags & FSF_DIRECTORY) != 0);
}

const char* furi_hal_region_get_name(void) {
    return "US";
}

/* ---------- Real Flipper u8g2 display setup hooked to Linux framebuffer ---------- */
extern void fb_linux_present(const uint8_t* u8g2_buf_1024);
extern void ipc_bridge_push_frame(const uint8_t* buf_1024);
static uint8_t* g_u8g2_buf_ptr = NULL;
static uint8_t g_prev_buf[1024];

static uint8_t noop_byte(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) { (void)u8x8; (void)msg; (void)arg_int; (void)arg_ptr; return 1; }
static uint8_t noop_gpio(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) { (void)u8x8; (void)msg; (void)arg_int; (void)arg_ptr; return 1; }
static const u8x8_display_info_t flipper_display_info = {
    .tile_width = 16,
    .tile_height = 8,
    .pixel_width = 128,
    .pixel_height = 64,
};
static uint8_t flipper_display_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)arg_int; (void)arg_ptr;
    if (msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) {
        u8x8_d_helper_display_setup_memory(u8x8, &flipper_display_info);
    } else if (msg == U8X8_MSG_DISPLAY_REFRESH && g_u8g2_buf_ptr) {
        if (memcmp(g_u8g2_buf_ptr, g_prev_buf, 1024) != 0) {
            memcpy(g_prev_buf, g_u8g2_buf_ptr, 1024);
            fb_linux_present(g_u8g2_buf_ptr);
            ipc_bridge_push_frame(g_u8g2_buf_ptr);
        }
    }
    return 1;
}

void u8g2_Setup_st756x_flipper(
    u8g2_t* u8g2,
    const u8g2_cb_t* rotation,
    u8x8_msg_cb byte_cb,
    u8x8_msg_cb gpio_and_delay_cb) {
    (void)byte_cb; (void)gpio_and_delay_cb;
    uint8_t tile_buf_height;
    u8g2_SetupDisplay(u8g2, flipper_display_cb, u8x8_cad_001, noop_byte, noop_gpio);
    uint8_t* buf_ptr = u8g2_m_16_8_f(&tile_buf_height);
    g_u8g2_buf_ptr = buf_ptr;
    u8g2_SetupBuffer(u8g2, buf_ptr, tile_buf_height, u8g2_ll_hvline_vertical_top_lsb, rotation);
}

uint8_t u8g2_gpio_and_delay_stm32(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)u8x8; (void)msg; (void)arg_int; (void)arg_ptr;
    return 1;
}

uint8_t u8x8_hw_spi_stm32(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)u8x8; (void)msg; (void)arg_int; (void)arg_ptr;
    return 1;
}

/* ---------- Real Flipper app registry pointing at compiled stock apps ---------- */
extern int32_t about_settings_app(void* p);
extern int32_t passport_app(void* p);
extern int32_t desktop_settings_app(void* p);
extern int32_t clock_settings_app(void* p);
extern int32_t power_settings_app(void* p);
extern int32_t notification_settings_app(void* p);

typedef struct {
    const int32_t (*app)(void*);
    const char* name;
    const char* appid;
    const uint32_t stack_size;
    const Icon* icon;
    const uint32_t flags;
} FlipperAppEntry;

const FlipperAppEntry FLIPPER_APPS[] = {
    { passport_app, "Passport", "passport", 2048, &I_sub1_10px, 0 },
};
const size_t FLIPPER_APPS_COUNT = sizeof(FLIPPER_APPS) / sizeof(FLIPPER_APPS[0]);

const FlipperAppEntry FLIPPER_SETTINGS_APPS[] = {
    { about_settings_app,        "About",        "about",        2048, &I_settings_10px, 0 },
};
const size_t FLIPPER_SETTINGS_APPS_COUNT = sizeof(FLIPPER_SETTINGS_APPS) / sizeof(FLIPPER_SETTINGS_APPS[0]);

const FlipperAppEntry FLIPPER_EXTERNAL_APPS[] = { { NULL, NULL, NULL, 0, NULL, 0 } };
const size_t FLIPPER_EXTERNAL_APPS_COUNT = 0;

static int32_t app_runner_cb(void* ctx) {
    const FlipperAppEntry* entry = (const FlipperAppEntry*)ctx;
    if (entry && entry->app) {
        printf("[LOADER] Running real Flipper app: %s\n", entry->name);
        return entry->app(NULL);
    }
    return 0;
}

bool loader_start_with_gui_error(void* loader, const char* name, const char* args) {
    (void)loader; (void)args;
    if (!name) return false;
    for (size_t i = 0; i < FLIPPER_APPS_COUNT; i++) {
        if (strcmp(FLIPPER_APPS[i].name, name) == 0) {
            FuriThread* th = furi_thread_alloc_ex(name, FLIPPER_APPS[i].stack_size, app_runner_cb, (void*)&FLIPPER_APPS[i]);
            furi_thread_start(th);
            return true;
        }
    }
    for (size_t i = 0; i < FLIPPER_SETTINGS_APPS_COUNT; i++) {
        if (strcmp(FLIPPER_SETTINGS_APPS[i].name, name) == 0) {
            FuriThread* th = furi_thread_alloc_ex(name, FLIPPER_SETTINGS_APPS[i].stack_size, app_runner_cb, (void*)&FLIPPER_SETTINGS_APPS[i]);
            furi_thread_start(th);
            return true;
        }
    }
    printf("[LOADER] App not yet linked: %s\n", name);
    return false;
}

/* ---------- Real Flipper archive_app stub only for missing external .fap loader ---------- */
void archive_favorites_handle_setting_pin_unpin(void* file_path) { (void)file_path; }
void notification_message(void* app, const void* seq) { (void)app; (void)seq; }
void notification_internal_message(void* app, const void* seq) { (void)app; (void)seq; }
void notification_message_save_settings(void* app) { (void)app; }
const char* storage_file_get_error_desc(File* file) { (void)file; return "OK"; }
