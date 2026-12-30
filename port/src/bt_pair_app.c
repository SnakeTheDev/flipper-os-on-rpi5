#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <gui/elements.h>
#include <input/input.h>

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_BT_DEVS 16

typedef struct {
    char mac[20];
    char name[32];
} BtDevice;

typedef struct {
    BtDevice devs[MAX_BT_DEVS];
    int count;
    int selected;
    char status[40];
    volatile bool busy;
    volatile bool closing;
    int refcount;
    pthread_mutex_t lock;
    FuriMessageQueue* mq;
} BtPairCtx;

static void ctx_unref(BtPairCtx* c) {
    pthread_mutex_lock(&c->lock);
    c->refcount--;
    int left = c->refcount;
    pthread_mutex_unlock(&c->lock);
    if (left <= 0) {
        furi_message_queue_free(c->mq);
        pthread_mutex_destroy(&c->lock);
        free(c);
    }
}

static bool is_valid_mac(const char* mac) {
    if (!mac || strlen(mac) != 17) return false;
    for (int i = 0; i < 17; i++) {
        if ((i % 3) == 2) {
            if (mac[i] != ':') return false;
        } else {
            char ch = mac[i];
            bool ok = (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F') || (ch >= 'a' && ch <= 'f');
            if (!ok) return false;
        }
    }
    return true;
}

static void scan_devices(BtPairCtx* c) {
    pthread_mutex_lock(&c->lock);
    if (c->closing) {
        pthread_mutex_unlock(&c->lock);
        return;
    }
    c->busy = true;
    snprintf(c->status, sizeof(c->status), "Scanning...");
    pthread_mutex_unlock(&c->lock);

    /* Ensure controller is powered and scannable */
    int rc = system("bluetoothctl --timeout 5 scan on >/dev/null 2>&1");
    (void)rc;

    /* Collect already-paired MACs so we can mark them with '*' */
    char paired_buf[1024] = "";
    FILE* pfp = popen("timeout 5 bluetoothctl devices Paired 2>/dev/null", "r");
    if (pfp) {
        size_t pos = 0;
        char line[128];
        while (pos + 20 < sizeof(paired_buf) && fgets(line, sizeof(line), pfp)) {
            if (strncmp(line, "Device ", 7) == 0 && strlen(line) >= 24) {
                memcpy(paired_buf + pos, line + 7, 17);
                pos += 17;
                paired_buf[pos++] = ' ';
                paired_buf[pos] = '\0';
            }
        }
        pclose(pfp);
    }

    BtDevice tmp[MAX_BT_DEVS];
    int n = 0;
    FILE* fp = popen("timeout 5 bluetoothctl devices 2>/dev/null", "r");
    if (fp) {
        char line[256];
        while (n < MAX_BT_DEVS && fgets(line, sizeof(line), fp)) {
            if (strncmp(line, "Device ", 7) == 0 && strlen(line) > 25) {
                char mac[20] = "";
                char name[64] = "";
                if (sscanf(line + 7, "%17s %63[^\r\n]", mac, name) >= 2 && name[0] != '\0' && is_valid_mac(mac)) {
                    bool is_mac_name = (strlen(name) == 17 && name[2] == '-' && name[5] == '-' &&
                                        name[8] == '-' && name[11] == '-' && name[14] == '-');
                    if (is_mac_name || strcmp(name, mac) == 0) continue;
                    snprintf(tmp[n].mac, sizeof(tmp[n].mac), "%.17s", mac);
                    bool is_paired = (strstr(paired_buf, mac) != NULL);
                    snprintf(tmp[n].name, sizeof(tmp[n].name), "%s%.19s", is_paired ? "*" : "", name);
                    n++;
                }
            }
        }
        pclose(fp);
    }

    pthread_mutex_lock(&c->lock);
    if (!c->closing) {
        memcpy(c->devs, tmp, sizeof(tmp));
        c->count = n;
        if (c->selected >= n) c->selected = (n > 0) ? n - 1 : 0;
        snprintf(c->status, sizeof(c->status), n > 0 ? "OK: Pair  >: Scan" : "No named devices");
    }
    c->busy = false;
    pthread_mutex_unlock(&c->lock);
}

static void* scan_thread(void* arg) {
    BtPairCtx* c = (BtPairCtx*)arg;
    scan_devices(c);
    ctx_unref(c);
    return NULL;
}

typedef struct {
    BtPairCtx* ctx;
    char mac[20];
} PairArg;

static void* pair_thread(void* arg) {
    PairArg* pa = (PairArg*)arg;
    BtPairCtx* c = pa->ctx;
    char mac[20];
    snprintf(mac, sizeof(mac), "%s", pa->mac);
    free(pa);

    pthread_mutex_lock(&c->lock);
    if (c->closing) {
        pthread_mutex_unlock(&c->lock);
        ctx_unref(c);
        return NULL;
    }
    c->busy = true;
    snprintf(c->status, sizeof(c->status), "Pairing...");
    pthread_mutex_unlock(&c->lock);

    int rc = -1;
    if (is_valid_mac(mac)) {
        char cmd[256];
        snprintf(cmd, sizeof(cmd),
            "timeout 15 bluetoothctl trust %s >/dev/null 2>&1; "
            "timeout 15 bluetoothctl pair %s >/dev/null 2>&1; "
            "timeout 15 bluetoothctl connect %s >/dev/null 2>&1",
            mac, mac, mac);
        rc = system(cmd);
    }

    pthread_mutex_lock(&c->lock);
    if (!c->closing) {
        snprintf(c->status, sizeof(c->status), (rc == 0) ? "Connected!" : "Pair failed");
    }
    c->busy = false;
    pthread_mutex_unlock(&c->lock);
    ctx_unref(c);
    return NULL;
}

static void bt_draw_cb(Canvas* canvas, void* ctx) {
    BtPairCtx* c = (BtPairCtx*)ctx;
    pthread_mutex_lock(&c->lock);
    int count = c->count;
    int sel = c->selected;
    char status[40];
    snprintf(status, sizeof(status), "%s", c->status);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 11, "Bluetooth Pair");
    canvas_draw_line(canvas, 0, 14, 127, 14);

    canvas_set_font(canvas, FontSecondary);
    int start = sel - 1;
    if (start < 0) start = 0;
    if (start > count - 3) start = count - 3;
    if (start < 0) start = 0;

    for (int i = 0; i < 3 && (start + i) < count; i++) {
        int idx = start + i;
        int y = 17 + i * 11;
        if (idx == sel) {
            canvas_set_color(canvas, ColorBlack);
            elements_slightly_rounded_box(canvas, 1, y, 121, 11);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, 5, y + 9, c->devs[idx].name);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_str(canvas, 5, y + 9, c->devs[idx].name);
        }
    }
    if (count > 0) elements_scrollbar(canvas, sel, count);

    canvas_draw_line(canvas, 0, 51, 127, 51);
    canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, status);
    pthread_mutex_unlock(&c->lock);
}

