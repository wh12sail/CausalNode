#!/usr/bin/env bash
# ============================================================
# CausalNode WebUI —— 一键启动
#   1. 启动后端 API   （默认 127.0.0.1:10011）
#   2. 启动前端静态页 （默认 127.0.0.1:10010）
#   3. 用独立 Firefox 配置 + 无地址栏外壳打开页面
# 用法：
#   sh scripts/start.sh              # 启动前后端 + 打开窗口
#   NO_FIREFOX=1 sh scripts/start.sh # 只启动前后端（调试用）
#   KIOSK=1 sh scripts/start.sh      # 全屏 kiosk 模式
# ============================================================
set -u

APP_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$APP_DIR" || exit 1

RUNTIME_DIR="$APP_DIR/.run"
LOG_DIR="$APP_DIR/logs"
mkdir -p "$RUNTIME_DIR" "$LOG_DIR"

# 读取配置（config.env 中未注释的变量会覆盖默认值；也可用环境变量临时覆盖）
if [ -f "$APP_DIR/config.env" ]; then
  set -a
  # shellcheck disable=SC1091
  . "$APP_DIR/config.env"
  set +a
fi

WEB_HOST="${WEB_HOST:-127.0.0.1}"
WEB_PORT="${WEB_PORT:-10010}"
API_HOST="${API_HOST:-127.0.0.1}"
API_PORT="${API_PORT:-10011}"
APP_HOST_IP="${APP_HOST_IP:-127.0.0.1}"
WINDOW_WIDTH="${WINDOW_WIDTH:-1320}"
WINDOW_HEIGHT="${WINDOW_HEIGHT:-860}"

PYTHON_BIN="${PYTHON_BIN:-$(command -v python3 || true)}"
if [ -z "$PYTHON_BIN" ]; then
  echo "[错误] 找不到 python3，请先安装 Python 3。" >&2
  exit 1
fi

FRONTEND_URL="http://${APP_HOST_IP}:${WEB_PORT}"
API_URL="http://${APP_HOST_IP}:${API_PORT}"

http_ok() {
  if command -v curl >/dev/null 2>&1; then
    curl -fsS --noproxy '*' -m 1 "$1" >/dev/null 2>&1
  else
    "$PYTHON_BIN" - "$1" <<'PY' >/dev/null 2>&1
import sys, urllib.request
urllib.request.urlopen(sys.argv[1], timeout=1).read(16)
PY
  fi
}

wait_for() {
  local url="$1" tries="${2:-60}" i=0
  while [ "$i" -lt "$tries" ]; do
    if http_ok "$url"; then return 0; fi
    sleep 0.15
    i=$((i + 1))
  done
  return 1
}

echo "=============================================================="
echo "  CausalNode WebUI · 启动"
echo "  项目目录：$APP_DIR"
echo "=============================================================="

# ---------- 1. 后端 ----------
if http_ok "http://127.0.0.1:${API_PORT}/api/health"; then
  echo "[后端] 已在运行（端口 ${API_PORT}）"
else
  echo "[后端] 启动 API 服务（端口 ${API_PORT}）…"
  API_HOST="$API_HOST" API_PORT="$API_PORT" \
    setsid "$PYTHON_BIN" "$APP_DIR/backend/server.py" >> "$LOG_DIR/backend.log" 2>&1 < /dev/null &
  echo $! > "$RUNTIME_DIR/backend.pid"
  if ! wait_for "http://127.0.0.1:${API_PORT}/api/health" 50; then
    echo "[错误] 后端启动失败，最近日志：" >&2
    tail -n 20 "$LOG_DIR/backend.log" >&2 || true
    exit 1
  fi
  echo "[后端] 已就绪：http://${APP_HOST_IP}:${API_PORT}/api/health"
fi

# ---------- 2. 前端 ----------
if http_ok "http://127.0.0.1:${WEB_PORT}/"; then
  echo "[前端] 已在运行（端口 ${WEB_PORT}）"
else
  echo "[前端] 启动静态页面服务（端口 ${WEB_PORT}）…"
  WEB_HOST="$WEB_HOST" WEB_PORT="$WEB_PORT" \
    setsid "$PYTHON_BIN" "$APP_DIR/frontend/server.py" >> "$LOG_DIR/frontend.log" 2>&1 < /dev/null &
  echo $! > "$RUNTIME_DIR/frontend.pid"
  if ! wait_for "http://127.0.0.1:${WEB_PORT}/" 50; then
    echo "[错误] 前端启动失败，最近日志：" >&2
    tail -n 20 "$LOG_DIR/frontend.log" >&2 || true
    exit 1
  fi
  echo "[前端] 已就绪：http://${APP_HOST_IP}:${WEB_PORT}"
fi

# ---------- 3. Firefox 外壳 ----------
if [ "${NO_FIREFOX:-0}" = "1" ]; then
  echo "[外壳] NO_FIREFOX=1，已跳过 Firefox 窗口。"
  echo ""
  echo "请在浏览器访问：$FRONTEND_URL"
  exit 0
fi

PROFILE_DIR="$APP_DIR/.runtime/firefox-profile"
mkdir -p "$PROFILE_DIR/chrome"
# 每次启动都把外壳配置模板同步到运行期 profile，升级模板后无需手动清理
if [ -f "$APP_DIR/shell/user.js" ]; then
  cp "$APP_DIR/shell/user.js" "$PROFILE_DIR/user.js"
fi
if [ -f "$APP_DIR/shell/userChrome.css" ]; then
  cp "$APP_DIR/shell/userChrome.css" "$PROFILE_DIR/chrome/userChrome.css"
