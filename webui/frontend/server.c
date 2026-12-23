/*
 * CausalNode WebUI - 前端静态服务器（纯 C 实现）
 * Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
 * SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
 * Additional terms and conditions apply; see LICENSE-ADDENDUM.
 *
 * 监听 127.0.0.1:10010，只负责把 frontend/ 目录下的页面交给浏览器。
 * 后端 API 在另一个端口 10011（backend/server），两者互不依赖。
 * 只用 libc + pthread，无 Python / Node 依赖。
 *
 * 编译：gcc -O2 -Wall -Wextra -o server server.c -lpthread
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define SERVER_NAME "CausalNodeWebUI/1.0"

static char ROOT_REAL[PATH_MAX];
static char WEB_HOST[256] = "127.0.0.1";
static int WEB_PORT = 10010;

typedef struct {
    int fd;
    char peer[INET6_ADDRSTRLEN + 8];
    char method[16];
    char target[4096];
    char path[4096];
    int status;
    size_t sent;
} Req;

typedef struct {
    int fd;
    struct sockaddr_storage addr;
    socklen_t alen;
    char peer[INET6_ADDRSTRLEN + 8];
} ConnArg;

static int send_all(int fd, const void *buf, size_t n)
{
    const char *p = (const char *)buf;
    while (n > 0) {
        ssize_t k = send(fd, p, n, MSG_NOSIGNAL);
        if (k < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (k == 0) return -1;
        p += k;
        n -= (size_t)k;
    }
    return 0;
}

static const char *reason_of(int code)
{
    switch (code) {
    case 200: return "OK";
    case 204: return "No Content";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    default:  return "Error";
    }
}

static void http_date(char *out, size_t n)
{
    time_t now = time(NULL);
    struct tm g;
    gmtime_r(&now, &g);
    strftime(out, n, "%a, %d %b %Y %H:%M:%S GMT", &g);
}

static void send_error(Req *r, int code, const char *text)
{
    r->status = code;
    char date[64];
    http_date(date, sizeof(date));
    char body[512];
    snprintf(body, sizeof(body),
             "<!doctype html><meta charset=\"utf-8\"><title>%d</title>"
             "<h1>%d %s</h1><p>%s</p>\n",
             code, code, reason_of(code), text);
    size_t blen = strlen(body);
    char hdr[1024];
    snprintf(hdr, sizeof(hdr),
             "HTTP/1.1 %d %s\r\n"
             "Server: %s\r\n"
             "Date: %s\r\n"
             "Content-Type: text/html; charset=utf-8\r\n"
             "Content-Length: %zu\r\n"
             "Cache-Control: no-store, max-age=0\r\n"
             "X-Content-Type-Options: nosniff\r\n"
             "Connection: close\r\n\r\n",
             code, reason_of(code), SERVER_NAME, date, blen);
    send_all(r->fd, hdr, strlen(hdr));
    if (strcmp(r->method, "HEAD") != 0) send_all(r->fd, body, blen);
    r->sent = blen;
}

static const char *mime_type(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (strcasecmp(dot, ".html") == 0 || strcasecmp(dot, ".htm") == 0)
        return "text/html; charset=utf-8";
    if (strcasecmp(dot, ".css") == 0) return "text/css; charset=utf-8";
    if (strcasecmp(dot, ".js") == 0) return "text/javascript; charset=utf-8";
    if (strcasecmp(dot, ".json") == 0) return "application/json; charset=utf-8";
    if (strcasecmp(dot, ".png") == 0) return "image/png";
    if (strcasecmp(dot, ".svg") == 0) return "image/svg+xml";
    if (strcasecmp(dot, ".ico") == 0) return "image/x-icon";
    if (strcasecmp(dot, ".jpg") == 0 || strcasecmp(dot, ".jpeg") == 0) return "image/jpeg";
    if (strcasecmp(dot, ".txt") == 0) return "text/plain; charset=utf-8";
    if (strcasecmp(dot, ".md") == 0) return "text/markdown; charset=utf-8";
    return "application/octet-stream";
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* URL 解码（'+' 在路径中保持原样）；遇到非法 %xx 返回 -1 */
static int url_decode(const char *in, char *out, size_t outsz)
{
    size_t j = 0;
    for (size_t i = 0; in[i]; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '%') {
            int h = hexval(in[i + 1]);
            int l = h >= 0 ? hexval(in[i + 2]) : -1;
            if (h < 0 || l < 0) return -1;
            c = (unsigned char)((h << 4) | l);
            i += 2;
        }
        if (c == 0) return -1;
        if (j + 1 >= outsz) return -1;
        out[j++] = (char)c;
    }
    out[j] = '\0';
    return 0;
}

