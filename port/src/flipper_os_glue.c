#include <furi.h>
#include <furi/core/event_loop.h>
#include <furi/core/pubsub.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <gui/elements.h>
#include <input/input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>
#include <applications.h>
#include <u8g2.h>
#include <assets_icons.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>

extern void subghz_sdr_start(int freq_idx);
extern void subghz_sdr_set_freq(int freq_idx);
extern void subghz_sdr_set_gain(int gain_idx);
extern int subghz_sdr_get_gain(void);
extern int subghz_sdr_get_history(char out[][40], int max_items);
extern void subghz_sdr_stop(void);
extern void subghz_sdr_get_status(int* rx_count, char* model_out, size_t model_sz);

/* ---------- Flipper memmgr contract: malloc() returns zeroed memory ---------- */
extern void* __real_malloc(size_t size);
void* __wrap_malloc(size_t size) {
    void* p = __real_malloc(size ? size : 1);
    if (p && size) memset(p, 0, size);
    return p;
}

/* ---------- Missing EventLoop / Timer helpers ---------- */
typedef struct {
    FuriEventLoopTimerCallback cb;
    void* ctx;
    uint32_t expiry;
    uint32_t interval;
    FuriEventLoopTimerType type;
    bool active;
} PosixLoopTimer;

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

void furi_event_loop_timer_stop(FuriEventLoopTimer* instance) {
    PosixLoopTimer* t = (PosixLoopTimer*)instance;
    if (!t) return;
    t->active = false;
}

/* ---------- Notification & Power glue for real stock Settings apps ---------- */
#include <notification/notification_messages.h>
#include <power/power_service/power.h>
const NotificationMessage message_note_c5 = { .type = NotificationMessageTypeSoundOn, .data.sound = { 523.25f, 0.0f } };
const NotificationMessage message_note_c4 = { .type = NotificationMessageTypeSoundOn, .data.sound = { 261.63f, 0.0f } };
const NotificationMessage message_note_e4 = { .type = NotificationMessageTypeSoundOn, .data.sound = { 329.63f, 0.0f } };
const NotificationMessage message_note_g4 = { .type = NotificationMessageTypeSoundOn, .data.sound = { 392.00f, 0.0f } };
const NotificationMessage message_note_e5 = { .type = NotificationMessageTypeSoundOn, .data.sound = { 659.25f, 0.0f } };
const NotificationMessage message_note_g5 = { .type = NotificationMessageTypeSoundOn, .data.sound = { 783.99f, 0.0f } };
const NotificationMessage message_note_c6 = { .type = NotificationMessageTypeSoundOn, .data.sound = { 1046.50f, 0.0f } };
const NotificationMessage message_note_c7 = { .type = NotificationMessageTypeSoundOn, .data.sound = { 2093.00f, 0.0f } };

#include <sys/statvfs.h>
FS_Error storage_sd_info(Storage* storage, SDInfo* info) {
    (void)storage;
    if (!info) return FSE_INVALID_PARAMETER;
    memset(info, 0, sizeof(*info));
    struct statvfs sv;
    if (statvfs("/home/pi/flipperpi/sd_root", &sv) == 0) {
        info->kb_total = (uint64_t)sv.f_blocks * sv.f_frsize / 1024ULL;
        info->kb_free = (uint64_t)sv.f_bfree * sv.f_frsize / 1024ULL;
        info->cluster_size = (uint16_t)sv.f_frsize;
        info->sector_size = 512;
        info->fs_type = FST_FAT32;
        snprintf(info->label, sizeof(info->label), "FLIPPERPI");
        return FSE_OK;
    }
    return FSE_INTERNAL;
}
const char* sd_api_get_fs_type_text(SDFsType fs_type) {
    (void)fs_type;
    return "ext4 (POSIX)";
}
const char* storage_error_get_desc(FS_Error error_id) {
    switch (error_id) {
    case FSE_OK: return "OK";
    case FSE_NOT_READY: return "Not ready";
    case FSE_EXIST: return "Already exists";
    case FSE_NOT_EXIST: return "Does not exist";
    default: return "Error";
    }
}
FS_Error storage_sd_format(Storage* storage) { (void)storage; return FSE_NOT_READY; }
FS_Error storage_sd_mount(Storage* storage) { (void)storage; return FSE_OK; }
FS_Error storage_sd_unmount(Storage* storage) { (void)storage; return FSE_NOT_READY; }
bool storage_simply_remove_recursive(Storage* storage, const char* path) {
    return storage_common_remove(storage, path) == FSE_OK;
}
void storage_get_next_filename(Storage* storage, const char* dirname, const char* filename, const char* fileextension, FuriString* nextfilename, uint8_t max_len) {
    (void)storage; (void)dirname; (void)fileextension; (void)max_len;
    if (nextfilename && filename) furi_string_set_str(nextfilename, filename);
}
static FuriPubSub* g_loader_pubsub = NULL;
FuriPubSub* loader_get_pubsub(void* loader) {
    (void)loader;
    if (!g_loader_pubsub) g_loader_pubsub = furi_pubsub_alloc();
    return g_loader_pubsub;
}
bool flipper_application_load_name_and_icon(FuriString* path, Storage* storage, uint8_t** icon_ptr, FuriString* item_name) {
    (void)path; (void)storage; (void)icon_ptr; (void)item_name;
    return false;
}