fi
FIREFOX_BIN="${FIREFOX_BIN:-$(command -v firefox || command -v firefox-esr || true)}"

# 编译 X11 窗口助手（去系统边框 + 真实圆角 + 拖动/缩放/最小化/关闭）
WINDOWCTL="$APP_DIR/shell/windowctl"
if command -v gcc >/dev/null 2>&1 && [ -f "$APP_DIR/shell/windowctl.c" ]; then
  if [ ! -x "$WINDOWCTL" ] || [ "$APP_DIR/shell/windowctl.c" -nt "$WINDOWCTL" ]; then
    echo "[外壳] 编译 X11 窗口助手…"
    gcc -O2 -o "$WINDOWCTL" "$APP_DIR/shell/windowctl.c" -lX11 -lXext -lm 2>>"$LOG_DIR/firefox.log" || true
  fi
fi
if [ ! -x "$WINDOWCTL" ]; then
  echo "[外壳] 警告：窗口助手不可用，窗口将带系统边框（可检查 gcc / libX11-dev）。"
fi

if [ -z "$FIREFOX_BIN" ]; then
  echo "[外壳] 未找到 firefox，可手动用浏览器访问：$FRONTEND_URL"
  exit 0
fi

if [ -f "$RUNTIME_DIR/firefox.pid" ] && kill -0 "$(cat "$RUNTIME_DIR/firefox.pid" 2>/dev/null)" 2>/dev/null; then
  echo "[外壳] Firefox 窗口已在运行。"
elif pgrep -f "firefox.*${PROFILE_DIR}" >/dev/null 2>&1; then
  echo "[外壳] Firefox 窗口已在运行。"
else
  # 清理上次非正常退出遗留的 profile 锁
  rm -f "$PROFILE_DIR/lock" "$PROFILE_DIR/.parentlock" 2>/dev/null || true
  echo "[外壳] 以独立 Firefox 配置启动（无边框 · 无地址栏）…"
  # 代理环境变量只影响命令行工具，不该让本地页面走代理，启动前清掉
  NO_PROXY_ENV="env -u HTTP_PROXY -u HTTPS_PROXY -u http_proxy -u https_proxy -u ALL_PROXY -u all_proxy"
  if [ "${KIOSK:-0}" = "1" ]; then
    setsid $NO_PROXY_ENV "$FIREFOX_BIN" --new-instance --no-remote --profile "$PROFILE_DIR" \
      --kiosk "$FRONTEND_URL" >> "$LOG_DIR/firefox.log" 2>&1 < /dev/null &
  else
    setsid $NO_PROXY_ENV "$FIREFOX_BIN" --new-instance --no-remote --profile "$PROFILE_DIR" \
      "$FRONTEND_URL" >> "$LOG_DIR/firefox.log" 2>&1 < /dev/null &
  fi
  echo $! > "$RUNTIME_DIR/firefox.pid"

  # 窗口出现后按配置尺寸居中（X11 + xdotool 可用时）
  if [ -n "${DISPLAY:-}" ] && command -v xdotool >/dev/null 2>&1 && [ "${KIOSK:-0}" != "1" ]; then
    WID=""
    i=0
    while [ "$i" -lt 80 ]; do
      WID="$(xdotool search --onlyvisible --name 'CausalNode' 2>/dev/null | head -n 1 || true)"
      if [ -n "$WID" ]; then break; fi
      sleep 0.25
      i=$((i + 1))
    done
    if [ -n "$WID" ]; then
      GEO="$(xdotool getdisplaygeometry 2>/dev/null || echo '1920 1080')"
      SW="${GEO%% *}"
      SH="${GEO##* }"
      WW="$WINDOW_WIDTH"
      WH="$WINDOW_HEIGHT"
      if [ "$WW" -gt $((SW - 20)) ]; then WW=$((SW - 20)); fi
      if [ "$WH" -gt $((SH - 40)) ]; then WH=$((SH - 40)); fi
      X=$(( (SW - WW) / 2 ))
      Y=$(( (SH - WH) / 2 ))
      [ "$X" -lt 0 ] && X=0
      [ "$Y" -lt 0 ] && Y=0
      xdotool windowsize "$WID" "$WW" "$WH" 2>/dev/null || true
      xdotool windowmove "$WID" "$X" "$Y" 2>/dev/null || true

      # 真正的无边框：去掉 WM 装饰 + 应用 X Shape 圆角，并启动形状守望进程
      if [ -x "$WINDOWCTL" ]; then
        "$WINDOWCTL" init CausalNode 14 >> "$LOG_DIR/firefox.log" 2>&1 || true
        setsid "$WINDOWCTL" watch CausalNode 14 >> "$LOG_DIR/firefox.log" 2>&1 < /dev/null &
        echo $! > "$RUNTIME_DIR/windowctl.pid"
        echo "[外壳] 已启用无边框窗口（X Shape 圆角 + 网页自绘标题栏）"
      fi

      xdotool windowactivate "$WID" 2>/dev/null || true
      echo "[外壳] 窗口已就绪（${WW}x${WH}，位置 ${X},${Y}）"
    fi
  fi
fi

echo ""
echo "──────────────────────────────────────────────────────────────"
echo "  前端页面：$FRONTEND_URL"
echo "  后端 API：$API_URL"
echo "  日志目录：$LOG_DIR"
echo "  关闭服务：sh scripts/stop.sh"
echo "──────────────────────────────────────────────────────────────"
