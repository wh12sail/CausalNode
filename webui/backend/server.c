/*
 * CausalNode WebUI - 本地规则推演控制台后端（纯 C 实现）
 * Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
 * SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
 * Additional terms and conditions apply; see LICENSE-ADDENDUM.
 *
 * 设计约束（与仓库 README 一致）：
 *   - 这里不是大模型网关。所有结论都来自本机 ./aic_seed，后端不生成任何文本。
 *   - 只绑定 127.0.0.1；不提供账号、演示模板、/api/chat/stream。
 *   - POST /api/run 用白名单把网页表单转成 argv，逐行把真实 stdout/stderr
 *     通过 SSE 推给前端，最后返回真实退出码。
 *   - 只用 libc + pthread，无 Python / Node / 第三方库依赖。
 *
 * 编译：gcc -O2 -Wall -Wextra -o server server.c -lpthread
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define VERSION "0.01.0"
#define SERVER_NAME "CausalNodeConsole/0.1"
#define WINDOW_TITLE "CausalNode"
#define MAX_BODY (1024 * 1024)

static char PATH_APP[PATH_MAX];
static char PATH_REPO[PATH_MAX];
static char PATH_AIC[PATH_MAX];
static char PATH_RULES[PATH_MAX];
static char PATH_WINDOWCTL[PATH_MAX];
static char API_HOST[256] = "127.0.0.1";
static int API_PORT = 10011;

static volatile sig_atomic_t g_child_pid = 0;
static pthread_mutex_t g_exec_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_state_lock = PTHREAD_MUTEX_INITIALIZER;
static pid_t g_exec_pid = 0;

/* ============================================================
 * 通用字符串缓冲
 * ============================================================ */
typedef struct {
    char *p;
    size_t len, cap;
} Buf;

static void binit(Buf *b) { b->p = NULL; b->len = b->cap = 0; }
static void bfree(Buf *b) { free(b->p); b->p = NULL; b->len = b->cap = 0; }

static void breserve(Buf *b, size_t need)
{
    if (b->len + need + 1 <= b->cap) return;
    size_t nc = b->cap ? b->cap * 2 : 256;
    while (nc < b->len + need + 1) nc *= 2;
    char *np = (char *)realloc(b->p, nc);
    if (!np) { perror("realloc"); exit(1); }
    b->p = np;
    b->cap = nc;
}

static void baddn(Buf *b, const char *s, size_t n)
{
    breserve(b, n);
    if (n) memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = '\0';
}

static void badds(Buf *b, const char *s) { baddn(b, s, strlen(s)); }
static void baddc(Buf *b, char c) { baddn(b, &c, 1); }

static void baddf(Buf *b, const char *fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n > 0) {
        breserve(b, (size_t)n);
        vsnprintf(b->p + b->len, (size_t)n + 1, fmt, ap2);
        b->len += (size_t)n;
    }
    va_end(ap2);
}

/* JSON 字符串转义（UTF-8 原样输出，控制字符转义） */
static void bjson(Buf *b, const char *s, size_t n)
{
    baddc(b, '"');
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"':  badds(b, "\\\""); break;
        case '\\': badds(b, "\\\\"); break;
        case '\b': badds(b, "\\b"); break;
        case '\f': badds(b, "\\f"); break;
        case '\n': badds(b, "\\n"); break;
        case '\r': badds(b, "\\r"); break;
        case '\t': badds(b, "\\t"); break;
        default:
            if (c < 0x20) baddf(b, "\\u%04x", c);
            else baddc(b, (char)c);
        }
    }
    baddc(b, '"');
}

static void bjson_c(Buf *b, const char *s) { bjson(b, s, strlen(s)); }

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) { perror("malloc"); exit(1); }
    return p;
}

static char *xstrndup(const char *s, size_t n)
{
    char *p = (char *)xmalloc(n + 1);
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static char *xstrdup(const char *s) { return xstrndup(s, strlen(s)); }

/* ============================================================
 * 极简 JSON 解析器（只用于网页提交的请求体）
 * ============================================================ */
enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };

typedef struct JVal {
    int type;
    int b;
    double num;
    char *str;
    size_t slen;
    struct JVal **items;
    size_t nitems;
    char **keys;
    size_t *klens;
    struct JVal **vals;
    size_t npairs;
} JVal;

typedef struct {
    const char *s;
    size_t len, pos;
    int err;
} JParser;

static JVal *jnew(int type)
{
    JVal *v = (JVal *)calloc(1, sizeof(*v));
    if (!v) { perror("calloc"); exit(1); }
    v->type = type;
    return v;
}

static void jfree(JVal *v)
{
    if (!v) return;
    if (v->type == J_STR) free(v->str);
    else if (v->type == J_ARR) {
        for (size_t i = 0; i < v->nitems; i++) jfree(v->items[i]);
        free(v->items);
    } else if (v->type == J_OBJ) {
        for (size_t i = 0; i < v->npairs; i++) {
            free(v->keys[i]);
            jfree(v->vals[i]);
        }
        free(v->keys);
        free(v->klens);
        free(v->vals);
    }
    free(v);
}

static void jskip(JParser *p)
{
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') p->pos++;
        else break;
    }
}

static int hex4(JParser *p, unsigned *out)
{
    if (p->pos + 4 > p->len) return 0;
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p->s[p->pos++];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else return 0;
    }
    *out = v;
    return 1;
}

static int utf8_put(unsigned cp, char *out)
{
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

static char *jparse_string(JParser *p, size_t *outlen)
{
    if (p->pos >= p->len || p->s[p->pos] != '"') { p->err = 1; return NULL; }
    p->pos++;
    Buf b;
    binit(&b);
    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos++];
        if (c == '"') {
            if (!b.p) baddn(&b, "", 0);
            *outlen = b.len;
            return b.p;
        }
        if (c < 0x20) break;
        if (c != '\\') { baddc(&b, (char)c); continue; }
        if (p->pos >= p->len) break;
        char e = p->s[p->pos++];
        switch (e) {
        case '"':  baddc(&b, '"'); break;
        case '\\': baddc(&b, '\\'); break;
        case '/':  baddc(&b, '/'); break;
        case 'b':  baddc(&b, '\b'); break;
        case 'f':  baddc(&b, '\f'); break;
        case 'n':  baddc(&b, '\n'); break;
        case 'r':  baddc(&b, '\r'); break;
        case 't':  baddc(&b, '\t'); break;
        case 'u': {
            unsigned cp;
            if (!hex4(p, &cp)) { p->err = 1; bfree(&b); return NULL; }
            if (cp >= 0xD800 && cp <= 0xDBFF) {
                if (p->pos + 2 > p->len || p->s[p->pos] != '\\' || p->s[p->pos + 1] != 'u') {
                    p->err = 1; bfree(&b); return NULL;
                }
                p->pos += 2;
                unsigned lo;
                if (!hex4(p, &lo) || lo < 0xDC00 || lo > 0xDFFF) {
                    p->err = 1; bfree(&b); return NULL;
                }
                cp = 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
            } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                p->err = 1; bfree(&b); return NULL;
            }
            char enc[4];
            int n = utf8_put(cp, enc);
            baddn(&b, enc, (size_t)n);
            break;
        }
        default:
            p->err = 1; bfree(&b); return NULL;
        }
    }
    p->err = 1;
    bfree(&b);
    return NULL;
}

