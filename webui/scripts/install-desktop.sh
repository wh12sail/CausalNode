#!/usr/bin/env bash
# Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
# SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
# Additional terms and conditions apply; see LICENSE-ADDENDUM.
# ============================================================
# CausalNode WebUI —— 安装桌面图标（桌面 + 应用菜单）
# ============================================================
set -u
APP_DIR="$(cd "$(dirname "$0")/.." && pwd)"
ICON_PNG="$APP_DIR/frontend/assets/logo.png"
ICON="$ICON_PNG"

chmod +x "$APP_DIR"/scripts/*.sh 2>/dev/null || true

write_desktop() {
  local target="$1"
  cat > "$target" <<EOF
[Desktop Entry]
Type=Application
Version=1.0
Name=CausalNode WebUI
Name[zh_CN]=CausalNode WebUI
GenericName=Local Web UI
Comment=CausalNode 本地网页界面（Firefox 无边框外壳，前后端分离，仅本机访问）
Exec=${APP_DIR}/scripts/start.sh
Icon=${ICON}
Terminal=false
Categories=Development;Utility;Chat;
StartupNotify=true
StartupWMClass=firefox-esr
EOF
  chmod +x "$target"
}

DESKTOP_DIR="${XDG_DESKTOP_DIR:-$HOME/Desktop}"
APPS_DIR="$HOME/.local/share/applications"
mkdir -p "$APPS_DIR" "$DESKTOP_DIR"

write_desktop "$APPS_DIR/causalnode-webui.desktop"
write_desktop "$DESKTOP_DIR/CausalNode.desktop"

if command -v gio >/dev/null 2>&1; then
  gio set "$DESKTOP_DIR/CausalNode.desktop" metadata::trusted true 2>/dev/null || true
fi

echo "已创建桌面图标：$DESKTOP_DIR/CausalNode.desktop"
echo "已创建菜单项  ：$APPS_DIR/causalnode-webui.desktop"
echo "图标文件      ：$ICON"
