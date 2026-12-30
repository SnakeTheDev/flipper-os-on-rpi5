#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int g_running = 0;
static volatile int g_stop = 0;
static pid_t g_child_pid = -1;
static int g_freq_idx = 0;
static int g_gain_idx = 0; /* 0=Auto, 1=20, 2=30, 3=40, 4=49.6 */
static int g_rx_count = 0;
static char g_last_model[32] = "Listening...";
static char g_last_info[32] = "";
static pthread_t g_thread;

static const char* GAIN_ARGS[5] = { "0", "20", "30", "40", "49.6" };

#define MAX_HISTORY 16
static char g_history[MAX_HISTORY][40];
static int g_hist_count = 0;
static int g_hist_head = 0;

static void push_history(const char* entry) {
    snprintf(g_history[g_hist_head], sizeof(g_history[0]), "%.39s", entry);
    g_hist_head = (g_hist_head + 1) % MAX_HISTORY;
    if (g_hist_count < MAX_HISTORY) g_hist_count++;
}

static const unsigned long FREQ_HZ[4] = {
    433920000UL,
    315000000UL,
    868350000UL,
    915000000UL,
};

static void extract_json_str(const char* line, const char* key, char* out, size_t out_sz) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char* p = strstr(line, pat);
    if (!p) return;
    p += strlen(pat);
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < out_sz) {
        out[i++] = *p++;
    }
    out[i] = '\0';
}

static void save_log(const char* json_line) {
    FILE* f = fopen("/home/pi/flipperpi/sd_root/subghz/rtl_433.jsonl", "a");
    if (!f) return;
    fputs(json_line, f);
    fclose(f);
}

static void* sdr_worker(void* arg) {
    (void)arg;
    while (!g_stop) {
        pthread_mutex_lock(&g_lock);
        int idx = g_freq_idx;
        int gidx = g_gain_idx;
        pthread_mutex_unlock(&g_lock);

        char freq_str[32];
        snprintf(freq_str, sizeof(freq_str), "%lu", FREQ_HZ[idx]);

        int pipefd[2];
        if (pipe(pipefd) != 0) break;

        pid_t pid = fork();
        if (pid == 0) {
            close(pipefd[0]);
            dup2(pipefd[1], STDOUT_FILENO);
            dup2(pipefd[1], STDERR_FILENO);
            close(pipefd[1]);
            if (gidx > 0 && gidx < 5) {
                execlp("rtl_433", "rtl_433", "-f", freq_str, "-g", GAIN_ARGS[gidx], "-F", "json", "-M", "level", NULL);
            } else {
                execlp("rtl_433", "rtl_433", "-f", freq_str, "-F", "json", "-M", "level", NULL);
            }
            _exit(127);
        } else if (pid > 0) {
            close(pipefd[1]);
            pthread_mutex_lock(&g_lock);
            g_child_pid = pid;
            pthread_mutex_unlock(&g_lock);

            FILE* fp = fdopen(pipefd[0], "r");
            if (fp) {
                char line[1024];
                while (!g_stop && fgets(line, sizeof(line), fp)) {
                    if (line[0] == '{') {
                        char model[32] = "Unknown";
                        extract_json_str(line, "model", model, sizeof(model));
                        save_log(line);
                        pthread_mutex_lock(&g_lock);
                        g_rx_count++;
                        snprintf(g_last_model, sizeof(g_last_model), "%.24s", model);
                        snprintf(g_last_info, sizeof(g_last_info), "RX #%d", g_rx_count);
                        char hline[40];
                        snprintf(hline, sizeof(hline), "#%d %.22s", g_rx_count, model);
                        push_history(hline);
                        pthread_mutex_unlock(&g_lock);
                    }
                    pthread_mutex_lock(&g_lock);
                    int cur_idx = g_freq_idx;
                    int cur_gidx = g_gain_idx;
                    pthread_mutex_unlock(&g_lock);
                    if (cur_idx != idx || cur_gidx != gidx) break;
                }
                fclose(fp);
            } else {
                close(pipefd[0]);
            }

            kill(pid, SIGTERM);
            waitpid(pid, NULL, 0);
            pthread_mutex_lock(&g_lock);
            g_child_pid = -1;
            pthread_mutex_unlock(&g_lock);
        } else {
            close(pipefd[0]);
            close(pipefd[1]);
            sleep(1);
        }
    }
    return NULL;
}

void subghz_sdr_start(int freq_idx) {
    pthread_mutex_lock(&g_lock);
    g_freq_idx = (freq_idx % 4 + 4) % 4;
    if (g_running) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    g_stop = 0;
    g_running = 1;
    snprintf(g_last_model, sizeof(g_last_model), "Listening...");
    pthread_mutex_unlock(&g_lock);
    pthread_create(&g_thread, NULL, sdr_worker, NULL);
}

void subghz_sdr_set_freq(int freq_idx) {
    pthread_mutex_lock(&g_lock);
    int ni = (freq_idx % 4 + 4) % 4;
    if (ni != g_freq_idx) {
        g_freq_idx = ni;
        snprintf(g_last_model, sizeof(g_last_model), "Tuning...");
        if (g_child_pid > 0) kill(g_child_pid, SIGTERM);
    }
    pthread_mutex_unlock(&g_lock);
}

void subghz_sdr_stop(void) {
    pthread_mutex_lock(&g_lock);
    if (!g_running) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    g_stop = 1;
    g_running = 0;
    pid_t pid = g_child_pid;
    pthread_mutex_unlock(&g_lock);
    if (pid > 0) kill(pid, SIGTERM);
    pthread_join(g_thread, NULL);
}

void subghz_sdr_set_gain(int gain_idx) {
    pthread_mutex_lock(&g_lock);
    int ng = (gain_idx % 5 + 5) % 5;
    if (ng != g_gain_idx) {
        g_gain_idx = ng;
        if (g_child_pid > 0) kill(g_child_pid, SIGTERM);
    }
    pthread_mutex_unlock(&g_lock);
}

int subghz_sdr_get_gain(void) {
    pthread_mutex_lock(&g_lock);
    int g = g_gain_idx;
    pthread_mutex_unlock(&g_lock);
    return g;
}

int subghz_sdr_get_history(char out[][40], int max_items) {
    pthread_mutex_lock(&g_lock);
    int n = g_hist_count < max_items ? g_hist_count : max_items;
    for (int i = 0; i < n; i++) {
        int idx = (g_hist_head - 1 - i + MAX_HISTORY) % MAX_HISTORY;
        snprintf(out[i], 40, "%s", g_history[idx]);
    }
    pthread_mutex_unlock(&g_lock);
    return n;
}

void subghz_sdr_get_status(int* rx_count, char* model_out, size_t model_sz) {
    pthread_mutex_lock(&g_lock);
    if (rx_count) *rx_count = g_rx_count;
    if (model_out && model_sz > 0) snprintf(model_out, model_sz, "%s", g_last_model);
    pthread_mutex_unlock(&g_lock);
}