static JVal *jparse_value(JParser *p, int depth);

static JVal *jparse_array(JParser *p, int depth)
{
    p->pos++; /* '[' */
    JVal *v = jnew(J_ARR);
    jskip(p);
    if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; return v; }
    for (;;) {
        JVal *item = jparse_value(p, depth + 1);
        if (!item) { jfree(v); return NULL; }
        v->items = (JVal **)realloc(v->items, (v->nitems + 1) * sizeof(JVal *));
        if (!v->items) { perror("realloc"); exit(1); }
        v->items[v->nitems++] = item;
        jskip(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; return v; }
        break;
    }
    p->err = 1;
    jfree(v);
    return NULL;
}

static JVal *jparse_object(JParser *p, int depth)
{
    p->pos++; /* '{' */
    JVal *v = jnew(J_OBJ);
    jskip(p);
    if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return v; }
    for (;;) {
        jskip(p);
        size_t kl = 0;
        char *k = jparse_string(p, &kl);
        if (!k) { jfree(v); return NULL; }
        jskip(p);
        if (p->pos >= p->len || p->s[p->pos] != ':') {
            free(k); p->err = 1; jfree(v); return NULL;
        }
        p->pos++;
        JVal *val = jparse_value(p, depth + 1);
        if (!val) { free(k); jfree(v); return NULL; }
        v->keys = (char **)realloc(v->keys, (v->npairs + 1) * sizeof(char *));
        v->klens = (size_t *)realloc(v->klens, (v->npairs + 1) * sizeof(size_t));
        v->vals = (JVal **)realloc(v->vals, (v->npairs + 1) * sizeof(JVal *));
        if (!v->keys || !v->klens || !v->vals) { perror("realloc"); exit(1); }
        v->keys[v->npairs] = k;
        v->klens[v->npairs] = kl;
        v->vals[v->npairs] = val;
        v->npairs++;
        jskip(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return v; }
        break;
    }
    p->err = 1;
    jfree(v);
    return NULL;
}

static JVal *jparse_value(JParser *p, int depth)
{
    if (depth > 32) { p->err = 1; return NULL; }
    jskip(p);
    if (p->pos >= p->len) { p->err = 1; return NULL; }
    char c = p->s[p->pos];
    if (c == '"') {
        size_t n = 0;
        char *s = jparse_string(p, &n);
        if (!s) return NULL;
        JVal *v = jnew(J_STR);
        v->str = s;
        v->slen = n;
        return v;
    }
    if (c == '{') return jparse_object(p, depth);
    if (c == '[') return jparse_array(p, depth);
    if (p->pos + 4 <= p->len && memcmp(p->s + p->pos, "true", 4) == 0) {
        p->pos += 4;
        JVal *v = jnew(J_BOOL);
        v->b = 1;
        return v;
    }
    if (p->pos + 5 <= p->len && memcmp(p->s + p->pos, "false", 5) == 0) {
        p->pos += 5;
        return jnew(J_BOOL);
    }
    if (p->pos + 4 <= p->len && memcmp(p->s + p->pos, "null", 4) == 0) {
        p->pos += 4;
        return jnew(J_NULL);
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        char *end = NULL;
        double d = strtod(p->s + p->pos, &end);
        if (end == p->s + p->pos || end > p->s + p->len) { p->err = 1; return NULL; }
        p->pos = (size_t)(end - p->s);
        JVal *v = jnew(J_NUM);
        v->num = d;
        return v;
    }
    p->err = 1;
    return NULL;
}

static JVal *json_parse(const char *s, size_t len)
{
    JParser p;
    p.s = s; p.len = len; p.pos = 0; p.err = 0;
    JVal *v = jparse_value(&p, 0);
    if (!v) return NULL;
    jskip(&p);
    if (p.err || p.pos != p.len) { jfree(v); return NULL; }
    return v;
}

static JVal *jget(const JVal *o, const char *key)
{
    if (!o || o->type != J_OBJ) return NULL;
    size_t klen = strlen(key);
    for (size_t i = o->npairs; i-- > 0;) {
        if (o->klens[i] == klen && memcmp(o->keys[i], key, klen) == 0)
            return o->vals[i];
    }
    return NULL;
}

/* 把 JSON 值当整数取（接受数字或数字字符串，和 Python int() 行为接近） */
static int jval_long(const JVal *v, long *out)
{
    if (!v) return 0;
    if (v->type == J_NUM) {
        if (v->num != v->num || v->num > 9e15 || v->num < -9e15) return 0;
        *out = (long)v->num;
        return 1;
    }
    if (v->type == J_STR) {
        char tmp[64];
        if (v->slen == 0 || v->slen >= sizeof(tmp)) return 0;
        if (memchr(v->str, '\0', v->slen)) return 0;
        memcpy(tmp, v->str, v->slen);
        tmp[v->slen] = '\0';
        char *p = tmp;
        while (*p && isspace((unsigned char)*p)) p++;
        errno = 0;
        char *end = NULL;
        long n = strtol(p, &end, 10);
        if (end == p || errno == ERANGE) return 0;
        while (*end && isspace((unsigned char)*end)) end++;
        if (*end) return 0;
        *out = n;
        return 1;
    }
    return 0;
}

/* ============================================================
 * 命令白名单与参数校验
 * ============================================================ */
typedef struct {
    const char *id;
    const char *kind;
    const char *hint;
    int lo, hi;
} CmdSpec;

static const CmdSpec COMMANDS[] = {
    {"say",        "triples", "投喂一条或多条事实，触发前向推理", 1, 32},
    {"explain",    "triple",  "解释一条结论的规则依据",           1, 1},
    {"report",     "none",    "报告当前内核掌握的规则与事实",     0, 0},
    {"query",      "query",   "回溯查询：X/Y/Z/W 为变量，* 为通配", 1, 32},
    {"audit",      "audit",   "指令级审计：x86-64 汇编 → 规则推演 → 判词", 1, 2},
    {"compress",   "text",    "文言压缩：复杂因果 → 成语槽",      1, 1},
    {"decompress", "text",    "按需解压：成语槽 → 原始因果串",    1, 1},
    {"roundtrip",  "text",    "无损自检：压缩→解压逐字节比对",    1, 1},
    {"crosscheck", "none",    "前向链与回溯路径对拍",             0, 0},
    {"logic",      "none",    "回溯内核 13 条不变量自检",         0, 0},
    {"archive",    "archive", "两层归档：.tar + .xz",             0, 1},
    {"train",      "trainfile", "从案例文件训练（会写入 cold_repo）", 1, 1},
};
#define NCOMMANDS (sizeof(COMMANDS) / sizeof(COMMANDS[0]))