void power_get_info(Power* power, PowerInfo* info) {
    (void)power;
    if (!info) return;
    memset(info, 0, sizeof(*info));
    info->charge = 100;
    info->health = 100;
    info->capacity_remaining = 8000;
    info->capacity_full = 8000;
    info->voltage_vbus = 5.00f;
    info->voltage_battery_charge_limit = 5.00f;
    info->voltage_gauge = 5.00f;
    FILE* vf = popen("vcgencmd pmic_read_adc EXT5V_V 2>/dev/null", "r");
    if (vf) {
        char vline[128];
        if (fgets(vline, sizeof(vline), vf)) {
            char* eq = strchr(vline, '=');
            if (eq) {
                float v = 0.0f;
                if (sscanf(eq + 1, "%f", &v) == 1 && v > 1.0f && v < 10.0f) {
                    info->voltage_vbus = v;
                    info->voltage_gauge = v;
                }
            }
        }
        pclose(vf);
    }
    info->current_gauge = 0.0f;
    info->temperature_gauge = 45.0f;
    FILE* f = fopen("/sys/class/thermal/thermal_zone0/temp", "r");
    if (f) {
        int millic = 0;
        if (fscanf(f, "%d", &millic) == 1) info->temperature_gauge = (float)millic / 1000.0f;
        fclose(f);
    }
    info->is_charging = false;
    info->is_shutdown_requested = false;
}

void power_off(Power* power) {
    (void)power;
    printf("[POWER] power_off requested (ignored on dev Pi — use sudo poweroff)\n");
    fflush(stdout);
}

