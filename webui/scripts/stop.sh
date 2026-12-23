#!/usr/bin/env bash
# Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
# SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
# Additional terms and conditions apply; see LICENSE-ADDENDUM.
# ============================================================
# CausalNode WebUI —— 停止服务
# 用法：
#   sh scripts/stop.sh            # 关闭 Firefox 窗口 + 停止前后端
#   sh scripts/stop.sh --servers  # 只停止前后端，保留窗口
# ============================================================
set -u
APP_DIR="$(cd "$(dirname "$0")/.." && pwd)"
RUNTIME_DIR="$APP_DIR/.run"
PROFILE_DIR="$APP_DIR/.runtime/firefox-profile"
MODE="${1:-all}"

# 端口（已存在的环境变量优先，其次 config.env）
if [ -f "$APP_DIR/config.env" ]; then
  while IFS='=' read -r _k _v; do
    case "$_k" in API_PORT|WEB_PORT) ;; *) continue ;; esac
    eval "_isset=\${$_k+x}"
    [ -z "$_isset" ] && export "$_k=$_v"
  done < "$APP_DIR/config.env"
  unset _k _v _isset
fi
API_PORT="${API_PORT:-10011}"
WEB_PORT="${WEB_PORT:-10010}"

pids_on_port() {
  {
    if command -v ss >/dev/null 2>&1; then
      ss -ltnp 2>/dev/null | awk -v port="$1" 'NR > 1 && $4 ~ ("[:.]" port "$") {print}' |
        grep -o 'pid=[0-9]*' | cut -d= -f2
    fi
    if command -v fuser >/dev/null 2>&1; then
      fuser -n tcp "$1" 2>/dev/null | tr -s ' ' '\n' | grep -E '^[0-9]+$' || true
    fi
  } | sort -u 2>/dev/null || true
}

# 停掉早期版本遗留的 Python 服务（server.py），它们没有 /api/window/* 等新接口
stop_old_python() { # port label
  for _pid in $(pids_on_port "$1"); do
    [ -r "/proc/$_pid/cmdline" ] || continue
    _cmd="$(tr '\0' ' ' < "/proc/$_pid/cmdline" 2>/dev/null || true)"
    _cwd="$(readlink "/proc/$_pid/cwd" 2>/dev/null || true)"
    case "$_cmd" in
      *"$APP_DIR"*server.py*)
        kill "$_pid" 2>/dev/null && echo "[停止] 旧版 ${2}（PID ${_pid}）" ;;
      *server.py*)
        case "$_cwd" in
          "$APP_DIR"|"$APP_DIR/"*)
            kill "$_pid" 2>/dev/null && echo "[停止] 旧版 ${2}（PID ${_pid}）" ;;
        esac ;;
    esac
  done
}

stop_by_pidfile() {
  local name="$1" pidfile="$RUNTIME_DIR/$1.pid"
  if [ -f "$pidfile" ]; then
    local pid
    pid="$(cat "$pidfile" 2>/dev/null || true)"
    if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
      # 后端在收到 SIGTERM 时会一并终止运行中的 aic_seed 子进程
      kill "$pid" 2>/dev/null || true
      sleep 0.2
      kill -9 "$pid" 2>/dev/null || true
    fi
    rm -f "$pidfile"
  fi
}

stop_by_pattern() {
  local label="$1" pattern="$2"
  if command -v pkill >/dev/null 2>&1 && pgrep -f "$pattern" >/dev/null 2>&1; then
    pkill -f "$pattern" 2>/dev/null || true
    echo "[停止] $label"
  fi
}

stop_by_pidfile "backend"
stop_by_pidfile "frontend"
stop_by_pattern "后端 API（C）" "$APP_DIR/backend/server"
stop_by_pattern "前端静态服务（C）" "$APP_DIR/frontend/server"
stop_old_python "$API_PORT" "Python 后端"
stop_old_python "$WEB_PORT" "Python 前端"

if [ "$MODE" != "--servers" ]; then
  # 先停形状守望进程，再关 Firefox，避免窗口消失时残留监听
  stop_by_pidfile "windowctl"
  stop_by_pattern "X11 窗口助手" "$APP_DIR/shell/windowctl watch"
  stop_by_pidfile "firefox"
  stop_by_pattern "Firefox 桌面窗口" "firefox.*${PROFILE_DIR}"
fi

echo "已停止。"
