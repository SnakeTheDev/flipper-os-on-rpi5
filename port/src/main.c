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
    const char* detail;
    int kind; /* 0=info, 1=archive, 2=about, 3=passport */
} MenuItem;

static const MenuItem MENU[] = {
    { "Sub-GHz",      &I_sub1_10px,     "Needs CC1101 / RTL-SDR", 0 },
    { "125 kHz RFID", &I_125_10px,      "Needs RFID coil",        0 },
    { "NFC",          &I_Nfc_10px,      "Needs ST25R3916/PN532",  0 },
    { "Infrared",     &I_ir_10px,       "Needs IR LED/RX GPIO",   0 },
    { "GPIO",         &I_settings_10px, "RP1 GPIO ready",         0 },
    { "iButton",      &I_ibutt_10px,    "Needs 1-Wire probe",     0 },
    { "Bad USB",      &I_badusb_10px,   "USB gadget ready",       0 },
    { "Archive",      &I_dir_10px,      "/ext (sd_root)",         1 },
    { "Passport",     &I_passport_happy1_46x49, "Flipper Pi0",    3 },
    { "About",        &I_settings_10px, "RPi 5 8GB / Linux",      2 },
};
#define MENU_COUNT ((int)(sizeof(MENU) / sizeof(MENU[0])))

typedef enum {
    ScreenDesktop = 0,
    ScreenMenu,
    ScreenApp,
} ScreenMode;

static int count_dir_entries(const char* vpath, char names[8][24], int max_n) {
    File* dir = storage_file_alloc(NULL);
    int n = 0;
    if (storage_dir_open(dir, vpath)) {
        FileInfo info;
        char name[64];
        while (n < max_n && storage_dir_read(dir, &info, name, sizeof(name))) {
            snprintf(names[n], 24, "%s%s", (info.flags & FSF_DIRECTORY) ? "/" : "", name);
            n++;
        }
        storage_dir_close(dir);
    }
    storage_file_free(dir);
    return n;
}

static void render_status_bar(Canvas* canvas) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    char tbuf[16];
    snprintf(tbuf, sizeof(tbuf), "%02u:%02u", dt.hour, dt.minute);

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_icon(canvas, 2, 1, &I_SDcardMounted_11x8);
    canvas_draw_icon(canvas, 16, 1, &I_Bluetooth_Connected_16x8);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 8, AlignCenter, AlignBottom, tbuf);

    char tempbuf[12];
    snprintf(tempbuf, sizeof(tempbuf), "%.0fC", furi_hal_power_get_cpu_temp());
    canvas_draw_str_aligned(canvas, 98, 8, AlignRight, AlignBottom, tempbuf);
    canvas_draw_icon(canvas, 100, 1, &I_Battery_26x8);
    canvas_draw_box(canvas, 102, 3, 19, 4);
    canvas_draw_line(canvas, 0, 10, 127, 10);
}