static int valid_triple(const char *s, size_t n)
{
    if (n == 0) return 0;
    size_t i = 0;
    if (s[0] == '!') i = 1;
    int segs = 1, chars = 0;
    for (; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '|') {
            if (chars < 1 || chars > 64) return 0;
            segs++;
            chars = 0;
        } else {
            if (c < 0x20) return 0;
            if ((c & 0xC0) != 0x80) chars++; /* UTF-8 码点数 */
        }
    }
    if (chars < 1 || chars > 64) return 0;
    return segs == 3;
}

static int valid_text(const char *s, size_t n)
{
    if (n > 8191) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c <= 0x08 || c == 0x0B || c == 0x0C || (c >= 0x0E && c <= 0x1F))
            return 0;
    }
    return 1;
}

static int is_digits4(const char *s, size_t n)
{
    if (n < 1 || n > 4) return 0;
    for (size_t i = 0; i < n; i++)
        if (s[i] < '0' || s[i] > '9') return 0;
    return 1;
}

/* 把 base 与 rel 拼接并做词法规范化（等价 os.path.abspath(os.path.join(base, rel))） */
static int path_join_abs(const char *base, const char *rel, char *out, size_t outsz)
{
    char raw[PATH_MAX * 2];
    if (rel[0] == '/') snprintf(raw, sizeof(raw), "%s", rel);
    else snprintf(raw, sizeof(raw), "%s/%s", base, rel);

    const char *comps[512];
    int ncomp = 0;
    char *copy = xstrdup(raw);
    char *p = copy;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        char *start = p;
        while (*p && *p != '/') p++;
        if (*p) *p++ = '\0';
        if (strcmp(start, ".") == 0) continue;
        if (strcmp(start, "..") == 0) {
            if (ncomp > 0) ncomp--;
            continue;
        }
        if (ncomp >= 512) { free(copy); return 0; }
        comps[ncomp++] = start;
    }
    if (outsz < 2) { free(copy); return 0; }
    size_t pos = 0;
    if (ncomp == 0) {
        if (outsz < 2) { free(copy); return 0; }
        out[pos++] = '/';
    } else {
        for (int i = 0; i < ncomp; i++) {
            size_t l = strlen(comps[i]);
            if (pos + 1 + l >= outsz) { free(copy); return 0; }
            out[pos++] = '/';
            memcpy(out + pos, comps[i], l);
            pos += l;
        }
    }
    out[pos] = '\0';
    free(copy);
    return 1;
}

static int under_repo_path(const char *candidate)
{
    size_t blen = strlen(PATH_REPO);
    if (strcmp(candidate, PATH_REPO) == 0) return 1;
    return strncmp(candidate, PATH_REPO, blen) == 0 && candidate[blen] == '/';
}

static int is_regular_file(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* 返回 1 成功；失败时 *err 为 malloc 的错误消息 */
static int validate_request(const JVal *body, char ***out_argv, int *out_argc, char **err)
{
    JVal *cmdv = jget(body, "cmd");
    if (!cmdv || cmdv->type != J_STR) {
        Buf m; binit(&m);
        badds(&m, "未知命令：");
        if (cmdv && cmdv->type == J_STR) baddn(&m, cmdv->str, cmdv->slen);
        *err = m.p;
        return 0;
    }

    const CmdSpec *spec = NULL;
    for (size_t i = 0; i < NCOMMANDS; i++) {
        if (strlen(COMMANDS[i].id) == cmdv->slen &&
            memcmp(COMMANDS[i].id, cmdv->str, cmdv->slen) == 0) {
            spec = &COMMANDS[i];
            break;
        }
    }
    if (!spec) {
        Buf m; binit(&m);
        badds(&m, "未知命令：");
        baddn(&m, cmdv->str, cmdv->slen);
        *err = m.p;
        return 0;
    }

    JVal *av = jget(body, "args");
    size_t nargs = 0;
    if (av) {
        if (av->type != J_ARR) { *err = xstrdup("args 必须是数组"); return 0; }
        nargs = av->nitems;
    }
    if ((int)nargs < spec->lo || (int)nargs > spec->hi) {
        Buf m; binit(&m);
        baddf(&m, "%s 需要 %d~%d 个参数，收到 %zu 个", spec->id, spec->lo, spec->hi, nargs);
        *err = m.p;
        return 0;
    }

    char **argv = (char **)calloc(nargs + 4, sizeof(char *));
    if (!argv) { perror("calloc"); exit(1); }
    int argc = 0;
    argv[argc++] = xstrdup(PATH_AIC);
    argv[argc++] = xstrdup(spec->id);

#define FAIL_MSG(...) do { \
        Buf _m; binit(&_m); baddf(&_m, __VA_ARGS__); \
        *err = _m.p; \
        for (int _i = 0; _i < argc; _i++) free(argv[_i]); \
        free(argv); \
        return 0; \
    } while (0)

    if (strcmp(spec->kind, "none") == 0) {
        /* 参数个数已校验为 0 */
    } else if (strcmp(spec->kind, "triple") == 0) {
        JVal *v = av->items[0];
        if (v->type != J_STR || !valid_triple(v->str, v->slen)) {
            if (v->type == J_STR) FAIL_MSG("三元组格式应为 主体|谓词|客体（可用 ! 前缀表示判假）");
            FAIL_MSG("%s", "三元组格式应为 主体|谓词|客体（可用 ! 前缀表示判假）");
        }
        argv[argc++] = xstrndup(v->str, v->slen);
    } else if (strcmp(spec->kind, "triples") == 0) {
        for (size_t i = 0; i < nargs; i++) {
            JVal *v = av->items[i];
            if (v->type != J_STR || !valid_triple(v->str, v->slen)) {
                if (v->type == J_STR) FAIL_MSG("不是合法三元组：%s", v->str);
                FAIL_MSG("%s", "不是合法三元组：?");
            }
            argv[argc++] = xstrndup(v->str, v->slen);
        }
    } else if (strcmp(spec->kind, "query") == 0) {
        JVal *v = av->items[0];
        if (v->type != J_STR || !valid_triple(v->str, v->slen))
            FAIL_MSG("%s", "查询目标应为三元组，变量写 X/Y/Z/W，通配写 *");
        argv[argc++] = xstrndup(v->str, v->slen);
        size_t i = 1;
        if (i < nargs && av->items[i]->type == J_STR &&
            is_digits4(av->items[i]->str, av->items[i]->slen)) {
            char num[32];
            long n = strtol(av->items[i]->str, NULL, 10);
            snprintf(num, sizeof(num), "%ld", n);
            argv[argc++] = xstrdup(num);
            i++;
        }
        for (; i < nargs; i++) {
            JVal *q = av->items[i];
            if (q->type != J_STR || !valid_triple(q->str, q->slen)) {
                if (q->type == J_STR) FAIL_MSG("查询前提不是合法三元组：%s", q->str);
                FAIL_MSG("%s", "查询前提不是合法三元组：?");
            }
            argv[argc++] = xstrndup(q->str, q->slen);
        }
    } else if (strcmp(spec->kind, "text") == 0) {
        JVal *v = av->items[0];
        if (v->type != J_STR || !valid_text(v->str, v->slen))
            FAIL_MSG("%s", "文本为空、含控制字符或超过 8191 字节");
        argv[argc++] = xstrndup(v->str, v->slen);
    } else if (strcmp(spec->kind, "audit") == 0) {
        JVal *v = av->items[0];
        char cand[PATH_MAX];
        if (v->type != J_STR || v->slen == 0 || memchr(v->str, '\0', v->slen))
            FAIL_MSG("%s", "汇编文件必须位于仓库内且真实存在（samples/ 或 evidence/）");
        char *rel = xstrndup(v->str, v->slen);
        int ok = path_join_abs(PATH_REPO, rel, cand, sizeof(cand));
        free(rel);
        if (!ok || !under_repo_path(cand) || !is_regular_file(cand))
            FAIL_MSG("%s", "汇编文件必须位于仓库内且真实存在（samples/ 或 evidence/）");
        argv[argc++] = xstrdup(cand);
        if (nargs == 2) {
            JVal *o = av->items[1];
            char outdir[PATH_MAX];
            if (o->type != J_STR || memchr(o->str, '\0', o->slen))
                FAIL_MSG("%s", "卷宗目录必须位于仓库内");
            char *orel = xstrndup(o->str, o->slen);
            int ok2 = path_join_abs(PATH_REPO, orel, outdir, sizeof(outdir));
            free(orel);
            if (!ok2 || !under_repo_path(outdir))
                FAIL_MSG("%s", "卷宗目录必须位于仓库内");
            argv[argc++] = xstrdup(outdir);
        }
    } else if (strcmp(spec->kind, "archive") == 0) {
        if (nargs == 1) {
            JVal *v = av->items[0];
            if (v->type != J_STR || v->slen != 5 || memcmp(v->str, "clean", 5) != 0)
                FAIL_MSG("%s", "archive 只接受可选参数 clean");
            argv[argc++] = xstrdup("clean");
        }
    } else if (strcmp(spec->kind, "trainfile") == 0) {
        JVal *v = av->items[0];
        char cand[PATH_MAX];
        if (v->type != J_STR || v->slen == 0 || memchr(v->str, '\0', v->slen) ||
            (v->slen == 1 && v->str[0] == '-'))
            FAIL_MSG("%s", "训练案例文件必须位于仓库内且真实存在（如 train_cases.example.txt）");
        char *rel = xstrndup(v->str, v->slen);
        int ok = path_join_abs(PATH_REPO, rel, cand, sizeof(cand));
        free(rel);
        if (!ok || !under_repo_path(cand) || !is_regular_file(cand))
            FAIL_MSG("%s", "训练案例文件必须位于仓库内且真实存在（如 train_cases.example.txt）");
        argv[argc++] = xstrdup(cand);
    } else {
        FAIL_MSG("%s", "内部错误：未实现的参数类型");
    }
#undef FAIL_MSG

    *out_argv = argv;
    *out_argc = argc;
    return 1;
}

