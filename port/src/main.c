#include <furi.h>
#include <furi_hal.h>
#include <gui/canvas.h>
#include <gui/canvas_i.h>
#include <gui/elements.h>
#include <gui/icon.h>
#include <input/input.h>
#include <storage/storage.h>
#include <assets_icons.h>
#include <toolbox/compress.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int fb_linux_init(const char* path);
void fb_linux_present(const uint8_t* u8g2_buf_1024);
void fb_linux_close(void);
int ipc_bridge_start(FuriMessageQueue* input_mq);
void ipc_bridge_push_frame(const uint8_t* buf_1024);
float furi_hal_power_get_cpu_temp(void);
void subghz_sdr_start(int freq_idx);
void subghz_sdr_set_freq(int freq_idx);
void subghz_sdr_stop(void);
void subghz_sdr_get_status(int* rx_count, char* model_out, size_t model_sz);

static uint8_t noop_byte(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) { return 1; }
static uint8_t noop_gpio(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) { return 1; }
static const u8x8_display_info_t flipper_display_info = {
    .tile_width = 16,
    .tile_height = 8,
    .pixel_width = 128,
    .pixel_height = 64,
};
static uint8_t flipper_display_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    if (msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) {
        u8x8_d_helper_display_setup_memory(u8x8, &flipper_display_info);
    }
    return 1;
}

typedef struct {
    const char* name;
    const Icon* icon;
    int kind; /* 0=module, 1=archive, 2=settings, 3=passport, 4=subghz */
    const char* line1;
    const char* line2;
} MenuItem;

/* Stock Flipper Zero Main Menu order */
static const MenuItem MENU[] = {
    { "Sub-GHz",      &I_sub1_10px,     4, "433.92 MHz  AM650", "RTL-SDR RX ready" },
    { "125 kHz RFID", &I_125_10px,      0, "125 kHz RFID",      "No RFID coil" },
    { "NFC",          &I_Nfc_10px,      0, "NFC",               "No NFC reader" },
    { "Infrared",     &I_ir_10px,       0, "Infrared",          "No IR LED/RX" },
    { "GPIO",         &I_settings_10px, 0, "GPIO",              "RP1 40-pin header" },
    { "iButton",      &I_ibutt_10px,    0, "iButton",           "No 1-Wire probe" },
    { "Bad USB",      &I_badusb_10px,   0, "Bad USB",           "USB gadget ready" },
    { "Settings",     &I_settings_10px, 2, "About",             "FZ.1-RPi5" },
    { "Apps",         &I_dir_10px,      1, "/ext/apps",         "" },
};
#define MENU_COUNT ((int)(sizeof(MENU) / sizeof(MENU[0])))

typedef enum {
    ScreenDesktop = 0,
    ScreenMenu,
    ScreenApp,
} ScreenMode;

static const Icon* desktop_frames[] = {
    &I_DolphinWait_59x54,
    &I_DolphinReadingSuccess_59x63,
    &I_DolphinWait_59x54,
};

static int count_dir_entries(const char* vpath, char names[12][24], int max_n) {
    File* dir = storage_file_alloc(NULL);
    int n = 0;
    if (storage_dir_open(dir, vpath)) {
        FileInfo info;
        char name[64];
        while (n < max_n && storage_dir_read(dir, &info, name, sizeof(name))) {
            snprintf(names[n], 24, "%.22s", name);
            n++;
        }
        storage_dir_close(dir);
    }
    storage_file_free(dir);
    return n;
}

static void render_stock_status_bar(Canvas* canvas) {
    /* Exact stock Flipper Zero top bar layout: SD + BT left, battery right */
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_icon(canvas, 2, 1, &I_SDcardMounted_11x8);
    canvas_draw_icon(canvas, 16, 1, &I_Bluetooth_Connected_16x8);

    /* Right-aligned battery icon with full charge fill */
    canvas_draw_icon(canvas, 100, 1, &I_Battery_26x8);
    canvas_draw_box(canvas, 102, 3, 19, 4);

    /* Subtle horizontal hairline under status bar */
    canvas_draw_line(canvas, 0, 10, 127, 10);
}

