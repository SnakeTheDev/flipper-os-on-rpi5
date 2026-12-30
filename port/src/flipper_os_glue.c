#include <furi.h>
#include <furi/core/event_loop.h>
#include <furi/core/pubsub.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <gui/elements.h>
#include <input/input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>
#include <u8g2.h>
#include <assets_icons.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

extern void subghz_sdr_start(int freq_idx);
extern void subghz_sdr_set_freq(int freq_idx);
extern void subghz_sdr_stop(void);
extern void subghz_sdr_get_status(int* rx_count, char* model_out, size_t model_sz);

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

/* ---------- Real Flipper ViewPort app for RTL-SDR Sub-GHz RX ---------- */
typedef struct {
    int freq_idx;
    FuriMessageQueue* mq;
} SubghzCtx;

static const char* SUBGHZ_FREQS[4] = { "433.92", "315.00", "868.35", "915.00" };

static void subghz_draw_cb(Canvas* canvas, void* ctx) {
    SubghzCtx* s = (SubghzCtx*)ctx;
    int rx = 0;
    char model[32] = "";
    subghz_sdr_get_status(&rx, model, sizeof(model));
    char line[48];
    snprintf(line, sizeof(line), "RX:%d %s", rx, model);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 12, "Read");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 124, 12, AlignRight, AlignBottom, "AM650");
    canvas_draw_line(canvas, 0, 15, 127, 15);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignBottom, SUBGHZ_FREQS[s->freq_idx]);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, line);
    elements_button_left(canvas, "Back");
    elements_button_right(canvas, "Freq");
}

static void subghz_input_cb(InputEvent* ev, void* ctx) {
    SubghzCtx* s = (SubghzCtx*)ctx;
    if (s && s->mq) furi_message_queue_put(s->mq, ev, 0);
}

static int32_t subghz_rtl_app(void* p) {
    (void)p;
    SubghzCtx s = { .freq_idx = 0, .mq = furi_message_queue_alloc(8, sizeof(InputEvent)) };
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, subghz_draw_cb, &s);
    view_port_input_callback_set(vp, subghz_input_cb, &s);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);
    subghz_sdr_start(0);

    bool running = true;
    while (running) {
        InputEvent ev;
        if (furi_message_queue_get(s.mq, &ev, 300) == FuriStatusOk) {
            if (ev.type == InputTypePress) {
                if (ev.key == InputKeyBack || ev.key == InputKeyLeft) running = false;
                else if (ev.key == InputKeyRight || ev.key == InputKeyDown) {
                    s.freq_idx = (s.freq_idx + 1) % 4;
                    subghz_sdr_set_freq(s.freq_idx);
                } else if (ev.key == InputKeyUp) {
                    s.freq_idx = (s.freq_idx + 3) % 4;
                    subghz_sdr_set_freq(s.freq_idx);
                }
            }
        }
        view_port_update(vp);
    }

    subghz_sdr_stop();
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(s.mq);
    return 0;
}

/* ---------- Hardware module status dialog (uses real Flipper dialogs_srv) ---------- */
static int32_t show_hw_dialog(const char* header, const char* text) {
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogMessage* msg = dialog_message_alloc();
    dialog_message_set_header(msg, header, 64, 8, AlignCenter, AlignTop);
    dialog_message_set_text(msg, text, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(msg, "Back", NULL, NULL);
    dialog_message_show(dialogs, msg);
    dialog_message_free(msg);
    furi_record_close(RECORD_DIALOGS);
    return 0;
}

static int32_t lfrfid_stub_app(void* p) { (void)p; return show_hw_dialog("125 kHz RFID", "Connect 125kHz\nRFID coil module"); }
static int32_t nfc_stub_app(void* p)    { (void)p; return show_hw_dialog("NFC", "Connect PN532 or\nST25R3916 (SPI)"); }
static int32_t ir_stub_app(void* p)     { (void)p; return show_hw_dialog("Infrared", "Connect IR LED /\nRX to RP1 GPIO"); }
static int32_t gpio_stub_app(void* p)   { (void)p; return show_hw_dialog("GPIO", "Pi 5 RP1 40-pin\nheader active"); }
static int32_t ibutton_stub_app(void* p){ (void)p; return show_hw_dialog("iButton", "Connect 1-Wire\nprobe to GPIO"); }
static int32_t badusb_stub_app(void* p) { (void)p; return show_hw_dialog("Bad USB", "Enable dwc2 USB\ngadget overlay"); }
static int32_t u2f_stub_app(void* p)    { (void)p; return show_hw_dialog("U2F", "Enable dwc2 USB\nHID gadget"); }

/* ---------- Real Flipper main menu registry (full stock order!) ---------- */
extern int32_t about_settings_app(void* p);
extern int32_t passport_app(void* p);
extern int32_t bt_pair_settings_app(void* p);

typedef struct {
    const int32_t (*app)(void*);
    const char* name;
    const char* appid;
    const uint32_t stack_size;
    const Icon* icon;
    const uint32_t flags;
} FlipperAppEntry;

const FlipperAppEntry FLIPPER_APPS[] = {
    { subghz_rtl_app,   "Sub-GHz",      "subghz",   4096, &I_sub1_10px,     0 },
    { lfrfid_stub_app,  "125 kHz RFID", "lfrfid",   2048, &I_125_10px,      0 },
    { nfc_stub_app,     "NFC",          "nfc",      2048, &I_Nfc_10px,      0 },
    { ir_stub_app,      "Infrared",     "infrared", 2048, &I_ir_10px,       0 },
    { gpio_stub_app,    "GPIO",         "gpio",     2048, &I_settings_10px, 0 },
    { ibutton_stub_app, "iButton",      "ibutton",  2048, &I_ibutt_10px,    0 },
    { badusb_stub_app,  "Bad USB",      "badusb",   2048, &I_badusb_10px,   0 },
    { u2f_stub_app,     "U2F",          "u2f",      2048, &I_file_10px,     0 },
    { passport_app,     "Passport",     "passport", 2048, &I_settings_10px, 0 },
};
const size_t FLIPPER_APPS_COUNT = sizeof(FLIPPER_APPS) / sizeof(FLIPPER_APPS[0]);

const FlipperAppEntry FLIPPER_SETTINGS_APPS[] = {
    { bt_pair_settings_app, "Bluetooth", "bt_pair", 4096, &I_Bluetooth_Idle_5x8, 0 },
    { about_settings_app,   "About",     "about",   2048, &I_settings_10px,     0 },
};
const size_t FLIPPER_SETTINGS_APPS_COUNT = sizeof(FLIPPER_SETTINGS_APPS) / sizeof(FLIPPER_SETTINGS_APPS[0]);

const FlipperAppEntry FLIPPER_EXTERNAL_APPS[] = { { NULL, NULL, NULL, 0, NULL, 0 } };
const size_t FLIPPER_EXTERNAL_APPS_COUNT = 0;

static int32_t app_runner_cb(void* ctx) {
    const FlipperAppEntry* entry = (const FlipperAppEntry*)ctx;
    if (entry && entry->app) {
        printf("[LOADER] Running Flipper app: %s\n", entry->name);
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

void archive_favorites_handle_setting_pin_unpin(void* file_path) { (void)file_path; }
void notification_message(void* app, const void* seq) { (void)app; (void)seq; }
void notification_internal_message(void* app, const void* seq) { (void)app; (void)seq; }
void notification_message_save_settings(void* app) { (void)app; }
const char* storage_file_get_error_desc(File* file) { (void)file; return "OK"; }