/* ============================================================
 * 冷记忆规则只读解析（cold_repo/rules/*.rule 的 # key: value 头）
 * ============================================================ */
typedef struct {
    char *name;
    char *kv[10];
    char **premises;
    size_t np, cp;
    char **sigs;
    size_t ns, cs;
} Rule;

static const char *RKEYS[10] = {
    "rule_id", "origin", "active", "verified", "refuted",
    "support", "premise", "conclusion", "polarity", "sig"
};

static int rule_filter(const struct dirent *d)
{
    size_t n = strlen(d->d_name);
    return n >= 5 && strcmp(d->d_name + n - 5, ".rule") == 0;
}

static char *trim_inplace(char *s)
{
    while (*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = '\0';
    return s;
}

static void strlist_push(char ***arr, size_t *n, size_t *cap, const char *s)
{
    if (*n == *cap) {
        *cap = *cap ? *cap * 2 : 4;
        *arr = (char **)realloc(*arr, *cap * sizeof(char *));
        if (!*arr) { perror("realloc"); exit(1); }
    }
    (*arr)[(*n)++] = xstrdup(s);
}

static void rule_free(Rule *r)
{
    free(r->name);
    for (int i = 0; i < 10; i++) free(r->kv[i]);
    for (size_t i = 0; i < r->np; i++) free(r->premises[i]);
    free(r->premises);
    for (size_t i = 0; i < r->ns; i++) free(r->sigs[i]);
    free(r->sigs);
}

static int rule_parse_file(const char *path, const char *name, Rule *r)
{
    memset(r, 0, sizeof(*r));
    r->name = xstrdup(name);
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    while ((n = getline(&line, &cap, fp)) >= 0) {
        (void)n;
        char *s = trim_inplace(line);
        if (*s != '#') continue;
        char *body = trim_inplace(s + 1);
        char *colon = strchr(body, ':');
        if (!colon) continue;
        *colon = '\0';
        char *key = trim_inplace(body);
        char *val = trim_inplace(colon + 1);
        int idx = -1;
        for (int i = 0; i < 10; i++) {
            if (strcmp(key, RKEYS[i]) == 0) { idx = i; break; }
        }
        if (idx < 0) continue;
        if (idx == 6) strlist_push(&r->premises, &r->np, &r->cp, val);
        else if (idx == 9) strlist_push(&r->sigs, &r->ns, &r->cs, val);
        else { free(r->kv[idx]); r->kv[idx] = xstrdup(val); }
    }
    free(line);
    fclose(fp);
    return 1;
}

static int list_rules(const char *dir, struct dirent ***out_list)
{
    *out_list = NULL;
    return scandir(dir, out_list, rule_filter, alphasort);
}

static int count_rules(void)
{
    struct dirent **list = NULL;
    int n = list_rules(PATH_RULES, &list);
    if (n < 0) return 0;
    for (int i = 0; i < n; i++) free(list[i]);
    free(list);
    return n;
}

static void build_rules_json(Buf *out, int *count_out)
{
    struct dirent **list = NULL;
    int n = list_rules(PATH_RULES, &list);
    int count = 0;
    Buf arr;
    binit(&arr);
    badds(&arr, "[");
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            char path[PATH_MAX];
            snprintf(path, sizeof(path), "%s/%s", PATH_RULES, list[i]->d_name);
            Rule r;
            if (!rule_parse_file(path, list[i]->d_name, &r)) { free(list[i]); continue; }
            if (count) baddc(&arr, ',');
            badds(&arr, "{\"file\":");
            bjson_c(&arr, r.name);
            badds(&arr, ",\"premises\":[");
            for (size_t j = 0; j < r.np; j++) {
                if (j) baddc(&arr, ',');
                bjson_c(&arr, r.premises[j]);
            }
            badds(&arr, "],\"sigs\":[");
            for (size_t j = 0; j < r.ns; j++) {
                if (j) baddc(&arr, ',');
                bjson_c(&arr, r.sigs[j]);
            }
            baddc(&arr, ']');
            for (int k = 0; k < 10; k++) {
                if (k == 6 || k == 9 || !r.kv[k]) continue;
                badds(&arr, ",\"");
                badds(&arr, RKEYS[k]);
                badds(&arr, "\":");
                bjson_c(&arr, r.kv[k]);
            }
            baddc(&arr, '}');
            count++;
            rule_free(&r);
            free(list[i]);
        }
    }
    free(list);
    badds(&arr, "]");
    badds(out, "{\"count\":");
    baddf(out, "%d", count);
    badds(out, ",\"rules\":");
    baddn(out, arr.p, arr.len);
    baddc(out, '}');
    bfree(&arr);
    if (count_out) *count_out = count;
}

