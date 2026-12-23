/*
 * CausalNode WebUI · X11 窗口控制助手
 * Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
 * SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
 * Additional terms and conditions apply; see LICENSE-ADDENDUM.
 * ------------------------------------------------------------
 * 只依赖 libX11 / libXext（系统自带），不依赖 electron / chromium。
 * 作用：
 *   1. 用 Motif WM hints 去掉窗口管理器的系统边框和标题栏；
 *   2. 用 X Shape 扩展给顶层窗口设置真正的圆角形状（不是网页里的矩形裁剪）；
 *   3. 把网页自绘标题栏上的拖动 / 缩放 / 最小化 / 最大化 / 关闭，
 *      通过 EWMH 消息交给窗口管理器处理，行为和 QQ 等原生窗口一致。
 *
 * 编译：gcc -O2 -o windowctl windowctl.c -lX11 -lXext
 */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/shape.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <math.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/types.h>

static Display *dpy = NULL;
static Window root = 0;

/* 窗口被关闭/销毁时（例如 watch 进程中目标窗口消失）忽略 X 异步错误，
   避免默认错误处理器把守护进程直接杀掉并在日志里刷 BadDrawable。 */
static int ignore_x_error(Display *d, XErrorEvent *e)
{
    (void)d;
    (void)e;
    return 0;
}

static void xconnect(void)
{
    if (dpy) return;
    dpy = XOpenDisplay(NULL);
    if (!dpy) {
        fprintf(stderr, "windowctl: cannot open display\n");
        exit(2);
    }
    XSetErrorHandler(ignore_x_error);
    root = DefaultRootWindow(dpy);
}

/* 读取窗口标题：优先 _NET_WM_NAME(UTF8)，再退回 WM_NAME */
static char *window_title(Window w)
{
    Atom net_name = XInternAtom(dpy, "_NET_WM_NAME", False);
    Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);
    Atom type;
    int fmt;
    unsigned long n, after;
    unsigned char *data = NULL;
    char *result = NULL;

    if (XGetWindowProperty(dpy, w, net_name, 0, 256, False, utf8,
                           &type, &fmt, &n, &after, &data) == Success && data) {
        result = strdup((char *)data);
        XFree(data);
        return result;
    }
    if (XFetchName(dpy, w, &result)) return result;
    return NULL;
}

/* 递归按窗口标题查找（Firefox 的标题形如 “CausalNode — Mozilla Firefox”） */
static int find_rec(Window w, const char *needle, Window *out)
{
    Window tree_root, parent, *kids = NULL;
    unsigned int n = 0, i;
    if (!XQueryTree(dpy, w, &tree_root, &parent, &kids, &n)) return 0;
    for (i = 0; i < n; i++) {
        char *name = window_title(kids[i]);
        if (name && strstr(name, needle)) {
            *out = kids[i];
            free(name);
            XFree(kids);
            return 1;
        }
        if (name) free(name);
        if (find_rec(kids[i], needle, out)) {
            XFree(kids);
            return 1;
        }
    }
    if (kids) XFree(kids);
    return 0;
}

static Window find_window(const char *needle)
{
    Window w = 0;
    xconnect();
    if (!find_rec(root, needle, &w)) {
        fprintf(stderr, "windowctl: window not found: %s\n", needle);
        exit(3);
    }
    return w;
}

/* 去掉窗口管理器画的边框与标题栏 */
static void undecorate(Window w)
{
    Atom prop = XInternAtom(dpy, "_MOTIF_WM_HINTS", False);
    long hints[5];
    hints[0] = (1L << 1); /* flags: decorations 字段有效 */
    hints[1] = 0;         /* functions */
    hints[2] = 0;         /* decorations = 0，全部去掉 */
    hints[3] = 0;         /* input mode */
    hints[4] = 0;         /* status */
    XChangeProperty(dpy, w, prop, prop, 32, PropModeReplace,
                    (unsigned char *)hints, 5);
    XFlush(dpy);
}

