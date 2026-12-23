#!/usr/bin/env bash
# Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
# SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
# Additional terms and conditions apply; see LICENSE-ADDENDUM.
# ============================================================
# CausalNode WebUI —— 编译 C 服务与 X11 窗口助手
#   - 根目录 aic_seed        ← prebuilt 兜底 / 根 build.sh 编译
#   - backend/server.c  → backend/server   （API 服务，纯 C）
#   - frontend/server.c → frontend/server  （静态服务，纯 C）
#   - shell/windowctl.c → shell/windowctl  （去边框 + 圆角 + 窗口控制）
#
# 优先用本机 gcc 从源码编译；没有 gcc（或某一步编译失败）时，
# 自动改用仓库自带的 Linux x86-64 预编译产物 webui/prebuilt/linux-x64/。
# 强制只用预编译产物：USE_PREBUILT=1 sh scripts/build.sh
# ============================================================
set -u
APP_DIR="$(cd "$(dirname "$0")/.." && pwd)"
REPO_DIR="$(cd "$APP_DIR/.." && pwd)"
LOG_DIR="$APP_DIR/logs"
BUILD_LOG="$LOG_DIR/build.log"
PREBUILT_DIR="$APP_DIR/prebuilt/linux-x64"
mkdir -p "$LOG_DIR"

HOST_OS="$(uname -s 2>/dev/null || echo unknown)"
HOST_ARCH="$(uname -m 2>/dev/null || echo unknown)"

prebuilt_compatible() {
  [ -f "$PREBUILT_DIR/$1" ] || return 1
  [ "$HOST_OS" = "Linux" ] && [ "$HOST_ARCH" = "x86_64" ]
}

install_prebuilt() { # 说明 预编译文件名 目标路径
  prebuilt_compatible "$2" || return 1
  cp "$PREBUILT_DIR/$2" "$3" && chmod +x "$3" || return 1
  echo "[预编译] $1：使用仓库自带产物 prebuilt/linux-x64/$2 → $3"
  return 0
}

USE_PREBUILT="${USE_PREBUILT:-0}"
HAVE_GCC=0
if [ "$USE_PREBUILT" != "1" ] && command -v gcc >/dev/null 2>&1; then
  HAVE_GCC=1
fi

if [ "$USE_PREBUILT" != "1" ] && [ "$HAVE_GCC" = "0" ]; then
  if prebuilt_compatible "aic_seed" || prebuilt_compatible "backend-server"; then
    echo "[构建] 未找到 gcc，改用仓库自带的预编译产物（Linux x86-64）。"
  else
    echo "[错误] 找不到 gcc，且当前平台（${HOST_OS} ${HOST_ARCH}）没有可用预编译产物。" >&2
    echo "        Debian/Ubuntu 可执行：sudo apt install gcc libc6-dev" >&2
    exit 1
  fi
fi

build_one() { # 说明 源码 产物 预编译名 编译参数...
  local name="$1" src="$2" bin="$3" pre="$4"
  shift 4
  if [ "$USE_PREBUILT" != "1" ] && [ -x "$bin" ] && [ "$bin" -nt "$src" ]; then
    return 0
  fi
  if [ "$USE_PREBUILT" != "1" ] && [ "$HAVE_GCC" = "1" ]; then
    if [ ! -f "$src" ]; then
      echo "[错误] 缺少源码：$src" >&2
      return 1
    fi
    echo "[构建] 编译 $name …"
    if gcc -O2 -Wall -Wextra -o "$bin" "$src" "$@" >>"$BUILD_LOG" 2>&1; then
      return 0
    fi
    echo "[构建] 编译 $name 失败，尝试自带预编译产物（详见 $BUILD_LOG）" >&2
  fi
  if install_prebuilt "$name" "$pre" "$bin"; then
    return 0
  fi
  echo "[错误] 无法编译 $name，也没有可用的自带预编译产物（$PREBUILT_DIR/$pre）" >&2
  return 1
}

# 根目录内核 ./aic_seed：缺失时从预编译产物安装（已有的不覆盖）
if [ ! -x "$REPO_DIR/aic_seed" ]; then
  if install_prebuilt "规则推演内核" "aic_seed" "$REPO_DIR/aic_seed"; then
    :
  else
    echo "[警告] 根目录缺少可执行的 ./aic_seed，请先运行仓库根目录的 sh build.sh" >&2
  fi
fi

build_one "后端 API 服务" "$APP_DIR/backend/server.c" "$APP_DIR/backend/server" "backend-server" -lpthread || exit 1
build_one "前端静态服务" "$APP_DIR/frontend/server.c" "$APP_DIR/frontend/server" "frontend-server" -lpthread || exit 1

# 窗口助手依赖 X11；即使不可用，前后端仍可运行（窗口会退回系统边框）
if ! build_one "X11 窗口助手" "$APP_DIR/shell/windowctl.c" "$APP_DIR/shell/windowctl" "windowctl" -lX11 -lXext -lm; then
  echo "[警告] X11 窗口助手不可用，窗口将带系统边框；请安装 libx11-dev libxext-dev" >&2
fi

echo "[构建] C 服务已就绪：backend/server、frontend/server" >&2
exit 0
