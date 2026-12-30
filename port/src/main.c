#include "furi_posix.h"
#include "u8g2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int fb_linux_init(const char* path);
void fb_linux_present(const uint8_t* u8g2_buf_1024);
void fb_linux_close(void);
int ipc_bridge_start(FuriMessageQueue* input_mq);
void ipc_bridge_push_frame(const uint8_t* buf_1024);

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
    const char* status;
} AppEntry;

static const AppEntry APPS[] = {
    { "Sub-GHz",      "No CC1101 SPI module" },
    { "125 kHz RFID", "No RFID coil" },
    { "NFC",          "No ST25R3916/PN532" },
    { "Infrared",     "No IR LED/RX on GPIO" },
    { "GPIO",         "RP1 GPIO ready" },
    { "iButton",      "No 1-Wire probe" },
    { "Bad USB",      "USB gadget ready" },
    { "Archive",      "~/flipperpi/sd_root" },
    { "Bluetooth",    "Flipper Pi0 (BLE RPC)" },
    { "System Info",  "RPi 5 8GB / Linux" },
};
#define APP_COUNT (sizeof(APPS) / sizeof(APPS[0]))

typedef enum {
    ScreenDesktop = 0,
    ScreenMenu,
    ScreenApp,
} ScreenMode;

static void render_ui(u8g2_t* u8g2, ScreenMode mode, int menu_idx, int active_app) {
    u8g2_ClearBuffer(u8g2);
    u8g2_SetDrawColor(u8g2, 1);

    // Real Flipper u8g2 status bar
    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    char tbuf[16];
    strftime(tbuf, sizeof(tbuf), "%H:%M", tm_info);
    char tempbuf[16];
    snprintf(tempbuf, sizeof(tempbuf), "%.0fC", furi_hal_power_get_cpu_temp());

    u8g2_SetFont(u8g2, u8g2_font_haxrcorp4089_tr);
    u8g2_DrawStr(u8g2, 2, 9, tbuf);
    u8g2_DrawStr(u8g2, 46, 9, "BT");
    u8g2_DrawStr(u8g2, 102, 9, tempbuf);
    u8g2_DrawHLine(u8g2, 0, 11, 128);

    if (mode == ScreenDesktop) {
        u8g2_DrawRFrame(u8g2, 2, 15, 124, 47, 4);
        u8g2_SetFont(u8g2, u8g2_font_helvB08_tr);
        u8g2_DrawStr(u8g2, 14, 30, "Flipper Pi0 (u8g2)");
        u8g2_SetFont(u8g2, u8g2_font_haxrcorp4089_tr);
        u8g2_DrawStr(u8g2, 14, 43, "Native aarch64 Port");
        u8g2_DrawStr(u8g2, 14, 55, "OK: Menu   Arrows");
    } else if (mode == ScreenMenu) {
        int start = menu_idx - 1;
        if (start < 0) start = 0;
        if (start > (int)APP_COUNT - 3) start = (int)APP_COUNT - 3;
        u8g2_SetFont(u8g2, u8g2_font_helvB08_tr);
        for (int i = 0; i < 3; i++) {
            int idx = start + i;
            if (idx >= (int)APP_COUNT) break;
            int y = 16 + i * 16;
            if (idx == menu_idx) {
                u8g2_DrawRBox(u8g2, 2, y, 124, 14, 2);
                u8g2_SetDrawColor(u8g2, 0);
                u8g2_DrawStr(u8g2, 8, y + 11, APPS[idx].name);
                u8g2_SetDrawColor(u8g2, 1);
            } else {
                u8g2_DrawStr(u8g2, 8, y + 11, APPS[idx].name);
            }
        }
    } else if (mode == ScreenApp && active_app >= 0) {
        u8g2_SetFont(u8g2, u8g2_font_helvB08_tr);
        u8g2_DrawStr(u8g2, 6, 26, APPS[active_app].name);
        u8g2_DrawHLine(u8g2, 4, 30, 120);
        u8g2_SetFont(u8g2, u8g2_font_haxrcorp4089_tr);
        u8g2_DrawStr(u8g2, 6, 43, APPS[active_app].status);
        u8g2_DrawStr(u8g2, 6, 57, "BACK: Menu");
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("[OS] FlipperPi native aarch64 OS starting...\n");

    u8g2_t u8g2;
    uint8_t tile_buf_height;
    uint8_t* buf_ptr;
    u8g2_SetupDisplay(&u8g2, flipper_display_cb, u8x8_cad_001, noop_byte, noop_gpio);
    buf_ptr = u8g2_m_16_8_f(&tile_buf_height);
    u8g2_SetupBuffer(&u8g2, buf_ptr, tile_buf_height, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
    u8g2_InitDisplay(&u8g2);
    u8g2_SetPowerSave(&u8g2, 0);

    fb_linux_init("/dev/fb0");
    FuriMessageQueue* input_mq = furi_message_queue_alloc(16, sizeof(InputEvent));
    ipc_bridge_start(input_mq);

    ScreenMode mode = ScreenDesktop;
    int menu_idx = 0;
    int active_app = -1;
    uint8_t prev_buf[1024] = {0};

    while (1) {
        render_ui(&u8g2, mode, menu_idx, active_app);
        const uint8_t* buf = u8g2_GetBufferPtr(&u8g2);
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
                    if (ev.key == InputKeyUp) menu_idx = (menu_idx - 1 + (int)APP_COUNT) % (int)APP_COUNT;
                    else if (ev.key == InputKeyDown) menu_idx = (menu_idx + 1) % (int)APP_COUNT;
                    else if (ev.key == InputKeyOk) { active_app = menu_idx; mode = ScreenApp; }
                    else if (ev.key == InputKeyBack) mode = ScreenDesktop;
                } else if (mode == ScreenApp) {
                    if (ev.key == InputKeyBack) mode = ScreenMenu;
                }
            }
        }
    }

    fb_linux_close();
    furi_message_queue_free(input_mq);
    return 0;
}
