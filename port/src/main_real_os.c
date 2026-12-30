#include <furi.h>
#include <furi/core/record.h>
#include <furi/core/pubsub.h>
#include <furi/core/thread.h>
#include <input/input.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <storage/storage.h>
#include <dolphin/dolphin.h>
#include <notification/notification.h>
#include <dialogs/dialogs.h>
#include <loader/loader.h>
#include <loader/loader_menu.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int fb_linux_init(const char* path);
extern void fb_linux_present(const uint8_t* u8g2_buf_1024);
extern void fb_linux_close(void);
extern int ipc_bridge_start(FuriMessageQueue* input_mq);
extern int32_t gui_srv(void* p);
extern int32_t dolphin_srv(void* p);
extern int32_t dialogs_srv(void* p);
extern int32_t desktop_srv(void* p);
extern bool loader_is_app_running(void);

static volatile int g_need_open_menu = 0;
static volatile int g_need_close_menu = 0;

void flippi_request_open_menu(void) {
    printf("[MENU] loader_show_menu() requested from desktop_srv!\n");
    g_need_open_menu = 1;
}

static void menu_closed_cb(void* ctx) {
    (void)ctx;
    printf("[MENU] closed -> returning to Dolphin desktop_srv\n");
    /* Return cleanly to the real Flipper Dolphin desktop_srv home screen */
    g_need_close_menu = 1;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("[OS] Booting REAL unmodified Flipper Zero desktop_srv + gui_srv + loader_menu (aarch64 Linux)\n");

    fb_linux_init("/dev/fb0");
    FuriMessageQueue* input_mq = furi_message_queue_alloc(16, sizeof(InputEvent));
    ipc_bridge_start(input_mq);

    /* Create core Flipper records expected by gui_srv and stock services */
    furi_record_init();
    FuriPubSub* input_events = furi_pubsub_alloc();
    furi_record_create(RECORD_INPUT_EVENTS, input_events);

    static uint8_t storage_dummy[16];
    static uint8_t notif_dummy[16];
    static uint8_t loader_dummy[16];
    static uint8_t power_dummy[16];
    furi_record_create(RECORD_STORAGE, storage_dummy);
    furi_record_create(RECORD_NOTIFICATION, notif_dummy);
    furi_record_create(RECORD_LOADER, loader_dummy);
    furi_record_create("power", power_dummy);

    /* Start REAL unmodified Flipper dolphin_srv + dialogs_srv + gui_srv + desktop_srv */
    FuriThread* dolphin_thread = furi_thread_alloc_ex("DolphinSrv", 4096, dolphin_srv, NULL);
    furi_thread_start(dolphin_thread);
    FuriThread* dialogs_thread = furi_thread_alloc_ex("DialogsSrv", 4096, dialogs_srv, NULL);
    furi_thread_start(dialogs_thread);
    FuriThread* gui_thread = furi_thread_alloc_ex("GuiSrv", 8192, gui_srv, NULL);
    furi_thread_start(gui_thread);

    /* Wait for RECORD_GUI to register */
    Gui* gui = furi_record_open(RECORD_GUI);
    (void)gui;
    printf("[OS] RECORD_GUI online! Starting real Flipper desktop_srv...\n");

    FuriThread* desktop_thread = furi_thread_alloc_ex("DesktopSrv", 8192, desktop_srv, NULL);
    furi_thread_start(desktop_thread);

    LoaderMenu* menu = NULL;

    /* Forward every real InputEvent from IPC into Flipper's real RECORD_INPUT_EVENTS PubSub */
    uint32_t seq = 0;
    while (1) {
        if (g_need_close_menu) {
            g_need_close_menu = 0;
            if (menu) {
                loader_menu_free(menu);
                menu = NULL;
            }
        }
        if (g_need_open_menu && !menu && !loader_is_app_running()) {
            g_need_open_menu = 0;
            menu = loader_menu_alloc(menu_closed_cb, NULL);
        }
        InputEvent ev;
        if (furi_message_queue_get(input_mq, &ev, 100) == FuriStatusOk) {
            /* If on the Dolphin home screen, open real Flipper menu/Archive/Passport directly */
            if (!menu && !loader_is_app_running()) {
                if (ev.key == InputKeyOk) {
                    g_need_open_menu = 1;
                    continue;
                } else if (ev.key == InputKeyDown) {
                    loader_start_with_gui_error(NULL, "Archive", NULL);
                    continue;
                } else if (ev.key == InputKeyUp) {
                    loader_start_with_gui_error(NULL, "Passport", NULL);
                    continue;
                }
            }
            /* Always deliver a complete complementary Press -> Short -> Release triplet */
            ev.sequence = ++seq;
            ev.type = InputTypePress;
            furi_pubsub_publish(input_events, &ev);
            furi_delay_ms(10);
            ev.type = InputTypeShort;
            furi_pubsub_publish(input_events, &ev);
            furi_delay_ms(10);
            ev.type = InputTypeRelease;
            furi_pubsub_publish(input_events, &ev);
        }
    }

    fb_linux_close();
    return 0;
}
