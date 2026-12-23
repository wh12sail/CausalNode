<!--
Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
Additional terms and conditions apply; see LICENSE-ADDENDUM.
-->

# 自带浏览器：Firefox ESR 离线包

`firefox-esr.tar.xz` 是本项目 WebUI 自带的无边框外壳浏览器，来自 Debian 的 `firefox-esr` 软件包：

- 版本：Mozilla Firefox `140.15.0esr`（Linux x86-64）
- 内容：`/usr/lib/firefox-esr` 及 `/usr/share/firefox-esr` 中的运行文件（符号链接已展开为实际文件），压缩包约 68 MB，解压后约 260 MB
- 许可：MPL-2.0 等，完整声明见同目录 `firefox-esr.copyright.txt`（取自 Debian 软件包 `/usr/share/doc/firefox-esr/copyright`）
- 源码：<https://ftp.mozilla.org/pub/mozilla.org/firefox/>（Debian 源码包 `firefox-esr`）

## 使用方式

`webui/scripts/start.sh` 会优先使用该离线包：

1. 首次启动把它解压到 `webui/.runtime/browser/firefox-esr/`（已被 `.gitignore` 忽略）；
2. 用独立 profile `webui/.runtime/firefox-profile/` 启动，不读取也不修改系统 Firefox 的配置；
3. 想改用系统 Firefox：`USE_SYSTEM_FIREFOX=1 sh scripts/start.sh`，或 `FIREFOX_BIN=/path/to/firefox`。

## 说明

- 离线包只包含 Firefox 自身的程序文件；运行仍依赖桌面 Linux 通常已有的系统图形库（GTK3、X11、fontconfig 等）。
- 外壳（去系统边框、X Shape 四角圆角、拖动/缩放/最小化/最大化/关闭）由 `webui/shell/windowctl` 负责，与是否使用自带浏览器无关。
- 如需重新打包，可在装有同版本 Firefox ESR 的 Debian/Ubuntu 上执行：

```bash
mkdir -p /tmp/ffbundle && cp -aL /usr/lib/firefox-esr /tmp/ffbundle/firefox-esr
chmod -R u+rwX,go+rX /tmp/ffbundle/firefox-esr
tar -cJf webui/browser/firefox-esr.tar.xz -C /tmp/ffbundle firefox-esr
```
