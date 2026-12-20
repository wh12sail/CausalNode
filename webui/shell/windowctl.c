/*
 * CausalNode WebUI · X11 窗口控制助手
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

static Display *dpy = NULL;
static Window root = 0;

static void xconnect(void)
{
    if (dpy) return;
    dpy = XOpenDisplay(NULL);
    if (!dpy) {
        fprintf(stderr, "windowctl: cannot open display\n");
        exit(2);
    }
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

/* Xfwm4 会把 Firefox 客户窗口包进一个 frame 窗口；真正画边框的是 frame。
   客户窗口与 frame 都要设置形状，圆角才会在桌面上真实透出来。 */
static void apply_shape(Window w, int radius)
{
    Window tree_root, parent;
    Window *kids = NULL;
    unsigned int n = 0;

    shape_one(w, radius);
    if (XQueryTree(dpy, w, &tree_root, &parent, &kids, &n)) {
        if (parent && parent != root && parent != tree_root)
            shape_one(parent, radius);
        if (kids) XFree(kids);
    }
    XFlush(dpy);
}

/* 通知窗口管理器接管拖动/缩放，行为与点击原生标题栏一致 */
static void send_moveresize(Window w, int x, int y, int direction)
{
    XClientMessageEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = ClientMessage;
    ev.window = w;
    ev.message_type = XInternAtom(dpy, "_NET_WM_MOVERESIZE", False);
    ev.format = 32;
    ev.data.l[0] = x;
    ev.data.l[1] = y;
    ev.data.l[2] = direction; /* 0=移动，1..8=八个方向的缩放 */
    ev.data.l[3] = 1;         /* 鼠标左键 */
    ev.data.l[4] = 0;
    XSendEvent(dpy, root, False,
               SubstructureRedirectMask | SubstructureNotifyMask, (XEvent *)&ev);
    XFlush(dpy);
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
        "  move      <title> <root-x> <root-y>     开始拖动窗口\n"
        "  resize    <title> <dir> <root-x> <root-y>  开始缩放（dir 1..8）\n"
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
    int radius = 14;

    xconnect();
    w = find_window(title);

    if (strcmp(cmd, "init") == 0 || strcmp(cmd, "watch") == 0) {
        if (argc >= 4) radius = atoi(argv[3]);
        undecorate(w);
        apply_shape(w, radius);
        if (strcmp(cmd, "watch") == 0) {
            /* Xfwm4 在重新配置窗口时会重置 frame 的 shape，事件监听容易漏掉；
               轮询尺寸变化并重新应用，圆角才不会在缩放后变回方角。 */
            int last_w = -1, last_h = -1;
            for (;;) {
                Window rr;
                int gx, gy;
                unsigned int ww, hh, bb, depth;
                if (!XGetGeometry(dpy, w, &rr, &gx, &gy, &ww, &hh, &bb, &depth))
                    break;
                if ((int)ww != last_w || (int)hh != last_h) {
                    last_w = (int)ww;
                    last_h = (int)hh;
                    undecorate(w);
                    apply_shape(w, radius);
                }
                usleep(200000);
            }
        }
        return 0;
    }
    if (strcmp(cmd, "move") == 0 && argc >= 5) {
        send_moveresize(w, atoi(argv[3]), atoi(argv[4]), 0);
        return 0;
    }
    if (strcmp(cmd, "resize") == 0 && argc >= 6) {
        send_moveresize(w, atoi(argv[4]), atoi(argv[5]), atoi(argv[3]));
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
