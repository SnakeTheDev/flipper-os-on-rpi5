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
#include <assets_icons.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

static volatile bool g_bt_connected = false;
static ViewPort* g_vp_bt = NULL;

static void* status_poll_thread(void* arg) {
    (void)arg;
    bool prev = false;
    while (1) {
        FILE* fp = popen("timeout 2 bluetoothctl devices Connected 2>/dev/null", "r");
        bool conn = false;
        if (fp) {
            char line[128];
            while (fgets(line, sizeof(line), fp)) {
                if (strncmp(line, "Device ", 7) == 0) {
                    conn = true;
                    break;
                }
            }
            pclose(fp);
        }
        g_bt_connected = conn;
        if (conn != prev && g_vp_bt) {
            prev = conn;
            view_port_set_width(g_vp_bt, conn ? icon_get_width(&I_Bluetooth_Connected_16x8) : icon_get_width(&I_Bluetooth_Idle_5x8));
            view_port_update(g_vp_bt);
        }
        sleep(3);
    }
    return NULL;
}

static void status_sd_draw_cb(Canvas* canvas, void* ctx) {
    (void)ctx;
    canvas_draw_icon(canvas, 0, 0, &I_SDcardMounted_11x8);
}

static void status_bt_draw_cb(Canvas* canvas, void* ctx) {
    (void)ctx;
    if (g_bt_connected) {
        canvas_draw_icon(canvas, 0, 0, &I_Bluetooth_Connected_16x8);
    } else {
        canvas_draw_icon(canvas, 0, 0, &I_Bluetooth_Idle_5x8);
    }
}

static void status_battery_draw_cb(Canvas* canvas, void* ctx) {
    (void)ctx;
    canvas_draw_icon(canvas, 0, 0, &I_Battery_26x8);
    canvas_draw_box(canvas, 2, 2, 18, 4);
}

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
    static uint8_t expansion_dummy[16];
    static uint8_t bt_dummy[16];
    furi_record_create(RECORD_STORAGE, storage_dummy);
    furi_record_create(RECORD_NOTIFICATION, notif_dummy);
    furi_record_create(RECORD_LOADER, loader_dummy);
    furi_record_create("power", power_dummy);
    furi_record_create("expansion", expansion_dummy);
    furi_record_create("bt", bt_dummy);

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

    /* Register real Flipper status bar ViewPorts (SD, live BlueZ BT, Battery) */
    pthread_t sp_th;
    pthread_create(&sp_th, NULL, status_poll_thread, NULL);
    pthread_detach(sp_th);

    ViewPort* vp_sd = view_port_alloc();
    view_port_set_width(vp_sd, icon_get_width(&I_SDcardMounted_11x8));
    view_port_draw_callback_set(vp_sd, status_sd_draw_cb, NULL);
    gui_add_view_port(gui, vp_sd, GuiLayerStatusBarLeft);

    ViewPort* vp_bt = view_port_alloc();
    g_vp_bt = vp_bt;
    view_port_set_width(vp_bt, icon_get_width(&I_Bluetooth_Idle_5x8));
    view_port_draw_callback_set(vp_bt, status_bt_draw_cb, NULL);
    gui_add_view_port(gui, vp_bt, GuiLayerStatusBarLeft);

    ViewPort* vp_batt = view_port_alloc();
    view_port_set_width(vp_batt, icon_get_width(&I_Battery_26x8));
    view_port_draw_callback_set(vp_batt, status_battery_draw_cb, NULL);
    gui_add_view_port(gui, vp_batt, GuiLayerStatusBarRight);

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
