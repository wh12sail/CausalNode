#!/usr/bin/env bash
# Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
# SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
# Additional terms and conditions apply; see LICENSE-ADDENDUM.
# ============================================================
# CausalNode WebUI —— 一键启动（前端 / 后端均为纯 C 程序，不依赖 Python）
#   1. 编译并启动后端 API （默认 127.0.0.1:10011）
#   2. 编译并启动前端静态页（默认 127.0.0.1:10010）
#   3. 用独立 Firefox 配置 + 无边框圆角外壳打开页面
# 用法：
#   sh scripts/start.sh              # 启动前后端 + 打开窗口
#   NO_FIREFOX=1 sh scripts/start.sh # 只启动前后端（调试用）
#   KIOSK=1 sh scripts/start.sh      # 全屏 kiosk 模式
# ============================================================
set -u

APP_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$APP_DIR" || exit 1

RUNTIME_DIR="$APP_DIR/.run"
LOG_DIR="$APP_DIR/logs"
mkdir -p "$RUNTIME_DIR" "$LOG_DIR"

# 读取配置：已存在的环境变量优先（方便临时覆盖端口），其余取 config.env 的值
if [ -f "$APP_DIR/config.env" ]; then
  while IFS='=' read -r _k _v; do
    case "$_k" in ''|\#*) continue ;; esac
    case "$_k" in
      *[!A-Za-z0-9_]*|[0-9]*) continue ;;
    esac
    # POSIX 写法判断变量是否已设置（已设置的环境变量优先）
    eval "_isset=\${$_k+x}"
    if [ -z "$_isset" ]; then
      export "$_k=$_v"
    fi
  done < "$APP_DIR/config.env"
  unset _k _v _isset
fi

WEB_HOST="${WEB_HOST:-127.0.0.1}"
WEB_PORT="${WEB_PORT:-10010}"
API_HOST="${API_HOST:-127.0.0.1}"
API_PORT="${API_PORT:-10011}"
APP_HOST_IP="${APP_HOST_IP:-127.0.0.1}"
WINDOW_WIDTH="${WINDOW_WIDTH:-1320}"
WINDOW_HEIGHT="${WINDOW_HEIGHT:-860}"
WINDOW_RADIUS="${WINDOW_RADIUS:-20}"
WINDOW_RADIUS="${WINDOW_RADIUS%.*}"

FRONTEND_URL="http://${APP_HOST_IP}:${WEB_PORT}"
BROWSER_URL="${FRONTEND_URL}/?apiPort=${API_PORT}"
API_URL="http://${APP_HOST_IP}:${API_PORT}"

# 抓取 URL 的「状态行 + 响应头 + 正文」（优先 curl；没有 curl 时退回 bash /dev/tcp）
fetch_url() {
  _u="$1"
  if command -v curl >/dev/null 2>&1; then
    curl -sS --noproxy '*' -m 1 -i "$_u" 2>/dev/null || true
    return 0
  fi
  _rest="${_u#http://}"
  _hp="${_rest%%/*}"
  _path="/${_rest#*/}"
  [ "$_path" = "/$_rest" ] && _path="/"
  _h="${_hp%%:*}"
  _p="${_hp##*:}"
  [ "$_p" = "$_hp" ] && _p=80
  timeout 1 bash -c "exec 3<>/dev/tcp/${_h}/${_p}; printf 'GET %s HTTP/1.0\r\nHost: %s\r\n\r\n' '${_path}' '${_h}' >&3; cat <&3" 2>/dev/null || true
}

http_ok() {
  fetch_url "$1" | head -n 1 | grep -q '^HTTP/'
}

# 服务身份校验：不能只看端口有没有 HTTP 200。
# 旧版 Python 演示服务占着 10010/10011 时也会返回 200，但它是 demo 后端，
# 没有 /api/window/* 接口，窗口按钮就会"点了没反应"。
api_is_ours() {
  fetch_url "http://127.0.0.1:${API_PORT}/api/health" | grep -q '"service":"causalnode-webui-c"'
}
web_is_ours() {
  fetch_url "http://127.0.0.1:${WEB_PORT}/" | grep -qi '^Server: *CausalNodeWebUI'
}