void power_reboot(Power* power, PowerBootMode mode) {
    (void)power;
    printf("[POWER] power_reboot requested mode=%d -> restarting flipperpi-os.service\n", (int)mode);
    fflush(stdout);
    int rc = system("sudo systemctl restart flipperpi-os.service >/dev/null 2>&1 &");
    (void)rc;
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
uint8_t version_get_target(const void* v) { (void)v; return 7; }
bool power_is_battery_healthy(Power* power) { (void)power; return true; }
void cli_vcp_enable(void* cli) { (void)cli; }
void cli_vcp_disable(void* cli) { (void)cli; }
uint32_t furi_timer_get_expire_time(FuriTimer* instance) { (void)instance; return 0; }
bool loader_is_locked(void* loader) { (void)loader; return false; }
extern bool loader_start_with_gui_error(void* loader, const char* name, const char* args);
bool loader_start_detached_with_gui_error(void* loader, const char* name, const char* args) {
    return loader_start_with_gui_error(loader, name, args);
}
extern void flippi_request_open_menu(void);
void loader_show_menu(void* loader) {
    (void)loader;
    flippi_request_open_menu();
}

/* ---------- Real Flipper u8g2 display setup hooked to Linux framebuffer ---------- */
extern void fb_linux_present(const uint8_t* u8g2_buf_1024);
extern void ipc_bridge_push_frame(const uint8_t* buf_1024);
extern bool ipc_bridge_vdisp_active(void);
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
        if (ipc_bridge_vdisp_active()) return 1;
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

/* ---------- Real Flipper ViewPort app for RTL-SDR Sub-GHz RX (Read / Config / List) ---------- */
typedef enum {
    SubghzModeRead = 0,
    SubghzModeConfig = 1,
    SubghzModeList = 2,
} SubghzMode;

typedef struct {
    int freq_idx;
    int gain_idx;
    int cfg_row;
    int list_scroll;
    SubghzMode mode;
    FuriMessageQueue* mq;
} SubghzCtx;

static const char* SUBGHZ_FREQS[4] = { "433.92", "315.00", "868.35", "915.00" };
static const char* SUBGHZ_GAINS[5] = { "Auto", "20 dB", "30 dB", "40 dB", "49.6 dB" };

static void subghz_draw_cb(Canvas* canvas, void* ctx) {
    SubghzCtx* s = (SubghzCtx*)ctx;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    if (s->mode == SubghzModeRead) {
        int rx = 0;
        char model[32] = "";
        subghz_sdr_get_status(&rx, model, sizeof(model));
        char line[48];
        snprintf(line, sizeof(line), "RX:%d %s", rx, model);

        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 4, 12, "Read");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 124, 12, AlignRight, AlignBottom, "AM650");
        canvas_draw_line(canvas, 0, 15, 127, 15);
        canvas_set_font(canvas, FontBigNumbers);
        canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignBottom, SUBGHZ_FREQS[s->freq_idx]);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, line);
        elements_button_left(canvas, "Config");
        elements_button_center(canvas, "Freq");
        elements_button_right(canvas, "List");
    } else if (s->mode == SubghzModeConfig) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 4, 12, "Config (RTL-SDR)");
        canvas_draw_line(canvas, 0, 15, 127, 15);
        canvas_set_font(canvas, FontSecondary);
        const char* labels[2] = { "Frequency:", "Gain:" };
        const char* vals[2] = { SUBGHZ_FREQS[s->freq_idx], SUBGHZ_GAINS[s->gain_idx] };
        for (int i = 0; i < 2; i++) {
            int y = 20 + i * 16;
            if (s->cfg_row == i) {
                canvas_set_color(canvas, ColorBlack);
                canvas_draw_box(canvas, 2, y - 1, 124, 13);
                canvas_set_color(canvas, ColorWhite);
            } else {
                canvas_set_color(canvas, ColorBlack);
            }
            canvas_draw_str(canvas, 6, y + 9, labels[i]);
            canvas_draw_str_aligned(canvas, 122, y + 9, AlignRight, AlignBottom, vals[i]);
        }
        canvas_set_color(canvas, ColorBlack);
        elements_button_left(canvas, "Back");
        elements_button_right(canvas, "Change");
    } else {
        char items[16][40];
        int n = subghz_sdr_get_history(items, 16);
        char hdr[32];
        snprintf(hdr, sizeof(hdr), "List (%d)", n);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 4, 12, hdr);
        canvas_draw_line(canvas, 0, 15, 127, 15);
        canvas_set_font(canvas, FontSecondary);
        if (n == 0) {
            canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignBottom, "No signals yet");
            canvas_draw_str_aligned(canvas, 64, 45, AlignCenter, AlignBottom, SUBGHZ_FREQS[s->freq_idx]);
        } else {
            int shown = 0;
            for (int i = s->list_scroll; i < n && shown < 3; i++, shown++) {
                canvas_draw_str(canvas, 4, 27 + shown * 11, items[i]);
            }
        }
        elements_button_left(canvas, "Back");
    }
}

static void subghz_input_cb(InputEvent* ev, void* ctx) {
    SubghzCtx* s = (SubghzCtx*)ctx;
    if (s && s->mq) furi_message_queue_put(s->mq, ev, 0);
}

