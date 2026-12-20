#!/usr/bin/env bash
# ============================================================
# CausalNode WebUI —— 编译 C 服务与 X11 窗口助手
#   - backend/server.c  → backend/server   （API 服务，纯 C）
#   - frontend/server.c → frontend/server  （静态服务，纯 C）
#   - shell/windowctl.c → shell/windowctl  （去边框 + 圆角 + 窗口控制）
# 只依赖 gcc / libc / pthread；windowctl 额外需要 libX11-dev、libXext-dev。
# ============================================================
set -u
APP_DIR="$(cd "$(dirname "$0")/.." && pwd)"
LOG_DIR="$APP_DIR/logs"
BUILD_LOG="$LOG_DIR/build.log"
mkdir -p "$LOG_DIR"

if ! command -v gcc >/dev/null 2>&1; then
  echo "[错误] 找不到 gcc。本项目后端/前端/窗口助手都是 C 程序，需要 gcc 编译。" >&2
  echo "        Debian/Ubuntu 可执行：sudo apt install gcc libc6-dev" >&2
  exit 1
fi

build_one() {
  local name="$1" src="$2" bin="$3"
  shift 3
  if [ ! -f "$src" ]; then
    echo "[错误] 缺少源码：$src" >&2
    return 1
  fi
  if [ -x "$bin" ] && [ "$bin" -nt "$src" ]; then
    return 0
  fi
  echo "[构建] 编译 $name …"
  if ! gcc -O2 -Wall -Wextra -o "$bin" "$src" "$@" >>"$BUILD_LOG" 2>&1; then
    echo "[错误] 编译失败：$src（详见 $BUILD_LOG）" >&2
    tail -n 25 "$BUILD_LOG" >&2
    return 1
  fi
  return 0
}

build_one "后端 API 服务" "$APP_DIR/backend/server.c" "$APP_DIR/backend/server" -lpthread || exit 1
build_one "前端静态服务" "$APP_DIR/frontend/server.c" "$APP_DIR/frontend/server" -lpthread || exit 1

# 窗口助手依赖 X11 开发包；即使编译失败，前后端仍可运行（窗口会退回系统边框）
if ! build_one "X11 窗口助手" "$APP_DIR/shell/windowctl.c" "$APP_DIR/shell/windowctl" -lX11 -lXext -lm; then
  echo "[警告] X11 窗口助手编译失败，窗口将带系统边框；请安装 libx11-dev libxext-dev" >&2
fi

echo "[构建] C 服务已就绪：backend/server、frontend/server" >&2
exit 0
