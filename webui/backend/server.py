#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
CausalNode WebUI - 本地规则推演控制台后端

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
SPDX-License-Identifier: GPL-3.0-or-later
Version: 0.01.0

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <https://www.gnu.org/licenses/>.

------------------------------------------------------------------
中文说明：本文件是 CausalNode 规则推演内核的一部分，采用 GPLv3 授权。
上述英文声明为具有法律效力的正式文本，本段中文仅为便利阅读，
如与英文原文存在歧义，以英文原文为准。
------------------------------------------------------------------

设计约束（与 README 一致）：
  * 这里不是大模型网关。所有结论都来自本机 ./aic_seed，后端不生成任何文本。
  * 只绑定 127.0.0.1；不提供账号、不提供演示模板、不提供 /api/chat/stream。
  * /api/run 用白名单把网页表单转成 argv，逐行把真实 stdout/stderr 推给前端。
"""

import json
import os
import re
import signal
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

APP_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO_ROOT = os.path.dirname(APP_DIR)
AIC_SEED = os.path.join(REPO_ROOT, "aic_seed")
RULES_DIR = os.path.join(REPO_ROOT, "cold_repo", "rules")
WINDOWCTL = os.path.join(APP_DIR, "shell", "windowctl")
WINDOW_TITLE = "CausalNode"

API_HOST = os.environ.get("API_HOST", "127.0.0.1")
API_PORT = int(os.environ.get("API_PORT", "10011"))

# 同一时刻只跑一条内核命令：aic_seed 会写 data/ 日志与冷记忆，串行才安全。
_exec_lock = threading.Lock()
_state_lock = threading.Lock()
_current = {"proc": None, "cmd": ""}

TRI_RE = re.compile(r"^!?[^|\x00-\x1f]{1,64}\|[^|\x00-\x1f]{1,64}\|[^|\x00-\x1f]{1,64}$")
DIGITS_RE = re.compile(r"^\d{1,4}$")
SAFE_TEXT_RE = re.compile(r"^[^\x00-\x08\x0b\x0c\x0e-\x1f]*$")

# 命令白名单：nargs = (最少, 最多)，kind 决定参数校验方式。
COMMANDS = {
    "say":        {"kind": "triples", "nargs": (1, 32), "hint": "投喂一条或多条事实，触发前向推理"},
    "explain":    {"kind": "triple",  "nargs": (1, 1),  "hint": "解释一条结论的规则依据"},
    "report":     {"kind": "none",    "nargs": (0, 0),  "hint": "报告当前内核掌握的规则与事实"},
    "query":      {"kind": "query",   "nargs": (1, 32), "hint": "回溯查询：X/Y/Z/W 为变量，* 为通配"},
    "audit":      {"kind": "audit",   "nargs": (1, 2),  "hint": "指令级审计：x86-64 汇编 → 规则推演 → 判词"},
    "compress":   {"kind": "text",    "nargs": (1, 1),  "hint": "文言压缩：复杂因果 → 成语槽"},
    "decompress": {"kind": "text",    "nargs": (1, 1),  "hint": "按需解压：成语槽 → 原始因果串"},
    "roundtrip":  {"kind": "text",    "nargs": (1, 1),  "hint": "无损自检：压缩→解压逐字节比对"},
    "crosscheck": {"kind": "none",    "nargs": (0, 0),  "hint": "前向链与回溯路径对拍"},
    "logic":      {"kind": "none",    "nargs": (0, 0),  "hint": "回溯内核 13 条不变量自检"},
    "archive":    {"kind": "archive", "nargs": (0, 1),  "hint": "两层归档：.tar + .xz"},
}


def _check_triple(value):
    return isinstance(value, str) and bool(TRI_RE.match(value))


def _check_text(value):
    return (isinstance(value, str) and len(value.encode("utf-8")) <= 8191
            and bool(SAFE_TEXT_RE.match(value)))


def _under_repo(path):
    """允许仓库内真实存在的文件，不开放任意路径。"""
    if not isinstance(path, str) or not path or "\x00" in path:
        return None
    base = os.path.abspath(REPO_ROOT)
    candidate = os.path.abspath(os.path.join(base, path))
    if candidate != base and not candidate.startswith(base + os.sep):
        return None
    if not os.path.isfile(candidate):
        return None
    return candidate


def validate(cmd, args):
    """把网页提交的 (cmd, args) 校验成安全的 argv。返回 (argv, error)。"""
    spec = COMMANDS.get(cmd)
    if not spec:
        return None, "未知命令：%s" % cmd
    if not isinstance(args, list):
        return None, "args 必须是数组"
    lo, hi = spec["nargs"]
    if not (lo <= len(args) <= hi):
        return None, "%s 需要 %d~%d 个参数，收到 %d 个" % (cmd, lo, hi, len(args))

    kind = spec["kind"]
    if kind == "none":
        argv = [cmd]
    elif kind == "triple":
        if not _check_triple(args[0]):
            return None, "三元组格式应为 主体|谓词|客体（可用 ! 前缀表示判假）"
        argv = [cmd, args[0]]
    elif kind == "triples":
        for item in args:
            if not _check_triple(item):
                return None, "不是合法三元组：%s" % item
        argv = [cmd] + args
    elif kind == "query":
        if not _check_triple(args[0]):
            return None, "查询目标应为三元组，变量写 X/Y/Z/W，通配写 *"
        argv = [cmd, args[0]]
        rest = args[1:]
        if rest and DIGITS_RE.match(rest[0]):
            argv.append(str(int(rest[0])))
            rest = rest[1:]
        for item in rest:
            if not _check_triple(item):
                return None, "查询前提不是合法三元组：%s" % item
            argv.append(item)
    elif kind == "text":
        if not _check_text(args[0]):
            return None, "文本为空、含控制字符或超过 8191 字节"
        argv = [cmd, args[0]]
    elif kind == "audit":
        file_path = _under_repo(args[0])
        if not file_path:
            return None, "汇编文件必须位于仓库内且真实存在（samples/ 或 evidence/）"
        argv = [cmd, file_path]
        if len(args) == 2:
            outdir = os.path.abspath(os.path.join(REPO_ROOT, args[1]))
            if outdir != REPO_ROOT and not outdir.startswith(REPO_ROOT + os.sep):
                return None, "卷宗目录必须位于仓库内"
            argv.append(outdir)
    elif kind == "archive":
        if args and args[0] != "clean":
            return None, "archive 只接受可选参数 clean"
        argv = [cmd] + args
    else:
        return None, "内部错误：未实现的参数类型"

    return argv, None


def read_rules():
    """只读解析 cold_repo/rules/*.rule 的头部元数据，绝不生成规则。"""
    rules = []
    if not os.path.isdir(RULES_DIR):
        return rules
    keys = ("rule_id", "origin", "active", "verified", "refuted",
            "support", "premise", "conclusion", "polarity", "sig")
    for name in sorted(os.listdir(RULES_DIR)):
        if not name.endswith(".rule"):
            continue
        info = {"file": name, "premises": [], "sigs": []}
        try:
            with open(os.path.join(RULES_DIR, name), "r", encoding="utf-8", errors="replace") as fh:
                for line in fh:
                    line = line.strip()
                    if not line.startswith("#"):
                        continue
                    body = line[1:].strip()
                    if ":" not in body:
                        continue
                    key, value = body.split(":", 1)
                    key = key.strip()
                    value = value.strip()
                    if key not in keys:
                        continue
                    if key == "premise":
                        info["premises"].append(value)
                    elif key == "sig":
                        info["sigs"].append(value)
                    else:
                        info[key] = value
        except OSError:
            continue
        rules.append(info)
    return rules


def kill_current():
    with _state_lock:
        proc = _current["proc"]
    if proc is not None and proc.poll() is None:
        try:
            os.killpg(os.getpgid(proc.pid), signal.SIGTERM)
        except (OSError, ProcessLookupError):
            pass


class Handler(BaseHTTPRequestHandler):
    server_version = "CausalNodeConsole/0.1"
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args):
        sys.stderr.write("[webui] %s - %s\n" % (self.address_string(), fmt % args))

    def _cors(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")

    def _send_json(self, obj, status=200):
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self._cors()
        self.end_headers()
        self.wfile.write(body)

    def _read_json(self):
        length = int(self.headers.get("Content-Length", "0") or "0")
        if length <= 0 or length > 1024 * 1024:
            raise ValueError("请求体为空或过大")
        data = self.rfile.read(length)
        obj = json.loads(data.decode("utf-8"))
        if not isinstance(obj, dict):
            raise ValueError("请求体必须是 JSON 对象")
        return obj

    def _sse(self, event, data):
        payload = json.dumps(data, ensure_ascii=False)
        self.wfile.write(("event: %s\ndata: %s\n\n" % (event, payload)).encode("utf-8"))
        self.wfile.flush()

    def _windowctl(self, args):
        peer = self.client_address[0] if self.client_address else ""
        if peer not in ("127.0.0.1", "::1"):
            self._send_json({"error": "仅本机可调用窗口控制接口"}, status=403)
            return
        if not os.path.exists(WINDOWCTL):
            self._send_json({"error": "窗口助手未编译，请先执行 start.sh"}, status=503)
            return
        try:
            proc = subprocess.run([WINDOWCTL] + args + [WINDOW_TITLE],
                                  capture_output=True, text=True, timeout=5)
            text = (proc.stdout or proc.stderr or "").strip()
            if proc.returncode != 0:
                self._send_json({"error": text or "窗口助手执行失败"}, status=500)
                return
            self._send_json({"ok": True, "output": text})
        except subprocess.TimeoutExpired:
            self._send_json({"error": "窗口助手超时"}, status=504)
        except OSError as exc:
            self._send_json({"error": str(exc)}, status=500)

    def do_OPTIONS(self):
        self.send_response(204)
        self._cors()
        self.end_headers()

    def do_GET(self):
        path = self.path.split("?", 1)[0]
        if path == "/api/health":
            self._send_json({
                "ok": True,
                "mode": "cli",
                "aic_seed": os.path.isfile(AIC_SEED) and os.access(AIC_SEED, os.X_OK),
                "repo": REPO_ROOT,
                "rules": len(read_rules()),
                "endpoints": ["/api/health", "/api/rules", "/api/run", "/api/cancel", "/api/window/*"],
            })
            return
        if path == "/api/rules":
            rules = read_rules()
            self._send_json({"count": len(rules), "rules": rules})
            return
        if path == "/api/commands":
            self._send_json({"commands": [
                {"id": k, "hint": v["hint"], "kind": v["kind"]} for k, v in COMMANDS.items()
            ]})
            return
        if path == "/api/window/state":
            self._windowctl(["state"])
            return
        self._send_json({"error": "接口不存在", "path": path}, status=404)

    def do_POST(self):
        path = self.path.split("?", 1)[0]

        if path == "/api/cancel":
            kill_current()
            self._send_json({"ok": True, "message": "已请求终止当前命令"})
            return

        if path in ("/api/window/move", "/api/window/resize",
                    "/api/window/minimize", "/api/window/maximize", "/api/window/close"):
            try:
                body = self._read_json()
            except ValueError as exc:
                self._send_json({"error": str(exc)}, status=400)
                return
            action = path.rsplit("/", 1)[1]
            if action == "move":
                try:
                    args = ["move", str(int(body["x"])), str(int(body["y"]))]
                except (KeyError, TypeError, ValueError):
                    self._send_json({"error": "需要 x/y 整数"}, status=400)
                    return
            elif action == "resize":
                try:
                    args = ["resize", str(int(body["direction"])),
                            str(int(body["x"])), str(int(body["y"]))]
                except (KeyError, TypeError, ValueError):
                    self._send_json({"error": "需要 direction/x/y 整数"}, status=400)
                    return
            else:
                args = [action]
            self._windowctl(args)
            return

        if path != "/api/run":
            self._send_json({"error": "接口不存在", "path": path}, status=404)
            return

        try:
            body = self._read_json()
        except ValueError as exc:
            self._send_json({"error": str(exc)}, status=400)
            return

        cmd = body.get("cmd")
        args = body.get("args", [])
        argv, error = validate(cmd, args)
        if error:
            self._send_json({"error": error}, status=400)
            return
        if not os.path.isfile(AIC_SEED):
            self._send_json({"error": "找不到 ./aic_seed，请先运行 sh build.sh"}, status=503)
            return
        if not _exec_lock.acquire(blocking=False):
            self._send_json({"error": "已有命令正在执行，请等待或取消"}, status=409)
            return

        proc = None
        try:
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream; charset=utf-8")
            self.send_header("Cache-Control", "no-cache")
            self.send_header("Connection", "keep-alive")
            self.send_header("X-Accel-Buffering", "no")
            self._cors()
            self.end_headers()

            self._sse("start", {"cmd": cmd, "argv": argv[1:]})
            proc = subprocess.Popen(
                [AIC_SEED] + argv, cwd=REPO_ROOT,
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                text=True, encoding="utf-8", errors="replace", bufsize=1,
                start_new_session=True,
            )
            with _state_lock:
                _current["proc"] = proc
                _current["cmd"] = cmd

            for line in proc.stdout:
                self._sse("line", {"text": line.rstrip("\r\n")})

            code = proc.wait()
            self._sse("done", {"code": code, "cmd": cmd})
        except (BrokenPipeError, ConnectionResetError):
            kill_current()
        except Exception as exc:  # 必须把异常告诉前端，不静默
            try:
                self._sse("error", {"message": str(exc)})
            except Exception:
                pass
        finally:
            with _state_lock:
                _current["proc"] = None
                _current["cmd"] = ""
            _exec_lock.release()
            try:
                self.close_connection = True
            except Exception:
                pass


def main():
    print("CausalNode WebUI · 规则推演控制台后端")
    print("  仓库     : %s" % REPO_ROOT)
    print("  内核     : %s" % AIC_SEED)
    print("  监听     : http://%s:%d" % (API_HOST, API_PORT))
    print("  接口     : /api/run（真实调用 ./aic_seed，无演示模板）")
    if not os.path.isfile(AIC_SEED):
        print("  [警告] 未找到 ./aic_seed，请先运行 sh build.sh", file=sys.stderr)
    server = ThreadingHTTPServer((API_HOST, API_PORT), Handler)
    server.daemon_threads = True
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        kill_current()
        server.server_close()


if __name__ == "__main__":
    main()