static void render_frame(Canvas* canvas, ScreenMode mode, int menu_idx, int active_app, int scroll, int anim_tick) {
    canvas_clear(canvas);

    if (mode == ScreenDesktop) {
        render_stock_status_bar(canvas);
        /* Clean stock Flipper Dolphin desktop (no debug/port text) */
        const Icon* dolphin = desktop_frames[(anim_tick / 6) % 3];
        int dx = (128 - (int)icon_get_width(dolphin)) / 2;
        int dy = 64 - (int)icon_get_height(dolphin);
        if (dy < 11) dy = 11;
        canvas_draw_icon(canvas, dx, dy, dolphin);
    } else if (mode == ScreenMenu) {
        /* Exact stock Flipper Main Menu: 3 visible rows, rounded selection box, scrollbar */
        int start = menu_idx - 1;
        if (start < 0) start = 0;
        if (start > MENU_COUNT - 3) start = MENU_COUNT - 3;

        canvas_set_font(canvas, FontPrimary);
        for (int i = 0; i < 3; i++) {
            int idx = start + i;
            if (idx >= MENU_COUNT) break;
            int y = 4 + i * 20;
            if (idx == menu_idx) {
                canvas_set_color(canvas, ColorBlack);
                elements_slightly_rounded_box(canvas, 1, y, 121, 18);
                canvas_set_color(canvas, ColorWhite);
                canvas_draw_icon(canvas, 6, y + 4, MENU[idx].icon);
                canvas_draw_str(canvas, 22, y + 13, MENU[idx].name);
                canvas_set_color(canvas, ColorBlack);
            } else {
                canvas_set_color(canvas, ColorBlack);
                canvas_draw_icon(canvas, 6, y + 4, MENU[idx].icon);
                canvas_draw_str(canvas, 22, y + 13, MENU[idx].name);
            }
        }
        elements_scrollbar(canvas, menu_idx, MENU_COUNT);
    } else if (mode == ScreenApp && active_app >= 0) {
        const MenuItem* item = &MENU[active_app];
        if (item->kind == 1) {
            /* Archive browser backed by real POSIX /ext (~/flipperpi/sd_root) */
            char names[12][24];
            int count = count_dir_entries("/ext", names, 12);
            canvas_set_color(canvas, ColorBlack);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str(canvas, 4, 12, "Browser");
            canvas_draw_line(canvas, 0, 15, 127, 15);
            canvas_set_font(canvas, FontSecondary);
            int s = scroll;
            if (s > count - 4) s = count - 4;
            if (s < 0) s = 0;
            for (int i = 0; i < 4 && (s + i) < count; i++) {
                int y = 18 + i * 11;
                if (i == 0) {
                    canvas_set_color(canvas, ColorBlack);
                    elements_slightly_rounded_box(canvas, 1, y, 121, 11);
                    canvas_set_color(canvas, ColorWhite);
                    canvas_draw_icon(canvas, 4, y + 1, &I_dir_10px);
                    canvas_draw_str(canvas, 17, y + 9, names[s + i]);
                    canvas_set_color(canvas, ColorBlack);
                } else {
                    canvas_draw_icon(canvas, 4, y + 1, &I_dir_10px);
                    canvas_draw_str(canvas, 17, y + 9, names[s + i]);
                }
            }
            if (count > 0) elements_scrollbar(canvas, s, count);
        } else if (item->kind == 2) {
            /* Stock Flipper Passport card view inside Settings */
            canvas_draw_icon(canvas, 0, 46, &I_passport_bottom_128x18);
            canvas_draw_icon(canvas, 0, 0, &I_passport_left_6x46);
            canvas_draw_icon(canvas, 10, 0, &I_passport_happy1_46x49);
            canvas_set_color(canvas, ColorBlack);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str(canvas, 62, 16, "Pi0");
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 62, 28, "Mood: Happy");
            canvas_draw_str(canvas, 62, 39, "Level: 1");
            elements_progress_bar(canvas, 62, 43, 58, 0.45f);
        } else if (item->kind == 4) {
            /* Stock Flipper Sub-GHz Read layout wired directly to live RTL-SDR Blog V4 (rtl_433) */
            static const char* freqs[] = { "433.92", "315.00", "868.35", "915.00" };
            int fidx = scroll % 4;
            if (fidx < 0) fidx += 4;
            int rx_count = 0;
            char model[32] = "";
            subghz_sdr_get_status(&rx_count, model, sizeof(model));
            char status_line[48];
            snprintf(status_line, sizeof(status_line), "RX:%d  %s", rx_count, model);

            canvas_set_color(canvas, ColorBlack);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str(canvas, 4, 12, "Read");
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(canvas, 124, 12, AlignRight, AlignBottom, "AM650");
            canvas_draw_line(canvas, 0, 15, 127, 15);
            canvas_set_font(canvas, FontBigNumbers);
            canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignBottom, freqs[fidx]);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, status_line);
            elements_button_left(canvas, "Config");
            elements_button_right(canvas, "List");
        } else {
            canvas_set_color(canvas, ColorBlack);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str(canvas, 4, 16, item->line1);
            canvas_draw_line(canvas, 0, 19, 127, 19);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 4, 36, item->line2);
            elements_button_left(canvas, "Back");
        }
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("[OS] FlipperPi native aarch64 OS (1:1 stock Canvas + assets_icons + storage_posix)\n");

    u8g2_t u8g2;
    uint8_t tile_buf_height;
    uint8_t* buf_ptr;
    u8g2_SetupDisplay(&u8g2, flipper_display_cb, u8x8_cad_001, noop_byte, noop_gpio);
    buf_ptr = u8g2_m_16_8_f(&tile_buf_height);
    u8g2_SetupBuffer(&u8g2, buf_ptr, tile_buf_height, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
    u8g2_InitDisplay(&u8g2);
    u8g2_SetPowerSave(&u8g2, 0);

    Canvas canvas;
    memset(&canvas, 0, sizeof(canvas));
    canvas.fb = u8g2;
    canvas.width = 128;
    canvas.height = 64;
    canvas.offset_x = 0;
    canvas.offset_y = 0;
    canvas.orientation = CanvasOrientationHorizontal;
    canvas.compress_icon = compress_icon_alloc(128 * 64 / 8);
    canvas.mutex = furi_mutex_alloc(FuriMutexTypeRecursive);

    fb_linux_init("/dev/fb0");
    FuriMessageQueue* input_mq = furi_message_queue_alloc(16, sizeof(InputEvent));
    ipc_bridge_start(input_mq);

    ScreenMode mode = ScreenDesktop;
    int menu_idx = 0;
    int active_app = -1;
    int scroll = 0;
    int anim_tick = 0;
    uint8_t prev_buf[1024] = {0};

    while (1) {
        render_frame(&canvas, mode, menu_idx, active_app, scroll, anim_tick);
        const uint8_t* buf = u8g2_GetBufferPtr(&canvas.fb);
        if (memcmp(buf, prev_buf, 1024) != 0) {
            memcpy(prev_buf, buf, 1024);
            fb_linux_present(buf);
            ipc_bridge_push_frame(buf);
        }

        InputEvent ev;
        if (furi_message_queue_get(input_mq, &ev, 400) == FuriStatusOk) {
            if (ev.type == InputTypePress) {
                if (mode == ScreenDesktop) {
                    if (ev.key == InputKeyOk || ev.key == InputKeyDown || ev.key == InputKeyRight) {
                        mode = ScreenMenu;
                    } else if (ev.key == InputKeyUp) {
                        active_app = 7; /* quick jump to Passport, like stock Flipper */
                        mode = ScreenApp;
                    }
                } else if (mode == ScreenMenu) {
                    if (ev.key == InputKeyUp) menu_idx = (menu_idx - 1 + MENU_COUNT) % MENU_COUNT;
                    else if (ev.key == InputKeyDown) menu_idx = (menu_idx + 1) % MENU_COUNT;
                    else if (ev.key == InputKeyOk) {
                        active_app = menu_idx;
                        scroll = 0;
                        mode = ScreenApp;
                        if (MENU[active_app].kind == 4) subghz_sdr_start(0);
                    }
                    else if (ev.key == InputKeyBack) mode = ScreenDesktop;
                } else if (mode == ScreenApp) {
                    if (ev.key == InputKeyBack) {
                        if (active_app >= 0 && MENU[active_app].kind == 4) subghz_sdr_stop();
                        mode = ScreenMenu;
                    }
                    else if (ev.key == InputKeyDown || ev.key == InputKeyRight) {
                        scroll++;
                        if (active_app >= 0 && MENU[active_app].kind == 4) subghz_sdr_set_freq(scroll);
                    }
                    else if (ev.key == InputKeyUp || ev.key == InputKeyLeft) {
                        scroll--;
                        if (active_app >= 0 && MENU[active_app].kind == 4) subghz_sdr_set_freq(scroll);
                    }
                }
            }
        } else {
            anim_tick++;
        }
    }

    fb_linux_close();
    furi_message_queue_free(input_mq);
    return 0;
}