/* 读取请求头（GET/HEAD 无请求体；上限 32KB） */
static int read_header(Req *r)
{
    char buf[32768];
    size_t used = 0;
    while (used < sizeof(buf) - 1) {
        ssize_t n = recv(r->fd, buf + used, sizeof(buf) - 1 - used, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) break;
        used += (size_t)n;
        buf[used] = '\0';
        if (strstr(buf, "\r\n\r\n")) break;
    }
    if (used == 0 || !strstr(buf, "\r\n\r\n")) {
        send_error(r, 400, "请求格式错误");
        return -1;
    }
    char *eol = strstr(buf, "\r\n");
    if (!eol) { send_error(r, 400, "请求行格式错误"); return -1; }
    *eol = '\0';
    if (sscanf(buf, "%15s %4095s", r->method, r->target) != 2) {
        send_error(r, 400, "请求行格式错误");
        return -1;
    }
    return 0;
}

static void serve_file(Req *r, const char *file)
{
    int fd = open(file, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        send_error(r, errno == EACCES ? 403 : 404, "无法打开文件");
        return;
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        send_error(r, 404, "文件不存在");
        return;
    }
    char date[64];
    http_date(date, sizeof(date));
    char hdr[1024];
    snprintf(hdr, sizeof(hdr),
             "HTTP/1.1 200 OK\r\n"
             "Server: %s\r\n"
             "Date: %s\r\n"
             "Content-Type: %s\r\n"
             "Content-Length: %lld\r\n"
             "Cache-Control: no-store, max-age=0\r\n"
             "X-Content-Type-Options: nosniff\r\n"
             "Connection: close\r\n\r\n",
             SERVER_NAME, date, mime_type(file), (long long)st.st_size);
    r->status = 200;
    if (send_all(r->fd, hdr, strlen(hdr)) != 0) { close(fd); return; }
    if (strcmp(r->method, "HEAD") == 0) { close(fd); return; }

    char fbuf[16384];
    for (;;) {
        ssize_t n = read(fd, fbuf, sizeof(fbuf));
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (n == 0) break;
        if (send_all(r->fd, fbuf, (size_t)n) != 0) break;
        r->sent += (size_t)n;
    }
    close(fd);
}

static void handle_request(Req *r)
{
    if (strcmp(r->method, "GET") != 0 && strcmp(r->method, "HEAD") != 0) {
        if (strcmp(r->method, "OPTIONS") == 0) {
            r->status = 204;
            const char *h = "HTTP/1.1 204 No Content\r\nServer: " SERVER_NAME
                            "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            send_all(r->fd, h, strlen(h));
            return;
        }
        send_error(r, 405, "只支持 GET / HEAD");
        return;
    }

    size_t plen = strcspn(r->target, "?");
    if (plen == 0 || r->target[0] != '/') { send_error(r, 400, "路径不合法"); return; }
    char decoded[4096];
    char rawpath[4096];
    memcpy(rawpath, r->target, plen);
    rawpath[plen] = '\0';
    if (url_decode(rawpath, decoded, sizeof(decoded)) != 0) {
        send_error(r, 400, "路径编码不合法");
        return;
    }
    if (decoded[0] != '/') { send_error(r, 400, "路径不合法"); return; }

    char candidate[PATH_MAX * 2];
    struct stat st;
    char real[PATH_MAX];
    int n = snprintf(candidate, sizeof(candidate), "%s%s", ROOT_REAL, decoded);
    if (n < 0 || (size_t)n >= sizeof(candidate)) { send_error(r, 404, "路径过长"); return; }
    if (!realpath(candidate, real)) {
        send_error(r, errno == EACCES ? 403 : 404, "文件不存在");
        return;
    }
    if (stat(real, &st) == 0 && S_ISDIR(st.st_mode)) {
        char idx[PATH_MAX * 2];
        n = snprintf(idx, sizeof(idx), "%s/index.html", real);
        if (n < 0 || (size_t)n >= sizeof(idx) || !realpath(idx, real)) {
            send_error(r, 404, "目录下没有 index.html");
            return;
        }
    }
    /* 符号链接/.. 解析后仍必须位于前端目录内 */
    size_t rlen = strlen(ROOT_REAL);
    if (!(strcmp(real, ROOT_REAL) == 0 ||
          (strncmp(real, ROOT_REAL, rlen) == 0 && real[rlen] == '/'))) {
        send_error(r, 403, "禁止访问前端目录之外的文件");
        return;
    }
    if (stat(real, &st) != 0 || !S_ISREG(st.st_mode)) {
        send_error(r, 404, "文件不存在");
        return;
    }
    serve_file(r, real);
}

