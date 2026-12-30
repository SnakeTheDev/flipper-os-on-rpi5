#include <furi.h>
#include <input/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCK_PATH "/tmp/flipperpi.sock"
#define MAX_CLIENTS 16

static int server_fd = -1;
static int clients[MAX_CLIENTS];
static pthread_mutex_t clients_lock = PTHREAD_MUTEX_INITIALIZER;
static FuriMessageQueue* g_input_mq = NULL;
static uint8_t g_last_frame[1024];

static void* client_reader(void* arg) {
    int cfd = *(int*)arg;
    free(arg);
    uint8_t cmd;
    while (recv(cfd, &cmd, 1, 0) == 1) {
        InputEvent ev = { .type = InputTypePress };
        switch (cmd) {
            case 'U': ev.key = InputKeyUp; break;
            case 'D': ev.key = InputKeyDown; break;
            case 'L': ev.key = InputKeyLeft; break;
            case 'R': ev.key = InputKeyRight; break;
            case 'O': ev.key = InputKeyOk; break;
            case 'B': ev.key = InputKeyBack; break;
            default: continue;
        }
        if (g_input_mq) furi_message_queue_put(g_input_mq, &ev, 0);
    }

    pthread_mutex_lock(&clients_lock);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] == cfd) clients[i] = -1;
    }
    close(cfd);
    pthread_mutex_unlock(&clients_lock);
    return NULL;
}

static void* ipc_accept_thread(void* arg) {
    (void)arg;
    while (1) {
        int cfd = accept(server_fd, NULL, NULL);
        if (cfd < 0) {
            furi_delay_ms(50);
            continue;
        }
        pthread_mutex_lock(&clients_lock);
        int slot = -1;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i] < 0) { slot = i; break; }
        }
        if (slot >= 0) {
            clients[slot] = cfd;
            ssize_t w = send(cfd, g_last_frame, 1024, MSG_DONTWAIT | MSG_NOSIGNAL);
            (void)w;
        } else {
            close(cfd);
            pthread_mutex_unlock(&clients_lock);
            continue;
        }
        pthread_mutex_unlock(&clients_lock);

        int* pfd = malloc(sizeof(int));
        *pfd = cfd;
        pthread_t rth;
        pthread_create(&rth, NULL, client_reader, pfd);
        pthread_detach(rth);
    }
    return NULL;
}

int ipc_bridge_start(FuriMessageQueue* input_mq) {
    g_input_mq = input_mq;
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i] = -1;
    unlink(SOCK_PATH);
    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("[IPC] socket");
        return -1;
    }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCK_PATH, sizeof(addr.sun_path) - 1);
    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("[IPC] bind");
        return -1;
    }
    listen(server_fd, MAX_CLIENTS);
    pthread_t th;
    pthread_create(&th, NULL, ipc_accept_thread, NULL);
    pthread_detach(th);
    printf("[IPC] Listening on %s (multi-client, max %d)\n", SOCK_PATH, MAX_CLIENTS);
    return 0;
}

void ipc_bridge_push_frame(const uint8_t* buf_1024) {
    memcpy(g_last_frame, buf_1024, 1024);
    pthread_mutex_lock(&clients_lock);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] >= 0) {
            if (send(clients[i], buf_1024, 1024, MSG_DONTWAIT | MSG_NOSIGNAL) != 1024) {
                close(clients[i]);
                clients[i] = -1;
            }
        }
    }
    pthread_mutex_unlock(&clients_lock);
}