/* ============================================================
 * HTTP 基础
 * ============================================================ */
typedef struct {
    int fd;
    char peer[INET6_ADDRSTRLEN + 8];
    int is_loopback;
    char method[16];
    char target[4096];
    char *body;
    size_t body_len;
    int status;
} Req;

typedef struct {
    int fd;
    struct sockaddr_storage addr;
    socklen_t alen;
    char peer[INET6_ADDRSTRLEN + 8];
    int is_loopback;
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

static const char *status_reason(int code)
{
    switch (code) {
    case 200: return "OK";
    case 204: return "No Content";
    case 302: return "Found";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 409: return "Conflict";
    case 411: return "Length Required";
    case 413: return "Payload Too Large";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 503: return "Service Unavailable";
    case 504: return "Gateway Timeout";
    default:  return "OK";
    }
}

static void http_date(char *out, size_t n)
{
    time_t now = time(NULL);
    struct tm g;
    gmtime_r(&now, &g);
    strftime(out, n, "%a, %d %b %Y %H:%M:%S GMT", &g);
}

static void send_headers(int fd, int status, const char *ctype, size_t clen,
                         int cors, int sse, int no_body)
{
    char date[64];
    http_date(date, sizeof(date));
    Buf h;
    binit(&h);
    baddf(&h, "HTTP/1.1 %d %s\r\n", status, status_reason(status));
    baddf(&h, "Server: %s\r\n", SERVER_NAME);
    baddf(&h, "Date: %s\r\n", date);
    if (ctype) baddf(&h, "Content-Type: %s\r\n", ctype);
    if (sse) {
        badds(&h, "Cache-Control: no-cache\r\nX-Accel-Buffering: no\r\n");
    } else if (!no_body) {
        baddf(&h, "Content-Length: %zu\r\n", clen);
    } else {
        badds(&h, "Content-Length: 0\r\n");
    }
    if (cors) {
        badds(&h, "Access-Control-Allow-Origin: *\r\n");
        badds(&h, "Access-Control-Allow-Headers: Content-Type\r\n");
        badds(&h, "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n");
    }
    badds(&h, "Connection: close\r\n\r\n");
    send_all(fd, h.p, h.len);
    bfree(&h);
}

static void resp_json(Req *r, int status, const char *json, size_t len)
{
    r->status = status;
    send_headers(r->fd, status, "application/json; charset=utf-8", len, 1, 0, 0);
    if (len) send_all(r->fd, json, len);
}

static void resp_error(Req *r, int status, const char *msg)
{
    Buf b;
    binit(&b);
    badds(&b, "{\"error\":");
    bjson_c(&b, msg);
    baddc(&b, '}');
    resp_json(r, status, b.p, b.len);
    bfree(&b);
}

/* 读取一条 HTTP 请求（仅本服务所需的 GET/POST/OPTIONS） */
static int read_request(Req *r, int *close_now)
{
    *close_now = 0;
    Buf raw;
    binit(&raw);
    char tmp[8192];
    size_t hdr_end = 0;
    char *found = NULL;

    while (!found) {
        ssize_t n = recv(r->fd, tmp, sizeof(tmp), 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            bfree(&raw);
            return -1;
        }
        if (n == 0) { bfree(&raw); return -1; }
        baddn(&raw, tmp, (size_t)n);
        found = (char *)memmem(raw.p, raw.len, "\r\n\r\n", 4);
        if (!found && raw.len > 65536) {
            resp_error(r, 431, "请求头过大");
            *close_now = 1;
            bfree(&raw);
            return 0;
        }
    }
    hdr_end = (size_t)(found - raw.p);

    char *hdr = xstrndup(raw.p, hdr_end);
    char *save = NULL;
    char *line = strtok_r(hdr, "\r\n", &save);
    if (!line) { free(hdr); bfree(&raw); return -1; }
    if (sscanf(line, "%15s %4095s", r->method, r->target) != 2) {
        resp_error(r, 400, "请求行格式错误");
        free(hdr); bfree(&raw); *close_now = 1; return 0;
    }

    size_t clen = 0;
    int expect_continue = 0;
    while ((line = strtok_r(NULL, "\r\n", &save)) != NULL) {
        if (strncasecmp(line, "Content-Length:", 15) == 0) {
            const char *v = line + 15;
            while (*v == ' ' || *v == '\t') v++;
            char *end = NULL;
            errno = 0;
            unsigned long long n = strtoull(v, &end, 10);
            if (end == v || errno == ERANGE || n > (unsigned long long)MAX_BODY) {
                resp_error(r, 413, "请求体过大");
                free(hdr); bfree(&raw); *close_now = 1; return 0;
            }
            clen = (size_t)n;
        } else if (strncasecmp(line, "Expect:", 7) == 0) {
            if (strcasestr(line + 7, "100-continue")) expect_continue = 1;
        }
    }
    free(hdr);

    if (expect_continue && clen > 0) {
        const char *cont = "HTTP/1.1 100 Continue\r\n\r\n";
        send_all(r->fd, cont, strlen(cont));
    }

    size_t body_off = hdr_end + 4;
    size_t have = raw.len - body_off;
    if (clen == 0) {
        r->body = (char *)xmalloc(1);
        r->body[0] = '\0';
        r->body_len = 0;
        bfree(&raw);
        return 0;
    }
    r->body = (char *)xmalloc(clen + 1);
    size_t copied = have < clen ? have : clen;
    if (copied) memcpy(r->body, raw.p + body_off, copied);
    bfree(&raw);
    while (copied < clen) {
        ssize_t n = recv(r->fd, r->body + copied, clen - copied, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            free(r->body); r->body = NULL;
            return -1;
        }
        if (n == 0) { free(r->body); r->body = NULL; return -1; }
        copied += (size_t)n;
    }
    r->body[clen] = '\0';
    r->body_len = clen;
    return 0;
}

/* 解析 JSON 请求体；失败时已发送响应并返回 NULL。 */
static JVal *read_body_json(Req *r, int *replied)
{
    *replied = 0;
    if (r->body_len == 0 || r->body_len > MAX_BODY) {
        resp_error(r, 400, "请求体为空或过大");
        *replied = 1;
        return NULL;
    }
    JVal *j = json_parse(r->body, r->body_len);
    if (!j) {
        resp_error(r, 400, "请求体不是合法 JSON");
        *replied = 1;
        return NULL;
    }
    if (j->type != J_OBJ) {
        jfree(j);
        resp_error(r, 400, "请求体必须是 JSON 对象");
        *replied = 1;
        return NULL;
    }
    return j;
}

/* ============================================================
 * 执行 ./aic_seed（SSE 流式）
 * ============================================================ */
static int sse_event(int fd, const char *event, const char *json, size_t jlen)
{
    Buf b;
    binit(&b);
    baddf(&b, "event: %s\ndata: ", event);
    baddn(&b, json, jlen);
    badds(&b, "\n\n");
    int rc = send_all(fd, b.p, b.len);
    bfree(&b);
    return rc;
}

static int sse_line(int fd, const char *text, size_t len)
{
    Buf j;
    binit(&j);
    badds(&j, "{\"text\":");
    bjson(&j, text, len);
    baddc(&j, '}');
    int rc = sse_event(fd, "line", j.p, j.len);
    bfree(&j);
    return rc;
}

static void kill_current_child(void)
{
    pthread_mutex_lock(&g_state_lock);
    pid_t pid = g_exec_pid;
    pthread_mutex_unlock(&g_state_lock);
    if (pid > 0) kill(-pid, SIGTERM);
}

static void on_term_signal(int sig)
{
    (void)sig;
    pid_t pid = (pid_t)g_child_pid;
    if (pid > 0) kill(-pid, SIGTERM);
    _exit(0);
}

static int send_sse_start(Req *r, char **argv, int argc)
{
    char date[64];
    http_date(date, sizeof(date));
    char hdr[1024];
    snprintf(hdr, sizeof(hdr),
             "HTTP/1.1 200 OK\r\n"
             "Server: %s\r\n"
             "Date: %s\r\n"
             "Content-Type: text/event-stream; charset=utf-8\r\n"
             "Cache-Control: no-cache\r\n"
             "X-Accel-Buffering: no\r\n"
             "Access-Control-Allow-Origin: *\r\n"
             "Access-Control-Allow-Headers: Content-Type\r\n"
             "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
             "Connection: close\r\n\r\n",
             SERVER_NAME, date);
    r->status = 200;
    if (send_all(r->fd, hdr, strlen(hdr)) != 0) return -1;

    Buf j;
    binit(&j);
    badds(&j, "{\"cmd\":");
    bjson_c(&j, argv[1]);
    badds(&j, ",\"argv\":[");
    for (int i = 2; i < argc; i++) {
        if (i > 2) baddc(&j, ',');
        bjson_c(&j, argv[i]);
    }
    badds(&j, "]}");
    int rc = sse_event(r->fd, "start", j.p, j.len);
    bfree(&j);
    return rc;
}

static void handle_run(Req *r)
{
    int replied = 0;
    JVal *body = read_body_json(r, &replied);
    if (!body) return;

    char **argv = NULL;
    int argc = 0;
    char *err = NULL;
    if (!validate_request(body, &argv, &argc, &err)) {
        jfree(body);
        resp_error(r, 400, err ? err : "参数不合法");
        free(err);
        return;
    }
    jfree(body);

    if (!is_regular_file(PATH_AIC)) {
        for (int i = 0; i < argc; i++) free(argv[i]);
        free(argv);
        resp_error(r, 503, "找不到 ./aic_seed，请先运行 sh build.sh");
        return;
    }

    if (pthread_mutex_trylock(&g_exec_lock) != 0) {
        for (int i = 0; i < argc; i++) free(argv[i]);
        free(argv);
        resp_error(r, 409, "已有命令正在执行，请等待或取消");
        return;
    }

    int pfd[2] = {-1, -1};
    pid_t pid = -1;
    if (pipe2(pfd, O_CLOEXEC) != 0) {
        resp_error(r, 500, strerror(errno));
        goto done;
    }
    if (send_sse_start(r, argv, argc) != 0) {
        close(pfd[0]); close(pfd[1]);
        goto done;
    }

    pid = fork();
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        char msg[256];
        snprintf(msg, sizeof(msg), "fork 失败：%s", strerror(errno));
        Buf j; binit(&j);
        badds(&j, "{\"message\":");
        bjson_c(&j, msg);
        baddc(&j, '}');
        sse_event(r->fd, "error", j.p, j.len);
        bfree(&j);
        goto done;
    }
    if (pid == 0) {
        close(pfd[0]);
        setsid();
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        if (pfd[1] > STDERR_FILENO) close(pfd[1]);
        if (chdir(PATH_REPO) != 0) {
            dprintf(STDERR_FILENO, "chdir %s failed: %s\n", PATH_REPO, strerror(errno));
            _exit(127);
        }
        execv(argv[0], argv);
        dprintf(STDERR_FILENO, "exec %s failed: %s\n", argv[0], strerror(errno));
        _exit(127);
    }

    close(pfd[1]);
    pthread_mutex_lock(&g_state_lock);
    g_exec_pid = pid;
    pthread_mutex_unlock(&g_state_lock);
    g_child_pid = pid;

    int broken = 0;
    Buf line;
    binit(&line);
    char rbuf[4096];
    for (;;) {
        ssize_t n = read(pfd[0], rbuf, sizeof(rbuf));
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (n == 0) break;
        if (broken) continue;
        for (ssize_t i = 0; i < n; i++) {
            char c = rbuf[i];
            if (c == '\n') {
                size_t l = line.len;
                if (l > 0 && line.p[l - 1] == '\r') l--;
                if (sse_line(r->fd, line.p ? line.p : "", l) != 0) {
                    broken = 1;
                    kill(-pid, SIGTERM);
                }
                line.len = 0;
                if (line.p) line.p[0] = '\0';
            } else {
                baddc(&line, c);
            }
        }
    }
    if (!broken && line.len > 0) {
        size_t l = line.len;
        if (l > 0 && line.p[l - 1] == '\r') l--;
        sse_line(r->fd, line.p, l);
    }
    bfree(&line);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    int code = WIFEXITED(status) ? WEXITSTATUS(status)
             : (WIFSIGNALED(status) ? -WTERMSIG(status) : -1);

    pthread_mutex_lock(&g_state_lock);
    if (g_exec_pid == pid) g_exec_pid = 0;
    pthread_mutex_unlock(&g_state_lock);
    g_child_pid = 0;

    if (!broken) {
        Buf j;
        binit(&j);
        baddf(&j, "{\"code\":%d,\"cmd\":", code);
        bjson_c(&j, argv[1]);
        baddc(&j, '}');
        sse_event(r->fd, "done", j.p, j.len);
        bfree(&j);
    }
    close(pfd[0]);

done:
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    pthread_mutex_unlock(&g_exec_lock);
}

