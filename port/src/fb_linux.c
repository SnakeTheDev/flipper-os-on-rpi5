#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

#define FB_W 1920
#define FB_H 1080
#define LCD_W 128
#define LCD_H 64
#define SCALE 14
#define OFF_X ((FB_W - LCD_W * SCALE) / 2)
#define OFF_Y ((FB_H - LCD_H * SCALE) / 2)
#define ORANGE_565 0xFC00
#define BORDER_565 0x1040
#define BG_565     0x0000

static int fb_fd = -1;
static uint16_t* fb_ptr = NULL;
static uint16_t row_buf[FB_W];

int fb_linux_init(const char* path) {
    fb_fd = open(path, O_RDWR);
    if (fb_fd < 0) {
        perror("[FB] open failed");
        return -1;
    }
    fb_ptr = mmap(NULL, FB_W * FB_H * 2, PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_ptr == MAP_FAILED) {
        perror("[FB] mmap failed");
        close(fb_fd);
        fb_fd = -1;
        fb_ptr = NULL;
        return -1;
    }
    memset(fb_ptr, 0, FB_W * FB_H * 2);
    return 0;
}

void fb_linux_present(const uint8_t* u8g2_buf_1024) {
    if (!fb_ptr) return;

    // Top/bottom subtle border
    memset(row_buf, 0, sizeof(row_buf));
    for (int x = OFF_X - 4; x < OFF_X + LCD_W * SCALE + 4; x++) {
        row_buf[x] = BORDER_565;
    }
    for (int y = OFF_Y - 4; y < OFF_Y; y++) {
        memcpy(fb_ptr + y * FB_W, row_buf, sizeof(row_buf));
    }
    for (int y = OFF_Y + LCD_H * SCALE; y < OFF_Y + LCD_H * SCALE + 4; y++) {
        memcpy(fb_ptr + y * FB_W, row_buf, sizeof(row_buf));
    }

    for (int ly = 0; ly < LCD_H; ly++) {
        int page = ly >> 3;
        int bit = ly & 7;
        for (int i = 0; i < FB_W; i++) row_buf[i] = BG_565;
        for (int x = OFF_X - 4; x < OFF_X; x++) row_buf[x] = BORDER_565;
        for (int x = OFF_X + LCD_W * SCALE; x < OFF_X + LCD_W * SCALE + 4; x++) row_buf[x] = BORDER_565;

        for (int lx = 0; lx < LCD_W; lx++) {
            uint8_t on = (u8g2_buf_1024[page * 128 + lx] >> bit) & 1;
            /* Real Flipper Zero LCD polarity: black pixels on orange backlight */
            uint16_t color = on ? BG_565 : ORANGE_565;
            int px = OFF_X + lx * SCALE;
            for (int s = 0; s < SCALE; s++) {
                row_buf[px + s] = color;
            }
        }
        int py0 = OFF_Y + ly * SCALE;
        for (int s = 0; s < SCALE; s++) {
            memcpy(fb_ptr + (py0 + s) * FB_W, row_buf, sizeof(row_buf));
        }
    }
}

void fb_linux_close(void) {
    if (fb_ptr) {
        munmap(fb_ptr, FB_W * FB_H * 2);
        fb_ptr = NULL;
    }
    if (fb_fd >= 0) {
        close(fb_fd);
        fb_fd = -1;
    }
}
