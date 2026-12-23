#!/usr/bin/env bash
# Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
# SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
# Additional terms and conditions apply; see LICENSE-ADDENDUM.
# ============================================================
# CausalNode WebUI —— 查看运行状态
# ============================================================
set -u
APP_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$APP_DIR" || exit 1

if [ -f config.env ]; then
  # 已存在的环境变量优先，其余取 config.env（与 start.sh 一致，纯 POSIX 写法）
  while IFS='=' read -r _k _v; do
    case "$_k" in ''|\#*) continue ;; esac
    case "$_k" in *[!A-Za-z0-9_]*|[0-9]*) continue ;; esac
    eval "_isset=\${$_k+x}"
    [ -z "$_isset" ] && export "$_k=$_v"
  done < config.env
  unset _k _v _isset
fi
WEB_PORT="${WEB_PORT:-10010}"
API_PORT="${API_PORT:-10011}"

echo "== 后端 API (127.0.0.1:${API_PORT}) =="
if curl -fsS --noproxy '*' -m 2 "http://127.0.0.1:${API_PORT}/api/health" 2>/dev/null; then
  echo ""
else
  echo "未运行（或无法访问 127.0.0.1:${API_PORT}）"
fi

echo ""
echo "== 前端页面 (127.0.0.1:${WEB_PORT}) =="
if curl -fsS --noproxy '*' -m 2 -o /dev/null -w "HTTP %{http_code}，响应 %{size_download} 字节\n" "http://127.0.0.1:${WEB_PORT}/" 2>/dev/null; then
  :
else
  echo "未运行（或无法访问 127.0.0.1:${WEB_PORT}）"
fi

echo ""
echo "== Firefox 外壳 =="
WID=""
if [ -n "${DISPLAY:-}" ] && command -v xdotool >/dev/null 2>&1; then
  WID="$(xdotool search --onlyvisible --name 'CausalNode' 2>/dev/null | head -n 1 || true)"
fi
if [ -f "$APP_DIR/.run/firefox.pid" ] && kill -0 "$(cat "$APP_DIR/.run/firefox.pid" 2>/dev/null)" 2>/dev/null; then
  echo "进程运行中（PID $(cat "$APP_DIR/.run/firefox.pid")）"
elif pgrep -f "firefox.*${APP_DIR}/.runtime/firefox-profile" >/dev/null 2>&1 || [ -n "$WID" ]; then
  echo "进程运行中"
else
  echo "未运行"
fi
if [ -n "${DISPLAY:-}" ] && command -v xdotool >/dev/null 2>&1; then
  if [ -n "$WID" ]; then echo "窗口 ID：$WID"; else echo "未找到可见窗口"; fi
fi
