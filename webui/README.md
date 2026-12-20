<!--
CausalNode WebUI - 规则推演控制台
Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CausalNode WebUI · 规则推演控制台

本地控制台，不是聊天机器人。所有输出都来自本机 `./aic_seed`，后端不生成任何文本、不使用演示模板、不接大模型。
**前端、后端与窗口助手全部为 C 程序，不需要 Python 或 Node 环境。**

## 启动

```bash
cd /home/kali/Desktop/1234/Wh_12
sh build.sh                 # 若 aic_seed 尚未编译
cd webui
sh scripts/start.sh         # 编译 C 服务并启动前后端 + 打开 Firefox 无边框窗口
sh scripts/status.sh        # 查看状态
sh scripts/stop.sh          # 关闭
```

- 前端页面：`http://127.0.0.1:10010`
- 后端 API：`http://127.0.0.1:10011`
- 默认只绑定 `127.0.0.1`
- 依赖：`gcc`、`libc`、`pthread`（glibc 自带）；无边框窗口额外需要 `libX11-dev`、`libXext-dev`、`xdotool`、Firefox 与 X11 窗口管理器。
- `sh scripts/build.sh` 会编译 `backend/server`、`frontend/server`、`shell/windowctl`；`start.sh` 会自动调用它。

### 窗口按钮点了没反应？

通常是旧版本服务仍占着默认端口（10010/10011）。旧版演示后端的 `/api/health` 是 `"mode":"demo"`，没有 `/api/window/*` 等接口，页面连到它会收到 404：

- 新版 `start.sh` 会校验服务身份（`service: causalnode-webui-c` 与 `Server: CausalNodeWebUI`）。端口被旧版 `server.py`/旧 C 服务占用时会自动停止并重启；被其他进程占用时直接报错并提示换端口，不再误报“已在运行”。
- 手动排查：`ss -ltnp | grep -E ':(10010|10011)'` 找到 PID 后 `kill <PID>`，或先执行 `sh scripts/stop.sh`。
- 页面状态栏和底部提示条会显示「后端身份不符」「窗口操作失败：…」，不再静默失败。

## 界面

- **自绘标题栏**：拖动空白处移动窗口；右侧最小化 / 最大化 / 关闭；窗口八条边缘可缩放。
- **左侧命令面板**：按推演 / 回溯 / 审计 / 文言 / 维护分组，对应 `aic_seed` 的真实子命令。
- **中间工作区**：事实投喂（`主体|谓词|客体`，`!` 前缀判假）、命令参数表单、终端风格输出。
- **右侧知识侧栏**：读取 `cold_repo/rules/*.rule`，展示规则来源、支持度、证据与反例计数。

## 命令

`say` / `explain` / `report` / `query` / `audit` / `compress` / `decompress` / `roundtrip` / `crosscheck` / `logic` / `archive`。

各命令的输入字段与 `./aic_seed` 命令行参数一一对应：`say` 支持多行三元组（1–32 条），`query` 支持目标、最多解数、多条本次前提，`audit` 支持汇编文件与可选卷宗目录（目录需已存在，留空则用内核默认 `cold_repo/asm_cases`），`archive` 可选 `clean`。`train` 与无参演示未开放给网页：`train` 会向 `cold_repo` 提交新规则并打错误标签，属于会改写仓库的操作，需要时请直接在终端运行 `./aic_seed train <案例文件>`。

后端把表单参数做白名单校验后转成 `argv`，以 `cwd=仓库根目录` 执行 `./aic_seed <cmd> ...`，逐行把 stdout/stderr 通过 SSE 推给前端，末尾给出真实退出码。

## API（`backend/server.c`，纯 C）

| 接口 | 作用 |
|---|---|
| `GET /api/health` | 内核是否就绪、规则条数 |
| `GET /api/rules` | 只读解析冷记忆规则元数据 |
| `GET /api/commands` | 命令白名单 |
| `POST /api/run` | 执行白名单命令，SSE 流式返回 |
| `POST /api/cancel` | 终止当前命令 |
| `POST /api/window/*` | 窗口拖动 / 缩放 / 最小化 / 最大化 / 关闭（仅本机） |

## 窗口外壳

Firefox 140 ESR + Xfwm4（X11）。`shell/windowctl.c` 用 Motif hints 去掉系统装饰，用 X Shape 对 client 与 frame 应用真实圆角（默认半径 20px，可在 `config.env` 的 `WINDOW_RADIUS` 调整；不是网页矩形裁剪）。

- **拖动 / 缩放**：`windowctl move|resize` 派生独立子进程，用 `XQueryPointer` 轮询指针位置与左键状态，直接写 `XMoveWindow` / `XMoveResizeWindow`。不依赖窗口管理器是否响应 `_NET_WM_MOVERESIZE`（Firefox 页面 mousedown 已持有隐式指针抓取，WM 再抓会失败），也不抢页面输入。
- **最小化 / 最大化 / 关闭**：`XIconifyWindow`、EWMH `_NET_WM_STATE` 切换、`WM_DELETE_WINDOW`。
- **圆角维持**：`windowctl watch` 监视尺寸/父窗口变化并周期重刷遮罩；最大化或缩放后四角仍为圆角。
- **Firefox 侧**：`user.js` 中 `browser.tabs.inTitlebar=0`，避免客户端标题栏在窗口四周留阴影边距挡住 X Shape 圆角；`userChrome.css` 用 `visibility: collapse` 隐藏 Firefox 自身 chrome —— 不能用 `display: none`，否则该版本 Firefox 会停止加载页面。
- 脚本均可由 POSIX `sh`（dash）直接执行。

## 目录

```
webui/
├── backend/server.c      后端 API 服务（C：socket + pthread + fork/exec aic_seed + SSE）
├── frontend/server.c     前端静态文件服务（C）
├── frontend/             页面、样式、脚本、Logo
├── shell/windowctl.c     去系统边框 / X Shape 圆角 / EWMH 窗口控制（C）
├── shell/user.js         Firefox 独立配置模板
├── shell/userChrome.css  Firefox chrome 隐藏样式模板
├── scripts/              build.sh / start.sh / stop.sh / status.sh / install-desktop.sh
└── config.env            端口、窗口尺寸、圆角半径
```

## 协议

GPLv3，见仓库根目录 `LICENSE`。