/* 对单个 X window 应用圆角遮罩 */
static void shape_one(Window w, int radius)
{
    Window rr;
    int x, y;
    unsigned int ww, hh, bb, depth;
    Pixmap pm;
    GC gc;

    if (!XGetGeometry(dpy, w, &rr, &x, &y, &ww, &hh, &bb, &depth)) return;
    if (ww < 8 || hh < 8) return;
    if (radius < 0) radius = 0;
    if ((unsigned int)radius * 2 > ww) radius = (int)(ww / 2);
    if ((unsigned int)radius * 2 > hh) radius = (int)(hh / 2);

    pm = XCreatePixmap(dpy, root, ww, hh, 1);
    gc = XCreateGC(dpy, pm, 0, NULL);

    XSetForeground(dpy, gc, 0);
    XFillRectangle(dpy, pm, gc, 0, 0, ww, hh);
    XSetForeground(dpy, gc, 1);
    if (radius > 0) {
        unsigned int y;
        /* 逐行填充矩形构造圆角：1-bit pixmap 上 XFillArc 的填充语义不可靠，
           按圆方程逐行算内缩量只用到 XFillRectangle，边界稳定可复现。 */
        XFillRectangle(dpy, pm, gc, 0, radius, ww, hh - 2 * radius);
        for (y = 0; y < (unsigned int)radius; y++) {
            double dy = (double)(radius - y);
            int inset = (int)(radius - sqrt((double)radius * radius - dy * dy));
            XFillRectangle(dpy, pm, gc, inset, y, ww - 2 * inset, 1);
            XFillRectangle(dpy, pm, gc, inset, hh - 1 - y, ww - 2 * inset, 1);
        }
    } else {
        XFillRectangle(dpy, pm, gc, 0, 0, ww, hh);
    }

    XShapeCombineMask(dpy, w, ShapeBounding, 0, 0, pm, ShapeSet);
    XFreeGC(dpy, gc);
    XFreePixmap(dpy, pm);
}

/* Xfwm4 会把 Firefox 客户窗口包进 frame 窗口（有时不止一层）；真正画边框的是
   这些父窗口。客户窗口与全部父窗口都要设置同一圆角遮罩，四角才会真实透出桌面。 */
static void apply_shape(Window w, int radius)
{
    shape_one(w, radius);
    Window cur = w;
    for (int depth = 0; depth < 4; depth++) {
        Window rr, parent, *kids = NULL;
        unsigned int n = 0;
        if (!XQueryTree(dpy, cur, &rr, &parent, &kids, &n)) break;
        if (kids) XFree(kids);
        if (!parent || parent == root || parent == rr) break;
        shape_one(parent, radius);
        cur = parent;
    }
    XFlush(dpy);
}

/* 说明：不依赖窗口管理器响应 _NET_WM_MOVERESIZE。网页在 mousedown 里发请求时，
   Firefox 自己已经持有该按键的隐式指针抓取，Xfwm4 再去 XGrabPointer 会失败而
   放弃移动。这里改由子进程用 XQueryPointer 轮询指针位置与左键状态（不抓取、
   不干扰页面），直接把新的位置/尺寸写到窗口上；父进程立刻返回，不阻塞 HTTP。 */
