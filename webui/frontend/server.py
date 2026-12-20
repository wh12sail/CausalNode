#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
CausalNode WebUI —— 前端静态服务器
监听 127.0.0.1:10010，只负责把 frontend/ 目录下的页面交给浏览器。
后端 API 在另一个端口 10011（backend/server.py），两者互不依赖。
"""

import os
import sys
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

WEB_HOST = os.environ.get("WEB_HOST", "127.0.0.1")
WEB_PORT = int(os.environ.get("WEB_PORT", "10010"))
ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "frontend")


class Handler(SimpleHTTPRequestHandler):
    server_version = "CausalNodeWebUI/1.0"

    def end_headers(self):
        self.send_header("Cache-Control", "no-store, max-age=0")
        self.send_header("X-Content-Type-Options", "nosniff")
        super().end_headers()

    def log_message(self, fmt, *args):
        sys.stderr.write("[frontend] %s - %s\n" % (self.address_string(), fmt % args))
        sys.stderr.flush()


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    if not os.path.isdir(ROOT):
        sys.stderr.write("找不到 frontend 目录：%s\n" % ROOT)
        sys.exit(1)
    print("=" * 62)
    print("  CausalNode WebUI · 前端静态服务")
    print("  监听地址 : http://%s:%d" % (WEB_HOST, WEB_PORT))
    print("  页面目录 : %s" % ROOT)
    print("  后端 API : 请另行启动 backend/server.py（默认端口 10011）")
    print("=" * 62)
    sys.stdout.flush()
    handler = partial(Handler, directory=ROOT)
    httpd = Server((WEB_HOST, WEB_PORT), handler)
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\n[frontend] 正在关闭…")
    finally:
        httpd.server_close()


if __name__ == "__main__":
    main()