static int32_t subghz_rtl_app(void* p) {
    (void)p;
    SubghzCtx s = {
        .freq_idx = 0,
        .gain_idx = subghz_sdr_get_gain(),
        .cfg_row = 0,
        .list_scroll = 0,
        .mode = SubghzModeRead,
        .mq = furi_message_queue_alloc(8, sizeof(InputEvent)),
    };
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
            if (ev.type == InputTypeShort) {
                if (s.mode == SubghzModeRead) {
                    if (ev.key == InputKeyBack) running = false;
                    else if (ev.key == InputKeyLeft) s.mode = SubghzModeConfig;
                    else if (ev.key == InputKeyRight) { s.mode = SubghzModeList; s.list_scroll = 0; }
                    else if (ev.key == InputKeyOk || ev.key == InputKeyDown) {
                        s.freq_idx = (s.freq_idx + 1) % 4;
                        subghz_sdr_set_freq(s.freq_idx);
                    } else if (ev.key == InputKeyUp) {
                        s.freq_idx = (s.freq_idx + 3) % 4;
                        subghz_sdr_set_freq(s.freq_idx);
                    }
                } else if (s.mode == SubghzModeConfig) {
                    if (ev.key == InputKeyBack || ev.key == InputKeyLeft) s.mode = SubghzModeRead;
                    else if (ev.key == InputKeyUp || ev.key == InputKeyDown) s.cfg_row = 1 - s.cfg_row;
                    else if (ev.key == InputKeyRight || ev.key == InputKeyOk) {
                        if (s.cfg_row == 0) {
                            s.freq_idx = (s.freq_idx + 1) % 4;
                            subghz_sdr_set_freq(s.freq_idx);
                        } else {
                            s.gain_idx = (s.gain_idx + 1) % 5;
                            subghz_sdr_set_gain(s.gain_idx);
                        }
                    }
                } else {
                    if (ev.key == InputKeyBack || ev.key == InputKeyLeft) s.mode = SubghzModeRead;
                    else if (ev.key == InputKeyDown) s.list_scroll++;
                    else if (ev.key == InputKeyUp && s.list_scroll > 0) s.list_scroll--;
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

/* ---------- Hardware module status dialog (safe dedicated ViewPort, zero dialogs_srv race) ---------- */
typedef struct {
    const char* header;
    const char* line1;
    const char* line2;
    FuriMessageQueue* mq;
} HwDialogCtx;

static void hw_dialog_draw_cb(Canvas* canvas, void* ctx) {
    HwDialogCtx* d = (HwDialogCtx*)ctx;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 14, AlignCenter, AlignBottom, d->header);
    canvas_draw_line(canvas, 6, 17, 121, 17);
    canvas_set_font(canvas, FontSecondary);
    if (d->line1) canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignBottom, d->line1);
    if (d->line2) canvas_draw_str_aligned(canvas, 64, 43, AlignCenter, AlignBottom, d->line2);
    elements_button_left(canvas, "Back");
}

static void hw_dialog_input_cb(InputEvent* ev, void* ctx) {
    HwDialogCtx* d = (HwDialogCtx*)ctx;
    if (d && d->mq) furi_message_queue_put(d->mq, ev, 0);
}

static int32_t show_hw_dialog(const char* header, const char* line1, const char* line2) {
    HwDialogCtx d = {
        .header = header,
        .line1 = line1,
        .line2 = line2,
        .mq = furi_message_queue_alloc(8, sizeof(InputEvent)),
    };
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, hw_dialog_draw_cb, &d);
    view_port_input_callback_set(vp, hw_dialog_input_cb, &d);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    bool running = true;
    while (running) {
        InputEvent ev;
        if (furi_message_queue_get(d.mq, &ev, 200) == FuriStatusOk) {
            if (ev.type == InputTypeShort && (ev.key == InputKeyBack || ev.key == InputKeyLeft || ev.key == InputKeyOk)) {
                running = false;
            }
        }
    }

    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(d.mq);
    return 0;
}

static int32_t lfrfid_stub_app(void* p) { (void)p; return show_hw_dialog("125 kHz RFID", "Connect 125 kHz", "RFID coil module"); }
static int32_t nfc_stub_app(void* p)    { (void)p; return show_hw_dialog("NFC", "Connect PN532 or", "ST25R3916 (SPI)"); }
static int32_t ir_stub_app(void* p)     { (void)p; return show_hw_dialog("Infrared", "Connect IR LED /", "RX to RP1 GPIO"); }
static int32_t ibutton_stub_app(void* p){ (void)p; return show_hw_dialog("iButton", "Connect 1-Wire", "probe to GPIO"); }
static int32_t badusb_stub_app(void* p) { (void)p; return show_hw_dialog("Bad USB", "Enable dwc2 USB", "gadget overlay"); }
static int32_t u2f_stub_app(void* p)    { (void)p; return show_hw_dialog("U2F", "Enable dwc2 USB", "HID gadget"); }

/* Real Flipper /ext/apps file browser for the "Apps" menu entry */
static int32_t apps_browser_app(void* p) {
    (void)p;
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    FuriString* path = furi_string_alloc_set("/ext/apps");
    DialogsFileBrowserOptions opts;
    dialog_file_browser_set_basic_options(&opts, "", &I_file_10px);
    opts.base_path = "/ext/apps";
    opts.hide_dot_files = true;
    dialog_file_browser_show(dialogs, path, path, &opts);
    furi_string_free(path);
    furi_record_close(RECORD_DIALOGS);
    return 0;
}