static void *worker(void *arg)
{
    ConnArg *a = (ConnArg *)arg;
    Req r;
    memset(&r, 0, sizeof(r));
    r.fd = a->fd;
    snprintf(r.peer, sizeof(r.peer), "%s", a->peer);

    if (read_header(&r) == 0) handle_request(&r);
    fprintf(stderr, "[frontend] %s - \"%s %s\" %d %zu\n",
            r.peer, r.method[0] ? r.method : "-",
            r.target[0] ? r.target : "-", r.status, r.sent);
    fflush(stderr);
    close(a->fd);
    free(a);
    return NULL;
}

int main(void)
{
    char exe[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) {
        fprintf(stderr, "[错误] 无法确定前端目录\n");
        return 1;
    }
    exe[n] = '\0';
    char *slash = strrchr(exe, '/');
    if (!slash) { fprintf(stderr, "[错误] 无法解析路径\n"); return 1; }
    *slash = '\0';
    if (!realpath(exe, ROOT_REAL)) {
        fprintf(stderr, "[错误] 前端目录不存在：%s\n", exe);
        return 1;
    }

    const char *eh = getenv("WEB_HOST");
    if (eh && *eh) snprintf(WEB_HOST, sizeof(WEB_HOST), "%s", eh);
    const char *ep = getenv("WEB_PORT");
    if (ep && *ep) WEB_PORT = atoi(ep);

    signal(SIGPIPE, SIG_IGN);

    printf("==============================================================\n");
    printf("  CausalNode WebUI · 前端静态服务 (C)\n");
    printf("  监听地址 : http://%s:%d\n", WEB_HOST, WEB_PORT);
    printf("  页面目录 : %s\n", ROOT_REAL);
    printf("  后端 API : 另见 backend/server（默认端口 10011）\n");
    printf("==============================================================\n");
    fflush(stdout);

    char portstr[16];
    snprintf(portstr, sizeof(portstr), "%d", WEB_PORT);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    int gai = getaddrinfo(WEB_HOST, portstr, &hints, &res);
    if (gai != 0) {
        fprintf(stderr, "[错误] 无法解析监听地址 %s:%s — %s\n", WEB_HOST, portstr, gai_strerror(gai));
        return 1;
    }
    int ls = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        ls = socket(ai->ai_family, ai->ai_socktype | SOCK_CLOEXEC, ai->ai_protocol);
        if (ls < 0) continue;
        int one = 1;
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        if (bind(ls, ai->ai_addr, ai->ai_addrlen) == 0 && listen(ls, 128) == 0) break;
        close(ls);
        ls = -1;
    }
    freeaddrinfo(res);
    if (ls < 0) {
        fprintf(stderr, "[错误] 无法监听 %s:%d — %s\n", WEB_HOST, WEB_PORT, strerror(errno));
        return 1;
    }

    for (;;) {
        struct sockaddr_storage ss;
        socklen_t slen = sizeof(ss);
        int cfd = accept4(ls, (struct sockaddr *)&ss, &slen, SOCK_CLOEXEC);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            if (errno == EBADF || errno == EINVAL) break;
            usleep(50000);
            continue;
        }
        ConnArg *a = (ConnArg *)calloc(1, sizeof(*a));
        if (!a) { close(cfd); continue; }
        a->fd = cfd;
        a->addr = ss;
        a->alen = slen;
        if (ss.ss_family == AF_INET) {
            struct sockaddr_in *s4 = (struct sockaddr_in *)&ss;
            inet_ntop(AF_INET, &s4->sin_addr, a->peer, sizeof(a->peer));
        } else if (ss.ss_family == AF_INET6) {
            struct sockaddr_in6 *s6 = (struct sockaddr_in6 *)&ss;
            inet_ntop(AF_INET6, &s6->sin6_addr, a->peer, sizeof(a->peer));
        } else {
            snprintf(a->peer, sizeof(a->peer), "?");
        }
        pthread_t th;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&th, &attr, worker, a) != 0) {
            close(cfd);
            free(a);
        }
        pthread_attr_destroy(&attr);
    }
    close(ls);
    return 0;
}