static void gesture_begin(Window w, int mode, int dir, int start_x, int start_y)
{
    pid_t pid = fork();
    if (pid != 0) return; /* 父进程（或 fork 失败）都直接结束 */

    setsid();
    /* 脱离后端的输出管道，避免后端读取端一直被占用 */
    int devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) {
        dup2(devnull, STDIN_FILENO);
        dup2(devnull, STDOUT_FILENO);
        dup2(devnull, STDERR_FILENO);
        if (devnull > STDERR_FILENO) close(devnull);
    }

    Window child = 0;
    int wx = 0, wy = 0;
    if (!XTranslateCoordinates(dpy, w, root, 0, 0, &wx, &wy, &child))
        _exit(1);

    unsigned int iw = 0, ih = 0, bb = 0, depth = 0;
    {
        int gx = 0, gy = 0;
        Window gr = 0;
        if (!XGetGeometry(dpy, w, &gr, &gx, &gy, &iw, &ih, &bb, &depth))
            _exit(1);
    }

    const int MIN_W = 520, MIN_H = 360;
    int last_x = -999999, last_y = -999999;
    int last_w = -1, last_h = -1;
    int idle = 0;
    for (int tick = 0; tick < 18000; tick++) { /* 最长约 2.5 分钟，防遗留进程 */
        Window qroot = 0, qchild = 0;
        int rx = 0, ry = 0, qx = 0, qy = 0;
        unsigned int mask = 0;
        if (!XQueryPointer(dpy, root, &qroot, &qchild, &rx, &ry, &qx, &qy, &mask))
            break;
        if ((mask & Button1Mask) == 0) {
            /* 按键可能在请求到达前就已松开；短暂容忍后结束 */
            if (++idle >= 4) break;
            usleep(8000);
            continue;
        }
        idle = 0;

        int dx = rx - start_x;
        int dy = ry - start_y;

        if (mode == 0) { /* move */
            int nx = wx + dx, ny = wy + dy;
            if (nx != last_x || ny != last_y) {
                XMoveWindow(dpy, w, nx, ny);
                XFlush(dpy);
                last_x = nx;
                last_y = ny;
            }
        } else { /* resize：0 左上 1 上 2 右上 3 右 4 右下 5 下 6 左下 7 左 */
            int nx = wx, ny = wy;
            int nw = (int)iw, nh = (int)ih;
            if (dir == 0 || dir == 6 || dir == 7) { nx = wx + dx; nw = (int)iw - dx; }
            if (dir == 2 || dir == 3 || dir == 4) { nw = (int)iw + dx; }
            if (dir == 0 || dir == 1 || dir == 2) { ny = wy + dy; nh = (int)ih - dy; }
            if (dir == 4 || dir == 5 || dir == 6) { nh = (int)ih + dy; }
            if (nw < MIN_W) {
                if (dir == 0 || dir == 6 || dir == 7) nx = wx + (int)iw - MIN_W;
                nw = MIN_W;
            }
            if (nh < MIN_H) {
                if (dir == 0 || dir == 1 || dir == 2) ny = wy + (int)ih - MIN_H;
                nh = MIN_H;
            }
            if (nx != last_x || ny != last_y || nw != last_w || nh != last_h) {
                XMoveResizeWindow(dpy, w, nx, ny, (unsigned int)nw, (unsigned int)nh);
                XFlush(dpy);
                last_x = nx;
                last_y = ny;
                last_w = nw;
                last_h = nh;
            }
        }
        usleep(8000); /* 约 8ms 轮询一次，拖动/缩放跟手 */
    }
    XCloseDisplay(dpy);
    _exit(0);
}

static void toggle_maximize(Window w)
{
    Atom state = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom hz = XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
    Atom vt = XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False);
    XClientMessageEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = ClientMessage;
    ev.window = w;
    ev.message_type = state;
    ev.format = 32;
    ev.data.l[0] = 2;         /* 2 = toggle */
    ev.data.l[1] = (long)hz;
    ev.data.l[2] = (long)vt;
    ev.data.l[3] = 1;
    XSendEvent(dpy, root, False,
               SubstructureRedirectMask | SubstructureNotifyMask, (XEvent *)&ev);
    XFlush(dpy);
}

static int is_maximized(Window w)
{
    Atom state = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom hz = XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
    Atom vt = XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False);
    Atom type;
    int fmt;
    unsigned long n, after, i;
    unsigned char *data = NULL;
    int result = 0;

    if (XGetWindowProperty(dpy, w, state, 0, 64, False, AnyPropertyType,
                           &type, &fmt, &n, &after, &data) != Success || !data)
        return 0;
    for (i = 0; i < n; i++) {
        Atom a = (Atom)((long *)data)[i];
        if (a == hz || a == vt) { result = 1; break; }
    }
    XFree(data);
    return result;
}