/* ============================================================
 * 调用 shell/windowctl（捕获输出，5 秒超时）
 * 返回 0 成功（exit code 0），1 非零退出，2 超时/启动失败
 * ============================================================ */
static int run_capture(char *const argv[], Buf *out, int *exit_code)
{
    int pfd[2] = {-1, -1};
    if (pipe2(pfd, O_CLOEXEC) != 0) return 2;
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return 2; }
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        if (pfd[1] > STDERR_FILENO) close(pfd[1]);
        execv(argv[0], argv);
        dprintf(STDERR_FILENO, "execv %s failed: %s\n", argv[0], strerror(errno));
        _exit(127);
    }
    close(pfd[1]);
    int flags = fcntl(pfd[0], F_GETFL, 0);
    if (flags >= 0) fcntl(pfd[0], F_SETFL, flags | O_NONBLOCK);

    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    const int timeout_ms = 5000;
    int status = 0, done = 0, timedout = 0;
    char tmp[4096];

    for (;;) {
        ssize_t n;
        while ((n = read(pfd[0], tmp, sizeof(tmp))) > 0)
            baddn(out, tmp, (size_t)n);
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) { done = 1; break; }
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        int elapsed = (int)((now.tv_sec - t0.tv_sec) * 1000 +
                            (now.tv_nsec - t0.tv_nsec) / 1000000);
        if (elapsed >= timeout_ms) { timedout = 1; break; }
        int remain = timeout_ms - elapsed;
        if (remain > 40) remain = 40;
        struct pollfd pf;
        pf.fd = pfd[0];
        pf.events = POLLIN | POLLHUP;
        pf.revents = 0;
        poll(&pf, 1, remain);
    }
    if (!done) {
        kill(pid, SIGKILL);
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    }
    ssize_t n;
    while ((n = read(pfd[0], tmp, sizeof(tmp))) > 0) baddn(out, tmp, (size_t)n);
    close(pfd[0]);
    if (timedout) return 2;
    *exit_code = WIFEXITED(status) ? WEXITSTATUS(status)
               : (WIFSIGNALED(status) ? -WTERMSIG(status) : -1);
    return *exit_code == 0 ? 0 : 1;
}