port_listening() {
  if command -v ss >/dev/null 2>&1; then
    ss -ltn 2>/dev/null | awk -v port="$1" 'NR > 1 && $4 ~ ("[:.]" port "$") {found=1} END {exit found ? 0 : 1}'
    return $?
  fi
  fetch_url "http://127.0.0.1:${1}/" | head -n 1 | grep -q '^HTTP/'
}

pids_on_port() {
  {
    if command -v ss >/dev/null 2>&1; then
      ss -ltnp 2>/dev/null | awk -v port="$1" 'NR > 1 && $4 ~ ("[:.]" port "$") {print}' |
        grep -o 'pid=[0-9]*' | cut -d= -f2
    fi
    if command -v fuser >/dev/null 2>&1; then
      fuser -n tcp "$1" 2>/dev/null | tr -s ' ' '\n' | grep -E '^[0-9]+$' || true
    fi
    if command -v lsof >/dev/null 2>&1; then
      lsof -tiTCP:"$1" -sTCP:LISTEN 2>/dev/null || true
    fi
  } | sort -u 2>/dev/null
}

# 该 PID 是否属于本项目 webui 的旧服务（旧版 Python server.py 或旧 C 服务实例）
is_stale_causalnode() {
  _p="/proc/$1"
  [ -r "$_p/cmdline" ] || return 1
  _cmd="$(tr '\0' ' ' < "$_p/cmdline" 2>/dev/null || true)"
  _cwd="$(readlink "$_p/cwd" 2>/dev/null || true)"
  case "$_cmd" in
    *"$APP_DIR/backend/server"*|*"$APP_DIR/frontend/server"*) return 0 ;;
    *"$APP_DIR/backend/server.py"*|*"$APP_DIR/frontend/server.py"*) return 0 ;;
  esac
  case "$_cwd" in
    "$APP_DIR"|"$APP_DIR/"*)
      case "$_cmd" in
        *server.py*|*http.server*|*"/webui/backend/server"*|*"/webui/frontend/server"*) return 0 ;;
      esac
      ;;
  esac
  return 1
}

# 尝试停止占用端口的旧版 CausalNode 服务；成功腾出端口返回 0
reclaim_port() {
  _port="$1"
  _found=0
  for _pid in $(pids_on_port "$_port"); do
    if is_stale_causalnode "$_pid"; then
      [ "$_found" = "0" ] && echo "[清理] 端口 ${_port} 被旧版 CausalNode 服务占用，正在停止…"
      kill "$_pid" 2>/dev/null || true
      _found=1
    fi
  done
  [ "$_found" = "1" ] || return 1
  _i=0
  while [ "$_i" -lt 30 ]; do
    port_listening "$_port" || return 0
    sleep 0.1
    _i=$((_i + 1))
  done
  for _pid in $(pids_on_port "$_port"); do
    is_stale_causalnode "$_pid" && kill -9 "$_pid" 2>/dev/null || true
  done
  sleep 0.3
  port_listening "$_port" && return 1 || return 0
}

