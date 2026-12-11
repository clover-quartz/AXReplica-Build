//
//  LogRedirect.c
//  stderr → 文件 + UI
//

#include "LogRedirect.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <unistd.h>
#include <pthread.h>
#include <fcntl.h>

// 底层 pipe：把 stderr 写端指到 pipe，读端由后台线程消费
static int          g_pipe_fds[2] = {-1, -1};
static int          g_saved_stderr = -1;
static FILE        *g_file = NULL;
static AXLogCallback g_cb = NULL;
static volatile int g_running = 0;
static pthread_t    g_thread;
static char         g_filepath[1024] = {0};
static pthread_mutex_t g_mtx = PTHREAD_MUTEX_INITIALIZER;

// 后台线程：从 pipe 读 → 写文件 + 调回调
static void *reader_thread(void *arg)
{
    (void)arg;
    char buf[4096];
    char line[4096];
    size_t lineLen = 0;

    while (g_running) {
        ssize_t n = read(g_pipe_fds[0], buf, sizeof(buf) - 1);
        if (n <= 0) {
            if (n == 0) break;
            if (errno == EINTR) continue;
            usleep(2000);
            continue;
        }
        buf[n] = 0;

        for (ssize_t i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\n') {
                line[lineLen] = 0;
                if (lineLen > 0) {
                    pthread_mutex_lock(&g_mtx);
                    if (g_file) {
                        fputs(line, g_file);
                        fputc('\n', g_file);
                        // ★ 关键：立即 flush + fsync，防止 panic 丢日志
                        fflush(g_file);
                        fsync(fileno(g_file));
                    }
                    pthread_mutex_unlock(&g_mtx);

                    if (g_cb) g_cb(line);
                }
                lineLen = 0;
            } else if (lineLen < sizeof(line) - 1) {
                line[lineLen++] = c;
            }
        }
    }
    return NULL;
}

int AXLogRedirectStart(const char *filePath, AXLogCallback cb)
{
    if (g_running) return 0;
    if (!filePath) return -1;

    strncpy(g_filepath, filePath, sizeof(g_filepath) - 1);
    g_cb = cb;

    // 打开日志文件（追加模式）
    g_file = fopen(filePath, "a");
    if (!g_file) {
        fprintf(stderr, "[LogRedirect] 无法打开 %s\n", filePath);
        return -1;
    }
    setvbuf(g_file, NULL, _IONBF, 0);   // 不用缓冲，直接写

    // 建 pipe
    if (pipe(g_pipe_fds) != 0) {
        fclose(g_file);
        g_file = NULL;
        return -1;
    }

    // 保存原 stderr，把 stderr 指到 pipe 写端
    g_saved_stderr = dup(STDERR_FILENO);
    dup2(g_pipe_fds[1], STDERR_FILENO);

    g_running = 1;
    pthread_create(&g_thread, NULL, reader_thread, NULL);

    AXLog("===== 日志重定向已启动 → %s =====", filePath);
    return 0;
}

void AXLogRedirectStop(void)
{
    if (!g_running) return;
    g_running = 0;

    // 恢复 stderr
    if (g_saved_stderr >= 0) {
        dup2(g_saved_stderr, STDERR_FILENO);
        close(g_saved_stderr);
        g_saved_stderr = -1;
    }
    // 关闭写端，让读线程退出
    if (g_pipe_fds[1] >= 0) {
        close(g_pipe_fds[1]);
        g_pipe_fds[1] = -1;
    }
    pthread_join(g_thread, NULL);
    if (g_pipe_fds[0] >= 0) {
        close(g_pipe_fds[0]);
        g_pipe_fds[0] = -1;
    }

    pthread_mutex_lock(&g_mtx);
    if (g_file) {
        fflush(g_file);
        fsync(fileno(g_file));
        fclose(g_file);
        g_file = NULL;
    }
    pthread_mutex_unlock(&g_mtx);

    g_cb = NULL;
}

void AXLogRedirectFlush(void)
{
    pthread_mutex_lock(&g_mtx);
    if (g_file) {
        fflush(g_file);
        fsync(fileno(g_file));
    }
    pthread_mutex_unlock(&g_mtx);
}

const char *AXLogRedirectFilePath(void)
{
    return g_filepath;
}

void AXLog(const char *fmt, ...)
{
    char buf[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    // 同时走 stderr（会被重定向到文件）和回调
    fprintf(stderr, "%s\n", buf);
    fflush(stderr);
}