static void rtrim_inplace(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
}

static void windowctl_reply(Req *r, char *const argv[])
{
    if (!is_regular_file(PATH_WINDOWCTL)) {
        resp_error(r, 503, "窗口助手未编译，请先执行 start.sh");
        return;
    }
    Buf out;
    binit(&out);
    int code = 0;
    int rc = run_capture(argv, &out, &code);
    char *text = out.p ? out.p : xstrdup("");
    if (out.p) rtrim_inplace(text);
    if (rc == 2) {
        resp_error(r, 504, "窗口助手超时");
    } else if (rc == 1) {
        resp_error(r, 500, *text ? text : "窗口助手执行失败");
    } else {
        Buf j;
        binit(&j);
        badds(&j, "{\"ok\":true,\"output\":");
        bjson_c(&j, text);
        baddc(&j, '}');
        resp_json(r, 200, j.p, j.len);
        bfree(&j);
    }
    bfree(&out);
}

/* ============================================================
 * 路由
 * ============================================================ */
static void handle_get(Req *r, const char *path)
{
    if (strcmp(path, "/api/health") == 0) {
        int ok = is_regular_file(PATH_AIC) && access(PATH_AIC, X_OK) == 0;
        Buf b;
        binit(&b);
        badds(&b, "{\"ok\":true,\"service\":\"causalnode-webui-c\",\"mode\":\"cli\",\"aic_seed\":");
        badds(&b, ok ? "true" : "false");
        badds(&b, ",\"repo\":");
        bjson_c(&b, PATH_REPO);
        baddf(&b, ",\"rules\":%d,", count_rules());
        badds(&b, "\"endpoints\":[\"/api/health\",\"/api/rules\",\"/api/run\",\"/api/cancel\",\"/api/window/*\"]}");
        resp_json(r, 200, b.p, b.len);
        bfree(&b);
        return;
    }
    if (strcmp(path, "/api/rules") == 0) {
        Buf b;
        binit(&b);
        build_rules_json(&b, NULL);
        resp_json(r, 200, b.p, b.len);
        bfree(&b);
        return;
    }
    if (strcmp(path, "/api/commands") == 0) {
        Buf b;
        binit(&b);
        badds(&b, "{\"commands\":[");
        for (size_t i = 0; i < NCOMMANDS; i++) {
            if (i) baddc(&b, ',');
            badds(&b, "{\"id\":");
            bjson_c(&b, COMMANDS[i].id);
            badds(&b, ",\"hint\":");
            bjson_c(&b, COMMANDS[i].hint);
            badds(&b, ",\"kind\":");
            bjson_c(&b, COMMANDS[i].kind);
            baddc(&b, '}');
        }
        badds(&b, "]}");
        resp_json(r, 200, b.p, b.len);
        bfree(&b);
        return;
    }
    if (strcmp(path, "/api/window/state") == 0) {
        if (!r->is_loopback) { resp_error(r, 403, "仅本机可调用窗口控制接口"); return; }
        char *argv[] = {PATH_WINDOWCTL, (char *)"state", (char *)WINDOW_TITLE, NULL};
        windowctl_reply(r, argv);
        return;
    }
    Buf b;
    binit(&b);
    badds(&b, "{\"error\":\"接口不存在\",\"path\":");
    bjson_c(&b, path);
    baddc(&b, '}');
    resp_json(r, 404, b.p, b.len);
    bfree(&b);
}

static void handle_window_post(Req *r, const char *action, int is_move, int is_resize)
{
    if (!r->is_loopback) {
        resp_error(r, 403, "仅本机可调用窗口控制接口");
        return;
    }
    int replied = 0;
    JVal *body = read_body_json(r, &replied);
    if (!body) {
        (void)replied;
        return;
    }
    char xbuf[32], ybuf[32], dbuf[32];
    if (is_move) {
        long x, y;
        if (!jval_long(jget(body, "x"), &x) || !jval_long(jget(body, "y"), &y)) {
            jfree(body);
            resp_error(r, 400, "需要 x/y 整数");
            return;
        }
        snprintf(xbuf, sizeof(xbuf), "%ld", x);
        snprintf(ybuf, sizeof(ybuf), "%ld", y);
        jfree(body);
        char *argv[] = {PATH_WINDOWCTL, (char *)"move", (char *)WINDOW_TITLE,
                        xbuf, ybuf, NULL};
        windowctl_reply(r, argv);
    } else if (is_resize) {
        long dir, x, y;
        if (!jval_long(jget(body, "direction"), &dir) ||
            !jval_long(jget(body, "x"), &x) || !jval_long(jget(body, "y"), &y)) {
            jfree(body);
            resp_error(r, 400, "需要 direction/x/y 整数");
            return;
        }
        snprintf(dbuf, sizeof(dbuf), "%ld", dir);
        snprintf(xbuf, sizeof(xbuf), "%ld", x);
        snprintf(ybuf, sizeof(ybuf), "%ld", y);
        jfree(body);
        char *argv[] = {PATH_WINDOWCTL, (char *)"resize", (char *)WINDOW_TITLE,
                        dbuf, xbuf, ybuf, NULL};
        windowctl_reply(r, argv);
    } else {
        jfree(body);
        char *argv[] = {PATH_WINDOWCTL, (char *)action, (char *)WINDOW_TITLE, NULL};
        windowctl_reply(r, argv);
    }
}

