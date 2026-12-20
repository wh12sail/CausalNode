<!--
CausalNode WebUI - 规则推演控制台
Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CausalNode WebUI · 规则推演控制台

本地控制台，不是聊天机器人。所有输出都来自本机 `./aic_seed`，后端不生成任何文本、不使用演示模板、不接大模型。

## 启动

```bash
cd /home/kali/Desktop/1234/Wh_12
sh build.sh                 # 若 aic_seed 尚未编译
cd webui
sh scripts/start.sh         # 启动前后端并打开 Firefox 无边框窗口
sh scripts/status.sh        # 查看状态
sh scripts/stop.sh          # 关闭
```

- 前端页面：`http://127.0.0.1:10010`
- 后端 API：`http://127.0.0.1:10011`
- 默认只绑定 `127.0.0.1`

## 界面

- **自绘标题栏**：拖动空白处移动窗口；右侧最小化 / 最大化 / 关闭；窗口八条边缘可缩放。
- **左侧命令面板**：按推演 / 回溯 / 审计 / 文言 / 维护分组，对应 `aic_seed` 的真实子命令。
- **中间工作区**：事实投喂（`主体|谓词|客体`，`!` 前缀判假）、命令参数表单、终端风格输出。
- **右侧知识侧栏**：读取 `cold_repo/rules/*.rule`，展示规则来源、支持度、证据与反例计数。

## 命令

`say` / `explain` / `report` / `query` / `audit` / `compress` / `decompress` / `roundtrip` / `crosscheck` / `logic` / `archive`。

后端把表单参数做白名单校验后转成 `argv`，以 `cwd=仓库根目录` 执行 `./aic_seed <cmd> ...`，逐行把 stdout/stderr 通过 SSE 推给前端，末尾给出真实退出码。

## API

| 接口 | 作用 |
|---|---|
| `GET /api/health` | 内核是否就绪、规则条数 |
| `GET /api/rules` | 只读解析冷记忆规则元数据 |
| `GET /api/commands` | 命令白名单 |
| `POST /api/run` | 执行白名单命令，SSE 流式返回 |
| `POST /api/cancel` | 终止当前命令 |
| `POST /api/window/*` | 窗口拖动 / 缩放 / 最小化 / 最大化 / 关闭（仅本机） |

## 窗口外壳

Firefox 140 ESR + Xfwm4（X11）。`shell/windowctl.c` 用 Motif hints 去掉系统装饰，用 X Shape 对 client 与 frame 应用真实圆角（不靠网页矩形裁剪），用 EWMH 处理拖动 / 缩放 / 最小化 / 最大化 / 关闭。`shell/userChrome.css` 用 `visibility: collapse` 隐藏 Firefox 自身 chrome —— 注意不能用 `display: none`，否则该版本 Firefox 会停止加载页面。

## 协议

GPLv3，见仓库根目录 `LICENSE`。
