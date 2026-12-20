#!/usr/bin/env bash
# ============================================================
# CausalNode WebUI —— 停止服务
# 用法：
#   sh scripts/stop.sh            # 关闭 Firefox 窗口 + 停止前后端
#   sh scripts/stop.sh --servers  # 只停止前后端，保留窗口
# ============================================================
set -u
APP_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RUNTIME_DIR="$APP_DIR/.run"
PROFILE_DIR="$APP_DIR/.runtime/firefox-profile"
MODE="${1:-all}"

stop_by_pidfile() {
  local name="$1" pidfile="$RUNTIME_DIR/$1.pid"
  if [ -f "$pidfile" ]; then
    local pid
    pid="$(cat "$pidfile" 2>/dev/null || true)"
    if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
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
stop_by_pattern "后端 API" "$APP_DIR/backend/server.py"
stop_by_pattern "前端静态服务" "$APP_DIR/frontend/server.py"

if [ "$MODE" != "--servers" ]; then
  # 先停形状守望进程，再关 Firefox，避免窗口消失时残留监听
  stop_by_pidfile "windowctl"
  stop_by_pattern "X11 窗口助手" "$APP_DIR/shell/windowctl watch"
  stop_by_pidfile "firefox"
  stop_by_pattern "Firefox 桌面窗口" "firefox.*${PROFILE_DIR}"
fi

echo "已停止。"