static void send_close(Window w)
{
    Atom proto = XInternAtom(dpy, "WM_PROTOCOLS", False);
    Atom del = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XClientMessageEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = ClientMessage;
    ev.window = w;
    ev.message_type = proto;
    ev.format = 32;
    ev.data.l[0] = (long)del;
    ev.data.l[1] = CurrentTime;
    XSendEvent(dpy, w, False, NoEventMask, (XEvent *)&ev);
    XFlush(dpy);
}

static void usage(void)
{
    fprintf(stderr,
        "usage: windowctl <command> <title-substring> [args]\n"
        "  init      <title> <radius>              去边框并应用圆角\n"
        "  watch     <title> <radius>              持续监听尺寸变化并重绘圆角\n"
        "  move      <title> <root-x> <root-y>     开始拖动窗口（按住左键移动，松开结束）\n"
        "  resize    <title> <dir> <root-x> <root-y>  开始缩放（0=左上 1=上 2=右上 3=右 4=右下 5=下 6=左下 7=左）\n"
        "  minimize  <title>\n"
        "  maximize  <title>                        切换最大化\n"
        "  close     <title>                        优雅关闭\n"
        "  state     <title>                        输出 maximized:0|1\n");
}

int main(int argc, char **argv)
{
    if (argc < 3) { usage(); return 1; }
    const char *cmd = argv[1];
    const char *title = argv[2];
    Window w;
    int radius = 20;

    xconnect();
    w = find_window(title);

    if (strcmp(cmd, "init") == 0 || strcmp(cmd, "watch") == 0) {
        if (argc >= 4) radius = atoi(argv[3]);
        undecorate(w);
        /* Xfwm4 异步处理 Motif hint：去掉装饰后可能重置 frame 形状，
           所以连续补几次圆角遮罩，覆盖 WM 处理窗口重配置的时序。 */
        for (int i = 0; i < 4; i++) {
            apply_shape(w, radius);
            usleep(80000);
        }
        if (strcmp(cmd, "watch") == 0) {
            /* Xfwm4 在重新配置窗口时会重置 frame 的 shape，事件监听容易漏掉；
               轮询尺寸/父窗口变化，并定期重刷四角圆角遮罩，防止缩放后变回方角。 */
            int last_w = -1, last_h = -1;
            Window last_parent = 0;
            unsigned int tick = 0;
            for (;;) {
                Window rr, parent = 0, *kids = NULL;
                int gx, gy;
                unsigned int ww, hh, bb, depth, nk = 0;
                if (!XGetGeometry(dpy, w, &rr, &gx, &gy, &ww, &hh, &bb, &depth))
                    break;
                if (XQueryTree(dpy, w, &rr, &parent, &kids, &nk)) {
                    if (kids) XFree(kids);
                }
                int changed = ((int)ww != last_w || (int)hh != last_h ||
                               parent != last_parent);
                if (changed) {
                    undecorate(w);
                    apply_shape(w, radius);
                    last_w = (int)ww;
                    last_h = (int)hh;
                    last_parent = parent;
                } else if ((++tick % 5) == 0) {
                    apply_shape(w, radius);
                }
                usleep(200000);
            }
        }
        return 0;
    }
    if (strcmp(cmd, "move") == 0 && argc >= 5) {
        gesture_begin(w, 0, 8, atoi(argv[3]), atoi(argv[4]));
        return 0;
    }
    if (strcmp(cmd, "resize") == 0 && argc >= 6) {
        /* argv: resize <title> <dir> <root-x> <root-y> */
        gesture_begin(w, 1, atoi(argv[3]), atoi(argv[4]), atoi(argv[5]));
        return 0;
    }
    if (strcmp(cmd, "minimize") == 0) {
        XIconifyWindow(dpy, w, DefaultScreen(dpy));
        XFlush(dpy);
        return 0;
    }
    if (strcmp(cmd, "maximize") == 0) {
        toggle_maximize(w);
        return 0;
    }
    if (strcmp(cmd, "close") == 0) {
        send_close(w);
        return 0;
    }
    if (strcmp(cmd, "state") == 0) {
        printf("maximized:%d\n", is_maximized(w));
        return 0;
    }

    usage();
    return 1;
}