/* ---------- Real Flipper main menu registry (full stock order!) ---------- */
extern int32_t about_settings_app(void* p);
extern int32_t passport_app(void* p);
extern int32_t bt_pair_settings_app(void* p);
extern int32_t archive_app(void* p);
extern int32_t gpio_app(void* p);
extern int32_t clock_settings(void* p);
extern int32_t notification_settings_app(void* p);
extern int32_t power_settings_app(void* p);
extern int32_t storage_settings_app(void* p);
extern int32_t system_settings_app(void* p);
extern int32_t desktop_settings_app(void* p);
extern int32_t expansion_settings_app(void* p);

const FlipperInternalApplication FLIPPER_APPS[] = {
    { subghz_rtl_app,   "Sub-GHz",      "subghz",   4096, &I_sub1_10px,     FlipperInternalApplicationFlagDefault },
    { lfrfid_stub_app,  "125 kHz RFID", "lfrfid",   2048, &I_125_10px,      FlipperInternalApplicationFlagDefault },
    { nfc_stub_app,     "NFC",          "nfc",      2048, &I_Nfc_10px,      FlipperInternalApplicationFlagDefault },
    { ir_stub_app,      "Infrared",     "infrared", 2048, &I_ir_10px,       FlipperInternalApplicationFlagDefault },
    { gpio_app,         "GPIO",         "gpio",     2048, &I_settings_10px, FlipperInternalApplicationFlagDefault },
    { ibutton_stub_app, "iButton",      "ibutton",  2048, &I_ibutt_10px,    FlipperInternalApplicationFlagDefault },
    { badusb_stub_app,  "Bad USB",      "badusb",   2048, &I_badusb_10px,   FlipperInternalApplicationFlagDefault },
    { u2f_stub_app,     "U2F",          "u2f",      2048, &I_file_10px,     FlipperInternalApplicationFlagDefault },
    { archive_app,      "Archive",      "archive",  4096, &I_dir_10px,      FlipperInternalApplicationFlagDefault },
    { passport_app,     "Passport",     "passport", 2048, &I_settings_10px, FlipperInternalApplicationFlagDefault },
};
const size_t FLIPPER_APPS_COUNT = sizeof(FLIPPER_APPS) / sizeof(FLIPPER_APPS[0]);

const FlipperInternalApplication FLIPPER_SETTINGS_APPS[] = {
    { bt_pair_settings_app,      "Bluetooth",            "bt_pair",  4096, &I_Bluetooth_Idle_5x8, FlipperInternalApplicationFlagDefault },
    { clock_settings,            "Clock & Alarm",        "clock",    2048, &I_settings_10px,      FlipperInternalApplicationFlagDefault },
    { desktop_settings_app,      "Desktop",              "desktop",  2048, &I_settings_10px,      FlipperInternalApplicationFlagDefault },
    { notification_settings_app, "LCD and Notifications","notif",    2048, &I_settings_10px,      FlipperInternalApplicationFlagDefault },
    { storage_settings_app,      "Storage",              "storage",  2048, &I_settings_10px,      FlipperInternalApplicationFlagDefault },
    { power_settings_app,        "Power",                "power",    2048, &I_settings_10px,      FlipperInternalApplicationFlagDefault },
    { system_settings_app,       "System",               "system",   2048, &I_settings_10px,      FlipperInternalApplicationFlagDefault },
    { expansion_settings_app,    "Expansion Modules",    "expansion",2048, &I_settings_10px,      FlipperInternalApplicationFlagDefault },
    { about_settings_app,        "About",                "about",    2048, &I_settings_10px,      FlipperInternalApplicationFlagDefault },
};
const size_t FLIPPER_SETTINGS_APPS_COUNT = sizeof(FLIPPER_SETTINGS_APPS) / sizeof(FLIPPER_SETTINGS_APPS[0]);

const FlipperExternalApplication FLIPPER_EXTERNAL_APPS[] = { { NULL, NULL, NULL } };
const size_t FLIPPER_EXTERNAL_APPS_COUNT = 0;

static pthread_mutex_t g_loader_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile bool g_app_running = false;
static uint32_t g_last_launch_ms = 0;

bool loader_is_app_running(void) {
    pthread_mutex_lock(&g_loader_lock);
    bool r = g_app_running;
    pthread_mutex_unlock(&g_loader_lock);
    return r;
}

static void* app_runner_pthread(void* ctx) {
    const FlipperInternalApplication* entry = (const FlipperInternalApplication*)ctx;
    if (entry && entry->app) {
        printf("[LOADER] Running Flipper app: %s\n", entry->name);
        fflush(stdout);
        entry->app(NULL);
        printf("[LOADER] Exited Flipper app: %s\n", entry->name);
        fflush(stdout);
    }
    pthread_mutex_lock(&g_loader_lock);
    g_app_running = false;
    g_last_launch_ms = furi_get_tick();
    pthread_mutex_unlock(&g_loader_lock);
    return NULL;
}