static void bt_input_cb(InputEvent* ev, void* ctx) {
    BtPairCtx* c = (BtPairCtx*)ctx;
    if (c && c->mq && !c->closing) furi_message_queue_put(c->mq, ev, 0);
}

static void start_scan_async(BtPairCtx* c) {
    pthread_mutex_lock(&c->lock);
    if (c->busy || c->closing) {
        pthread_mutex_unlock(&c->lock);
        return;
    }
    c->refcount++;
    pthread_mutex_unlock(&c->lock);

    pthread_t th;
    if (pthread_create(&th, NULL, scan_thread, c) == 0) {
        pthread_detach(th);
    } else {
        ctx_unref(c);
    }
}

int32_t bt_pair_settings_app(void* p) {
    (void)p;
    BtPairCtx* c = calloc(1, sizeof(BtPairCtx));
    pthread_mutex_init(&c->lock, NULL);
    c->mq = furi_message_queue_alloc(8, sizeof(InputEvent));
    c->refcount = 1;
    snprintf(c->status, sizeof(c->status), "Starting scan...");

    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, bt_draw_cb, c);
    view_port_input_callback_set(vp, bt_input_cb, c);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    start_scan_async(c);

    bool running = true;
    while (running) {
        InputEvent ev;
        if (furi_message_queue_get(c->mq, &ev, 300) == FuriStatusOk) {
            if (ev.type == InputTypeShort) {
                if (ev.key == InputKeyBack) {
                    running = false;
                } else if (ev.key == InputKeyUp) {
                    pthread_mutex_lock(&c->lock);
                    if (c->count > 0) c->selected = (c->selected - 1 + c->count) % c->count;
                    pthread_mutex_unlock(&c->lock);
                } else if (ev.key == InputKeyDown) {
                    pthread_mutex_lock(&c->lock);
                    if (c->count > 0) c->selected = (c->selected + 1) % c->count;
                    pthread_mutex_unlock(&c->lock);
                } else if (ev.key == InputKeyRight) {
                    start_scan_async(c);
                } else if (ev.key == InputKeyOk) {
                    pthread_mutex_lock(&c->lock);
                    if (!c->busy && c->count > 0) {
                        PairArg* pa = malloc(sizeof(PairArg));
                        pa->ctx = c;
                        snprintf(pa->mac, sizeof(pa->mac), "%s", c->devs[c->selected].mac);
                        c->refcount++;
                        pthread_mutex_unlock(&c->lock);
                        pthread_t pth;
                        if (pthread_create(&pth, NULL, pair_thread, pa) == 0) {
                            pthread_detach(pth);
                        } else {
                            free(pa);
                            ctx_unref(c);
                        }
                    } else {
                        pthread_mutex_unlock(&c->lock);
                    }
                }
            }
        }
        view_port_update(vp);
    }

    pthread_mutex_lock(&c->lock);
    c->closing = true;
    pthread_mutex_unlock(&c->lock);

    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    ctx_unref(c);
    return 0;
}