port_busy_help() { # port label
  echo "[错误] 端口 ${1} 被其它进程占用，且不是本项目可识别的旧服务（无法自动停止）。" >&2
  for _pid in $(pids_on_port "$1"); do
    echo "       PID ${_pid}: $(tr '\0' ' ' < "/proc/${_pid}/cmdline" 2>/dev/null || echo '?')" >&2
  done
  echo "       处理办法：运行 ss -ltnp | grep :${1} 找到占用进程并 kill，或换端口启动：" >&2
  echo "       API_PORT=10111 WEB_PORT=10110 sh scripts/start.sh" >&2
  echo "       （${2}默认端口可在 config.env 中修改）" >&2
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
echo "  CausalNode WebUI · 启动（C 服务）"
echo "  项目目录：$APP_DIR"
echo "=============================================================="

# ---------- 0. 编译 C 程序 ----------
if ! bash "$APP_DIR/scripts/build.sh"; then
  echo "[错误] C 服务编译失败，无法继续。" >&2
  exit 1
fi

# ---------- 1. 后端（C） ----------
start_backend() {
  echo "[后端] 启动 API 服务（C，端口 ${API_PORT}）…"
  API_HOST="$API_HOST" API_PORT="$API_PORT" \
    setsid "$APP_DIR/backend/server" >> "$LOG_DIR/backend.log" 2>&1 < /dev/null &
  echo $! > "$RUNTIME_DIR/backend.pid"
  if ! wait_for "http://127.0.0.1:${API_PORT}/api/health" 50 || ! api_is_ours; then
    echo "[错误] 后端启动失败，最近日志：" >&2
    tail -n 20 "$LOG_DIR/backend.log" >&2 || true
    exit 1
  fi
  echo "[后端] 已就绪：http://${APP_HOST_IP}:${API_PORT}/api/health"
}

if api_is_ours; then
  echo "[后端] 已在运行（本版 C 服务，端口 ${API_PORT}）"
elif port_listening "$API_PORT"; then
  if reclaim_port "$API_PORT"; then
    start_backend
  else
    port_busy_help "$API_PORT" "后端"
    exit 1
  fi
else
  start_backend
fi

# ---------- 2. 前端（C） ----------
start_frontend() {
  echo "[前端] 启动静态页面服务（C，端口 ${WEB_PORT}）…"
  WEB_HOST="$WEB_HOST" WEB_PORT="$WEB_PORT" \
    setsid "$APP_DIR/frontend/server" >> "$LOG_DIR/frontend.log" 2>&1 < /dev/null &
  echo $! > "$RUNTIME_DIR/frontend.pid"
  if ! wait_for "http://127.0.0.1:${WEB_PORT}/" 50 || ! web_is_ours; then
    echo "[错误] 前端启动失败，最近日志：" >&2
    tail -n 20 "$LOG_DIR/frontend.log" >&2 || true
    exit 1
  fi
  echo "[前端] 已就绪：http://${APP_HOST_IP}:${WEB_PORT}"
}

if web_is_ours; then
  echo "[前端] 已在运行（本版 C 服务，端口 ${WEB_PORT}）"
elif port_listening "$WEB_PORT"; then
  if reclaim_port "$WEB_PORT"; then
    start_frontend
  else
    port_busy_help "$WEB_PORT" "前端"
    exit 1
  fi
else
  start_frontend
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
# Firefox：默认优先用仓库自带的离线包（browser/firefox-esr.tar.xz），
# 首次启动解压到 .runtime/browser/firefox-esr；没有离线包再退回系统 Firefox。
# 可用 FIREFOX_BIN=/path/to/firefox 指定，或 USE_SYSTEM_FIREFOX=1 强制系统浏览器。
BUNDLED_FF_ARCHIVE="$APP_DIR/browser/firefox-esr.tar.xz"
BUNDLED_FF_DIR="$APP_DIR/.runtime/browser/firefox-esr"
FIREFOX_BIN="${FIREFOX_BIN:-}"
if [ -z "$FIREFOX_BIN" ] && [ "${USE_SYSTEM_FIREFOX:-0}" != "1" ]; then
  if [ -x "$BUNDLED_FF_DIR/firefox-esr" ] && [ -f "$BUNDLED_FF_DIR/libxul.so" ]; then
    FIREFOX_BIN="$BUNDLED_FF_DIR/firefox-esr"
    echo "[外壳] 使用自带的 Firefox：$BUNDLED_FF_DIR/firefox-esr（$("$FIREFOX_BIN" --version 2>/dev/null | head -n 1)）"
  elif [ -f "$BUNDLED_FF_ARCHIVE" ]; then
    echo "[外壳] 首次启动：解压自带的 Firefox（约 260 MB，需要几秒）…"
    mkdir -p "$APP_DIR/.runtime/browser"
    if tar --touch --no-same-owner -xJf "$BUNDLED_FF_ARCHIVE" -C "$APP_DIR/.runtime/browser" >> "$LOG_DIR/firefox.log" 2>&1 \
       && [ -x "$BUNDLED_FF_DIR/firefox-esr" ] && [ -f "$BUNDLED_FF_DIR/libxul.so" ]; then
      chmod +x "$BUNDLED_FF_DIR/firefox-esr" 2>/dev/null || true
      FIREFOX_BIN="$BUNDLED_FF_DIR/firefox-esr"
      echo "[外壳] 自带 Firefox 已就绪：$FIREFOX_BIN"
    else
      echo "[警告] 自带 Firefox 解压失败，改用系统 Firefox。" >&2
    fi
  fi
fi
if [ -z "$FIREFOX_BIN" ]; then
  FIREFOX_BIN="$(command -v firefox || command -v firefox-esr || true)"
fi
WINDOWCTL="$APP_DIR/shell/windowctl"

if [ ! -x "$WINDOWCTL" ]; then
  echo "[外壳] 警告：窗口助手不可用，窗口将带系统边框（可检查 gcc / libX11-dev / libXext-dev）。"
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
  echo "[外壳] 以独立 Firefox 配置启动（无边框 · 圆角 ${WINDOW_RADIUS}px · 无地址栏）…"
  # 代理环境变量只影响命令行工具，不该让本地页面走代理，启动前清掉
  NO_PROXY_ENV="env -u HTTP_PROXY -u HTTPS_PROXY -u http_proxy -u https_proxy -u ALL_PROXY -u all_proxy"
  if [ "${KIOSK:-0}" = "1" ]; then
    setsid $NO_PROXY_ENV "$FIREFOX_BIN" --new-instance --no-remote --profile "$PROFILE_DIR" \
      --kiosk "$BROWSER_URL" >> "$LOG_DIR/firefox.log" 2>&1 < /dev/null &
  else
    setsid $NO_PROXY_ENV "$FIREFOX_BIN" --new-instance --no-remote --profile "$PROFILE_DIR" \
      "$BROWSER_URL" >> "$LOG_DIR/firefox.log" 2>&1 < /dev/null &
  fi
  echo $! > "$RUNTIME_DIR/firefox.pid"

  # 窗口出现后：定位/居中 → 去掉系统边框 → 应用四角圆角 → 启动形状守望
  if [ -n "${DISPLAY:-}" ] && command -v xdotool >/dev/null 2>&1 && [ "${KIOSK:-0}" != "1" ]; then
    WID=""
    i=0
    while [ "$i" -lt 100 ]; do
      WID="$(xdotool search --onlyvisible --name 'CausalNode' 2>/dev/null | head -n 1 || true)"
      if [ -n "$WID" ]; then break; fi
      sleep 0.25
      i=$((i + 1))
    done
    if [ -n "$WID" ]; then
      # 先去掉系统装饰：此时 xdotool 的坐标还受 frame 边框偏移影响，不能直接定位
      if [ -x "$WINDOWCTL" ]; then
        "$WINDOWCTL" init CausalNode "$WINDOW_RADIUS" >> "$LOG_DIR/firefox.log" 2>&1 || true
        sleep 0.35
      fi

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
      sleep 0.15

      # 位置与尺寸就绪后再刷一次圆角（Xfwm4 重配置窗口时会重置 frame shape），
      # 并启动形状守望进程，缩放/重排后自动补回四角圆角。
      if [ -x "$WINDOWCTL" ]; then
        "$WINDOWCTL" init CausalNode "$WINDOW_RADIUS" >> "$LOG_DIR/firefox.log" 2>&1 || true
        setsid "$WINDOWCTL" watch CausalNode "$WINDOW_RADIUS" >> "$LOG_DIR/firefox.log" 2>&1 < /dev/null &
        echo $! > "$RUNTIME_DIR/windowctl.pid"
        echo "[外壳] 已启用无边框窗口（X Shape 四角圆角 ${WINDOW_RADIUS}px + 网页自绘标题栏）"
      fi

      xdotool windowactivate "$WID" 2>/dev/null || true
      echo "[外壳] 窗口已就绪（${WW}x${WH}，位置 ${X},${Y}）"
    fi
  elif [ -n "${DISPLAY:-}" ] && [ -x "$WINDOWCTL" ] && [ "${KIOSK:-0}" != "1" ]; then
    # 没有 xdotool 时仍要去边框和圆角
    sleep 4
    "$WINDOWCTL" init CausalNode "$WINDOW_RADIUS" >> "$LOG_DIR/firefox.log" 2>&1 || true
    setsid "$WINDOWCTL" watch CausalNode "$WINDOW_RADIUS" >> "$LOG_DIR/firefox.log" 2>&1 < /dev/null &
    echo $! > "$RUNTIME_DIR/windowctl.pid"
  fi
fi

echo ""
echo "──────────────────────────────────────────────────────────────"
echo "  前端页面：$FRONTEND_URL"
echo "  后端 API：$API_URL"
echo "  日志目录：$LOG_DIR"
echo "  关闭服务：sh scripts/stop.sh"
echo "──────────────────────────────────────────────────────────────"