static bool launch_entry_locked(const FlipperInternalApplication* entry) {
    pthread_mutex_lock(&g_loader_lock);
    uint32_t now = furi_get_tick();
    /* Guard against duplicate launches and rapid bounce after exit */
    if (g_app_running || (now - g_last_launch_ms) < 250) {
        pthread_mutex_unlock(&g_loader_lock);
        return false;
    }
    g_app_running = true;
    pthread_mutex_unlock(&g_loader_lock);

    pthread_t th;
    if (pthread_create(&th, NULL, app_runner_pthread, (void*)entry) != 0) {
        pthread_mutex_lock(&g_loader_lock);
        g_app_running = false;
        pthread_mutex_unlock(&g_loader_lock);
        return false;
    }
    pthread_detach(th);
    return true;
}

static const FlipperInternalApplication APPS_BROWSER_ENTRY = {
    apps_browser_app, "Apps", "apps", 4096, &I_dir_10px, FlipperInternalApplicationFlagDefault
};

bool loader_start_with_gui_error(void* loader, const char* name, const char* args) {
    (void)loader; (void)args;
    if (!name) return false;
    if (strcmp(name, "Apps") == 0) {
        return launch_entry_locked(&APPS_BROWSER_ENTRY);
    }
    for (size_t i = 0; i < FLIPPER_APPS_COUNT; i++) {
        if (strcmp(FLIPPER_APPS[i].name, name) == 0) {
            return launch_entry_locked(&FLIPPER_APPS[i]);
        }
    }
    for (size_t i = 0; i < FLIPPER_SETTINGS_APPS_COUNT; i++) {
        if (strcmp(FLIPPER_SETTINGS_APPS[i].name, name) == 0) {
            return launch_entry_locked(&FLIPPER_SETTINGS_APPS[i]);
        }
    }
    printf("[LOADER] App not yet linked: %s\n", name);
    fflush(stdout);
    return false;
}

#include <expansion/expansion_settings.h>
/* ---------- Linux usb_uart_bridge backend for real stock GPIO app ---------- */
typedef struct {
    uint8_t vcp_ch;
    uint8_t uart_ch;
    uint8_t flow_pins;
    uint8_t baudrate_mode;
    uint32_t baudrate;
} UsbUartConfigLinux;
typedef struct {
    uint32_t rx_cnt;
    uint32_t tx_cnt;
    uint32_t baudrate_cur;
} UsbUartStateLinux;
static UsbUartConfigLinux g_usb_uart_cfg = { 0, 0, 0, 0, 115200 };
static UsbUartStateLinux g_usb_uart_state = { 0, 0, 115200 };
void* usb_uart_enable(UsbUartConfigLinux* cfg) { if (cfg) g_usb_uart_cfg = *cfg; return &g_usb_uart_cfg; }
void usb_uart_disable(void* br) { (void)br; }
void usb_uart_set_config(void* br, UsbUartConfigLinux* cfg) { (void)br; if (cfg) g_usb_uart_cfg = *cfg; }
void usb_uart_get_config(void* br, UsbUartConfigLinux* cfg) { (void)br; if (cfg) *cfg = g_usb_uart_cfg; }
void usb_uart_get_state(void* br, UsbUartStateLinux* st) { (void)br; if (st) *st = g_usb_uart_state; }

void expansion_settings_load(ExpansionSettings* settings) {
    if (settings) settings->uart_index = 2; /* None */
}
void expansion_settings_save(const ExpansionSettings* settings) { (void)settings; }
void expansion_set_listen_serial(void* expansion, int serial_id) { (void)expansion; (void)serial_id; }
void expansion_disable(void* expansion) { (void)expansion; }
void expansion_enable(void* expansion) { (void)expansion; }
bool power_is_otg_enabled(Power* power) { (void)power; return true; }
void power_enable_otg(Power* power, bool enable) { (void)power; (void)enable; }
void notification_message(NotificationApp* app, const NotificationSequence* sequence) { (void)app; (void)sequence; }
void notification_internal_message(NotificationApp* app, const NotificationSequence* sequence) { (void)app; (void)sequence; }
void notification_message_block(NotificationApp* app, const NotificationSequence* sequence) { (void)app; (void)sequence; }
void notification_message_save_settings(NotificationApp* app) { (void)app; }
const char* storage_file_get_error_desc(File* file) { (void)file; return "OK"; }
