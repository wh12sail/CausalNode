#!/usr/bin/env bash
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

http_ok() {
  if command -v curl >/dev/null 2>&1; then
    curl -fsS --noproxy '*' -m 1 "$1" >/dev/null 2>&1
    return $?
  fi
  # 没装 curl 时用 bash 的 /dev/tcp 做最小探活
  local hp="${1#http://}"
  hp="${hp%%/*}"
  local h="${hp%%:*}" p="${hp##*:}"
  timeout 1 bash -c "exec 3<>/dev/tcp/${h}/${p}; printf 'GET / HTTP/1.0\r\nHost: %s\r\n\r\n' '${h}' >&3; head -c 5 <&3 | grep -q HTTP" >/dev/null 2>&1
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
if http_ok "http://127.0.0.1:${API_PORT}/api/health"; then
  echo "[后端] 已在运行（端口 ${API_PORT}）"
else
  echo "[后端] 启动 API 服务（C，端口 ${API_PORT}）…"
  API_HOST="$API_HOST" API_PORT="$API_PORT" \
    setsid "$APP_DIR/backend/server" >> "$LOG_DIR/backend.log" 2>&1 < /dev/null &
  echo $! > "$RUNTIME_DIR/backend.pid"
  if ! wait_for "http://127.0.0.1:${API_PORT}/api/health" 50; then
    echo "[错误] 后端启动失败，最近日志：" >&2
    tail -n 20 "$LOG_DIR/backend.log" >&2 || true
    exit 1
  fi
  echo "[后端] 已就绪：http://${APP_HOST_IP}:${API_PORT}/api/health"
fi

# ---------- 2. 前端（C） ----------
if http_ok "http://127.0.0.1:${WEB_PORT}/"; then
  echo "[前端] 已在运行（端口 ${WEB_PORT}）"
else
  echo "[前端] 启动静态页面服务（C，端口 ${WEB_PORT}）…"
  WEB_HOST="$WEB_HOST" WEB_PORT="$WEB_PORT" \
    setsid "$APP_DIR/frontend/server" >> "$LOG_DIR/frontend.log" 2>&1 < /dev/null &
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