static void handle_post(Req *r, const char *path)
{
    if (strcmp(path, "/api/cancel") == 0) {
        kill_current_child();
        const char *msg = "{\"ok\":true,\"message\":\"已请求终止当前命令\"}";
        resp_json(r, 200, msg, strlen(msg));
        return;
    }
    if (strncmp(path, "/api/window/", 12) == 0) {
        const char *action = path + 12;
        if (strcmp(action, "move") == 0) {
            handle_window_post(r, action, 1, 0);
        } else if (strcmp(action, "resize") == 0) {
            handle_window_post(r, action, 0, 1);
        } else if (strcmp(action, "minimize") == 0 || strcmp(action, "maximize") == 0 ||
                   strcmp(action, "close") == 0) {
            handle_window_post(r, action, 0, 0);
        } else {
            Buf b; binit(&b);
            badds(&b, "{\"error\":\"接口不存在\",\"path\":");
            bjson_c(&b, path);
            baddc(&b, '}');
            resp_json(r, 404, b.p, b.len);
            bfree(&b);
        }
        return;
    }
    if (strcmp(path, "/api/run") == 0) {
        handle_run(r);
        return;
    }
    Buf b;
    binit(&b);
    badds(&b, "{\"error\":\"接口不存在\",\"path\":");
    bjson_c(&b, path);
    baddc(&b, '}');
    resp_json(r, 404, b.p, b.len);
    bfree(&b);
}

static void dispatch(Req *r)
{
    if (strcmp(r->method, "OPTIONS") == 0) {
        r->status = 204;
        send_headers(r->fd, 204, NULL, 0, 1, 0, 1);
        return;
    }
    char path[4096];
    size_t plen = strcspn(r->target, "?");
    if (plen >= sizeof(path)) plen = sizeof(path) - 1;
    memcpy(path, r->target, plen);
    path[plen] = '\0';

    if (strcmp(r->method, "GET") == 0) handle_get(r, path);
    else if (strcmp(r->method, "POST") == 0) handle_post(r, path);
    else resp_error(r, 405, "不支持的请求方法");
}

/* ============================================================
 * 服务主循环
 * ============================================================ */
static void *worker(void *arg)
{
    ConnArg *a = (ConnArg *)arg;
    Req r;
    memset(&r, 0, sizeof(r));
    r.fd = a->fd;
    r.is_loopback = a->is_loopback;
    snprintf(r.peer, sizeof(r.peer), "%s", a->peer);

    int close_now = 0;
    if (read_request(&r, &close_now) == 0) {
        if (!close_now) dispatch(&r);
        const char *tag = r.status ? "" : "?";
        fprintf(stderr, "[webui] %s - \"%s %s\" %d%s\n",
                r.peer, r.method[0] ? r.method : "-",
                r.target[0] ? r.target : "-", r.status, tag);
        fflush(stderr);
        free(r.body);
    }
    close(a->fd);
    free(a);
    return NULL;
}

static void init_paths(const char *argv0)
{
    char exe[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        exe[n] = '\0';
    } else {
        if (!realpath(argv0, exe)) {
            fprintf(stderr, "[错误] 无法确定可执行文件路径\n");
            exit(1);
        }
    }
    char backend_dir[PATH_MAX];
    char *slash = strrchr(exe, '/');
    if (!slash) { fprintf(stderr, "[错误] 无法解析路径\n"); exit(1); }
    *slash = '\0';
    snprintf(backend_dir, sizeof(backend_dir), "%s", exe); /* .../webui/backend */
    slash = strrchr(exe, '/');
    if (!slash) { fprintf(stderr, "[错误] 无法解析路径\n"); exit(1); }
    *slash = '\0';
    snprintf(PATH_APP, sizeof(PATH_APP), "%s", exe);       /* .../webui */
    slash = strrchr(exe, '/');
    if (!slash) { fprintf(stderr, "[错误] 无法解析路径\n"); exit(1); }
    *slash = '\0';
    snprintf(PATH_REPO, sizeof(PATH_REPO), "%s", exe);     /* 仓库根目录 */
    (void)backend_dir;

    snprintf(PATH_AIC, sizeof(PATH_AIC), "%s/aic_seed", PATH_REPO);
    snprintf(PATH_RULES, sizeof(PATH_RULES), "%s/cold_repo/rules", PATH_REPO);
    snprintf(PATH_WINDOWCTL, sizeof(PATH_WINDOWCTL), "%s/shell/windowctl", PATH_APP);
}

int main(int argc, char **argv)
{
    (void)argc;
    init_paths(argv[0]);

    const char *eh = getenv("API_HOST");
    if (eh && *eh) snprintf(API_HOST, sizeof(API_HOST), "%s", eh);
    const char *ep = getenv("API_PORT");
    if (ep && *ep) API_PORT = atoi(ep);

    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_term_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    printf("CausalNode WebUI · 规则推演控制台后端 (C)\n");
    printf("  仓库     : %s\n", PATH_REPO);
    printf("  内核     : %s\n", PATH_AIC);
    printf("  监听     : http://%s:%d\n", API_HOST, API_PORT);
    printf("  接口     : /api/run（真实调用 ./aic_seed，无演示模板）\n");
    if (!is_regular_file(PATH_AIC))
        fprintf(stderr, "  [警告] 未找到 ./aic_seed，请先运行 sh build.sh\n");
    fflush(stdout);

    char portstr[16];
    snprintf(portstr, sizeof(portstr), "%d", API_PORT);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    int gai = getaddrinfo(API_HOST, portstr, &hints, &res);
    if (gai != 0) {
        fprintf(stderr, "[错误] 无法解析监听地址 %s:%s — %s\n", API_HOST, portstr, gai_strerror(gai));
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
        fprintf(stderr, "[错误] 无法监听 %s:%d — %s\n", API_HOST, API_PORT, strerror(errno));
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
        ConnArg *a = (ConnArg *)xmalloc(sizeof(*a));
        memset(a, 0, sizeof(*a));
        a->fd = cfd;
        a->addr = ss;
        a->alen = slen;
        if (ss.ss_family == AF_INET) {
            struct sockaddr_in *s4 = (struct sockaddr_in *)&ss;
            inet_ntop(AF_INET, &s4->sin_addr, a->peer, sizeof(a->peer));
            a->is_loopback = (ntohl(s4->sin_addr.s_addr) == INADDR_LOOPBACK);
        } else if (ss.ss_family == AF_INET6) {
            struct sockaddr_in6 *s6 = (struct sockaddr_in6 *)&ss;
            inet_ntop(AF_INET6, &s6->sin6_addr, a->peer, sizeof(a->peer));
            a->is_loopback = IN6_IS_ADDR_LOOPBACK(&s6->sin6_addr) ? 1 : 0;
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