static void render_frame(Canvas* canvas, ScreenMode mode, int menu_idx, int active_app, int archive_scroll) {
    canvas_clear(canvas);
    render_status_bar(canvas);

    if (mode == ScreenDesktop) {
        canvas_draw_icon(canvas, 4, 10, &I_DolphinWait_59x54);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 66, 28, "Flipper Pi0");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 66, 40, "Real Canvas");
        canvas_draw_str(canvas, 66, 51, "u8g2 + furi");
        elements_button_center(canvas, "Menu");
    } else if (mode == ScreenMenu) {
        int start = menu_idx - 1;
        if (start < 0) start = 0;
        if (start > MENU_COUNT - 3) start = MENU_COUNT - 3;
        canvas_set_font(canvas, FontSecondary);
        for (int i = 0; i < 3; i++) {
            int idx = start + i;
            if (idx >= MENU_COUNT) break;
            int y = 13 + i * 16;
            if (idx == menu_idx) {
                canvas_set_color(canvas, ColorBlack);
                elements_slightly_rounded_box(canvas, 1, y, 122, 14);
                canvas_set_color(canvas, ColorWhite);
                if (MENU[idx].kind != 3) canvas_draw_icon(canvas, 5, y + 2, MENU[idx].icon);
                canvas_draw_str(canvas, 20, y + 11, MENU[idx].name);
                canvas_set_color(canvas, ColorBlack);
            } else {
                canvas_set_color(canvas, ColorBlack);
                if (MENU[idx].kind != 3) canvas_draw_icon(canvas, 5, y + 2, MENU[idx].icon);
                canvas_draw_str(canvas, 20, y + 11, MENU[idx].name);
            }
        }
        elements_scrollbar(canvas, menu_idx, MENU_COUNT);
    } else if (mode == ScreenApp && active_app >= 0) {
        const MenuItem* item = &MENU[active_app];
        if (item->kind == 1) {
            /* Real POSIX storage Archive listing of /ext (~/flipperpi/sd_root) */
            char names[8][24];
            int count = count_dir_entries("/ext", names, 8);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str(canvas, 4, 21, "Archive /ext");
            canvas_set_font(canvas, FontSecondary);
            int s = archive_scroll;
            if (s > count - 3) s = count - 3;
            if (s < 0) s = 0;
            for (int i = 0; i < 3 && (s + i) < count; i++) {
                canvas_draw_str(canvas, 8, 33 + i * 10, names[s + i]);
            }
            if (count == 0) canvas_draw_str(canvas, 8, 38, "(empty)");
            elements_button_left(canvas, "Back");
        } else if (item->kind == 2) {
            uint64_t total = 0, free_b = 0;
            storage_common_fs_info(NULL, "/ext", &total, &free_b);
            char sbuf[40];
            snprintf(sbuf, sizeof(sbuf), "SD Free: %llu GB", (unsigned long long)(free_b / (1024ULL * 1024ULL * 1024ULL)));
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str(canvas, 4, 22, "Flipper Pi0");
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 4, 34, "RPi 5 8GB (aarch64)");
            canvas_draw_str(canvas, 4, 45, sbuf);
            canvas_draw_str(canvas, 4, 56, "BLE: BlueZ RPC 0.25");
        } else if (item->kind == 3) {
            canvas_draw_icon(canvas, 6, 13, &I_passport_happy1_46x49);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str(canvas, 58, 28, "Pi0");
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 58, 40, "Lv. 1  RPi5");
            canvas_draw_str(canvas, 58, 52, "100% Healthy");
        } else {
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str(canvas, 4, 24, item->name);
            canvas_draw_line(canvas, 4, 27, 123, 27);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 4, 42, item->detail);
            elements_button_left(canvas, "Back");
        }
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("[OS] FlipperPi native aarch64 OS (real Canvas + elements + assets_icons + storage_posix)\n");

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
    int archive_scroll = 0;
    uint8_t prev_buf[1024] = {0};

    while (1) {
        render_frame(&canvas, mode, menu_idx, active_app, archive_scroll);
        const uint8_t* buf = u8g2_GetBufferPtr(&canvas.fb);
        if (memcmp(buf, prev_buf, 1024) != 0) {
            memcpy(prev_buf, buf, 1024);
            fb_linux_present(buf);
            ipc_bridge_push_frame(buf);
        }

        InputEvent ev;
        if (furi_message_queue_get(input_mq, &ev, 500) == FuriStatusOk) {
            if (ev.type == InputTypePress) {
                if (mode == ScreenDesktop) {
                    if (ev.key == InputKeyOk || ev.key == InputKeyDown || ev.key == InputKeyRight) {
                        mode = ScreenMenu;
                    }
                } else if (mode == ScreenMenu) {
                    if (ev.key == InputKeyUp) menu_idx = (menu_idx - 1 + MENU_COUNT) % MENU_COUNT;
                    else if (ev.key == InputKeyDown) menu_idx = (menu_idx + 1) % MENU_COUNT;
                    else if (ev.key == InputKeyOk) { active_app = menu_idx; archive_scroll = 0; mode = ScreenApp; }
                    else if (ev.key == InputKeyBack) mode = ScreenDesktop;
                } else if (mode == ScreenApp) {
                    if (ev.key == InputKeyBack || ev.key == InputKeyLeft) mode = ScreenMenu;
                    else if (ev.key == InputKeyDown) archive_scroll++;
                    else if (ev.key == InputKeyUp && archive_scroll > 0) archive_scroll--;
                }
            }
        }
    }

    fb_linux_close();
    furi_message_queue_free(input_mq);
    return 0;
}
