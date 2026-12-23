<!--
CausalNode - Rule-based inference kernel
Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
Additional terms and conditions apply; see LICENSE-ADDENDUM.
Version: 0.01.0

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <https://www.gnu.org/licenses/>.

------------------------------------------------------------------
中文说明：本文件是 CausalNode 规则推演内核的一部分，采用 GPLv3 授权。
上述英文声明为具有法律效力的正式文本，本段中文仅为便利阅读，
如与英文原文存在歧义，以英文原文为准。
------------------------------------------------------------------
-->

<div align="center">

<img src="logo.png" alt="CausalNode Logo" width="64"/>

</div>

<h1 align="center">CausalNode</h1>

<div align="center">

[![GitHub](https://img.shields.io/badge/GitHub-repo-blue?style=flat-square&logo=github)](https://github.com/wh12sail/CausalNode)

[![QQ](https://img.shields.io/badge/QQ-784968803-gray?style=flat-square&logo=qq)](https://qm.qq.com/q/WVMYrpiVWK)
[![Email](https://img.shields.io/badge/Email-contact-gray?style=flat-square&logo=gmail)](mailto:wh_12_sail@outlook.com)
[![Bilibili](https://img.shields.io/badge/Bilibili-wh_12_sail-gray?style=flat-square&logo=bilibili)](https://space.bilibili.com/3632301611157958)

</div>

---

[English](README.en.md) | **中文** (**简体**, [繁體](README_zh_Hant.md), [文言](README_lzh.md)) | [日本語](README_ja.md) | [español](README_es.md) | [Deutsch](README_de.md) | [русский](README_ru.md) | [українська](README_uk.md)

## 简介

一个用 C 写的规则推演内核。**它不靠权重，靠规则**：前提成立，结论才成立；缺一条前提，它就不说话。

规则是从真实源码和汇编里学来的，学到的每一条都落进自带版本管理的冷记忆库，能回溯到出处，也能用一句话讲清“凭什么这么说”。归档用文言。

半成品，但它是真的在跑。

## 状态

> 版本说明：这个 alpha 版本标记为 `0.01.0` 是为了兼容构建工具；项目本意是 `0.01`，致敬早期 Linux 内核的版本号。`0.01.0` 与 `0.01` 指同一次发布。

- `sh build.sh` 一条命令编译并跑通内置演示，无第三方依赖
- **13 套回归、4733 个判定案例，全部 0 不符**，其中 4230 例来自 Linux 7.3、248 例来自 Firefox 145 的 C++ 源码；另有回溯内核 13 条不变量与前后向对拍两项自检
- 法则库 **97 条**，锁在 `cold_repo/rules/`，每条带来源与支持度。跑训练会往上加——起点不同（冷库有无历史）学到的条数会略有差异，这是它真在学，不是固定表
- 指令级审计可用：喂一段 x86-64 汇编，指出栈不平衡、callee-saved 寄存器未存就覆盖、call 点未 16 字节对齐
- `webui/` 自带本机 Web 控制台：纯 C 前后端与 X11 无边框圆角窗口助手，随仓库附带预编译产物与 Firefox 离线包，无 Python/Node/Java 依赖（见下文「WebUI 控制台」）

<div align="center">

<img src="screens/01_train_all_pass.png" alt="全量回归输出" width="880"/>

</div>

## 它不是什么

这一节比上面重要。

- **不是大模型。** 没有权重、没有向量检索、没有概率打分。同一份输入，终判结论每次都一样（探索分支用 `/dev/urandom` 真随机，但不参与判定）。
- **不从自然语言自学。** 规则来自人投喂的结构化案例。它不会读一篇文章然后“领悟”，那不是它现在的能力。
- **不是通用问答。** 只答规则库里有的；没有就明说没有，不编。
- **没有感知层。** 不读图、不读语音、不接对话。

## 工作原理

**1. 事实是二值的。** 一条事实写成 `主体|谓词|客体`，带极性：`+1` 已知成立，`-1` 已知不成立。没记下就是不知道——不猜，也不给概率。

**2. 规则是三段式。** 若干前提推出一个结论，变量用 `X/Y/Z/W` 占位，`*` 为通配。前提可以是否定的：`!X|入栈|Y` 表示“已知 X 没有入栈”，这不是“不知道”，是确知为假。

**3. 类型门禁先于推理。** 每个谓词声明了参数类型，规则在装载时就做静态检查：类型不匹配的规则直接判死，不进入推理。这一层挡掉的错误比推理层多。

**4. 冲突消解保护元规则。** 当两条规则指向相反结论，先看谁更具体、谁有实证；元规则（记录“该怎么推理”的规则）受保护，不允许被普通规则推翻。

**5. 学到的规则进冷记忆库。** `cold_repo/` 本身是一个 git 仓库：每条重大法则提交一次，错误修正打一个 `error_*` 标签。哪条规则什么时候学的、因为哪个案例、被谁推翻过，都能查。git 不接受嵌套仓库，所以整库打包成 `cold_repo.tar.xz` 随源码分发，首次运行自动解压；已经存在的冷库绝不覆盖。热记忆在进程里，冷记忆在磁盘上，重启即回载。

**6. 收敛闭环防自举膨胀。** 新候选如果与既有法则**同构**，或被既有法则 **θ-包摄**（存在替换使前者前提全落在后者前提里、结论相同），就拒绝入库——派生它不增加任何信息。阈值 100 次实证，可用环境变量做 A/B。

**7. 还有一条回溯路径，独立实现。** 前向链是“从事实出发，把所有能推的都推出来”；回溯求解是“给定一个目标，问它在哪些绑定下成立”。两条路径共享符号表、事实库、规则库和类型签名，但算法各写一份——独立实现才能互为对照。前向链推出的每一条结论，回溯都必须能重证一遍，否则就是其中一边错了。这条对拍是回归的一部分，不是一次性检查。

回溯内核按 `项 / 置换 / 状态 / 目标` 四层拆开：置换是不可变链（新增绑定只产生一个节点指向旧链，不复制整张表），状态是（置换链 + 约束集合），目标是从状态到惰性解序列的纯函数。出现检查固定为**立即检查**，`Not` 通过与合取不重排来保证语义。

## 快速开始

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # 编译 + 跑内置演示
sh train_all.sh      # 13 套回归，约一两分钟
```

需要 `gcc`、POSIX `sh`，以及 `tar` + `xz`（首次运行从压缩包还原冷库用）。`git` 可选——装了，学到的法则就有版本历史；没装，推理照样跑，只是不落版本。

## 命令

| 命令 | 作用 |
|---|---|
| `./aic_seed` | 内置演示：从投喂事实到规则固化，全流程 |
| `./aic_seed train <文件>` | 从案例文件训练（`-` 表示读标准输入） |
| `./aic_seed say <主体\|谓词\|客体> [...]` | 投喂事实，让它用自然语言讲出推理 |
| `./aic_seed explain <主体\|谓词\|客体>` | 解释“凭什么能得出这个结论” |
| `./aic_seed report` | 让它报告自己知道什么 |
| `./aic_seed audit <汇编.s> [卷宗目录]` | 指令级推演：寄存器记账 → 规则推演 → 判词 |
| `./aic_seed compress <文本>` | 文言压缩：复杂因果 → 成语槽（上限 8191 字节，超了报错而不是截断） |
| `./aic_seed decompress <文本>` | 按需解压，还原原始因果串（同样 8191 字节上限） |
| `./aic_seed roundtrip <文本>` | 无损自检：压缩再解压，逐字节比对；有偏差时退出码 2 |
| `./aic_seed archive [clean]` | 两层归档：`.tar` 归档库 + `.xz` 压缩库 |
| `./aic_seed query <主体\|谓词\|客体> [n] [事实…]` | 回溯查询：`X/Y/Z/W` 为变量，`*` 匿名占位，`n` 为最多解数 |
| `./aic_seed crosscheck` | 前向链与回溯路径对拍 |
| `./aic_seed logic` | 回溯内核 13 条不变量自检 |

案例格式见 `train.c` 顶部注释，示例见 `train_cases.example.txt`。

## WebUI 控制台

`webui/` 提供一个本地 Web 控制台：面向规则推演 / 事实投喂 / 审计 / 文言压缩，不是聊天机器人。所有输出都来自本机 `./aic_seed`，页面不生成任何文本、不接大模型。

<div align="center">

<img src="screens/02_webui.png" alt="CausalNode WebUI 控制台" width="880"/>

</div>

### 启动

```bash
sh build.sh                 # 可选：用 gcc 编译内核 aic_seed（webui 缺失时也会自动安装预编译产物）
cd webui
sh scripts/start.sh         # 构建/使用预编译 C 服务，启动前后端并打开自带 Firefox 无边框圆角窗口
sh scripts/status.sh        # 查看状态
sh scripts/stop.sh          # 关闭窗口与服务
```

- 前端 `http://127.0.0.1:10010`，后端 API `http://127.0.0.1:10011`，默认只绑定回环地址；端口、窗口尺寸、圆角半径 `WINDOW_RADIUS=20` 在 `webui/config.env` 调整。
- 后端、前端静态服务与 X11 窗口助手全是 C 程序（libc + pthread + libX11/Xext），不需要 Python、Node 或 Java；页面本身是 HTML/CSS/JavaScript，由 Firefox 运行。
- `NO_FIREFOX=1 sh scripts/start.sh` 只启动服务；`KIOSK=1` 全屏；`FIREFOX_BIN=/path/to/firefox` 指定浏览器；临时换端口用 `API_PORT=10111 WEB_PORT=10110 sh scripts/start.sh`。

### 自带预编译产物（不装编译器也能跑）

`webui/prebuilt/linux-x64/` 随仓库提供 Linux x86-64 预编译产物：`aic_seed`、`aic_harvest`、`backend-server`、`frontend-server`、`windowctl`，校验值见同目录 `BUILDINFO.txt`。

- `sh scripts/start.sh` 会调用 `webui/scripts/build.sh`：有 `gcc` 时优先从源码编译；没有 `gcc` 或编译失败时自动改用预编译产物，并在根目录缺少 `aic_seed` 时把它装好。
- 强制只用预编译产物：`USE_PREBUILT=1 sh scripts/build.sh`。非 Linux x86-64 平台仍需自行编译。

### 自带 Firefox 离线包

`webui/browser/firefox-esr.tar.xz` 打包了 Mozilla Firefox 140.15.0esr（Debian 打包，约 68 MB 压缩 / 260 MB 解压；许可见 `webui/browser/firefox-esr.copyright.txt`，MPL-2.0 等，说明见 `webui/browser/README.md`）。首次 `start.sh` 会把它解压到 `webui/.runtime/browser/firefox-esr/` 并优先使用，不依赖系统安装的 Firefox；`USE_SYSTEM_FIREFOX=1` 可强制改用系统 Firefox。运行时仍需桌面 Linux 通常已有的 GTK3、X11 等基础图形库。

### 界面与命令

- **自绘标题栏**：空白处按住拖动，右上角最小化 / 最大化 / 关闭，窗口八边与四角可缩放；四角是 X Shape 裁出的真实圆角（默认 20px，非网页矩形裁剪）。
- **三栏布局**：左侧命令面板（含最近执行记录，仅存本机 localStorage）；中间事实投喂、命令参数表单与内核输出；右侧冷记忆规则库（只读解析 `cold_repo/rules/*.rule` 的来源、支持度、证据、反例，可搜索）。
- 输入项与 `./aic_seed` 参数一一对应：

| 命令 | 表单输入 |
|---|---|
| `say` | 多行三元组（1–32 条，`!` 前缀表示判假） |
| `explain` | 结论三元组 |
| `query` | 目标三元组、最多解数（可选）、本次前提（多行，可选） |
| `audit` | 仓库内汇编文件、卷宗目录（可选，目录需已存在；留空用内核默认 `cold_repo/asm_cases`） |
| `compress` / `decompress` / `roundtrip` | 文本（内核限制 8191 字节） |
| `archive` | 填 `clean` 归档后清理旧分片，留空只归档 |
| `train` | 仓库内案例文件路径（如 `train_cases.example.txt`）；**会向 `cold_repo` 写入并提交规则、打错误标签** |
| `report` / `crosscheck` / `logic` | 无参数，直接执行 |

无参 `./aic_seed` 内置演示未放进网页（需要时在终端运行）。`train -`（标准输入）也不支持，只能填写仓库内已存在的案例文件。

### API（`webui/backend/server.c`，纯 C）

| 接口 | 作用 |
|---|---|
| `GET /api/health` | 内核是否就绪、规则条数、服务身份 `service: causalnode-webui-c` |
| `GET /api/rules` | 只读解析冷记忆规则元数据 |
| `GET /api/commands` | 命令白名单 |
| `POST /api/run` | 白名单校验后执行 `./aic_seed`，SSE 逐行返回真实 stdout/stderr 与退出码 |
| `POST /api/cancel` | 终止当前命令 |
| `POST /api/window/*` | 窗口拖动 / 缩放 / 最小化 / 最大化 / 关闭（仅本机回环） |

### 窗口外壳

`webui/shell/windowctl.c`（C，libX11 + libXext）用 Motif hints 去掉系统标题栏与边框，用 X Shape 对 client 及父 frame 逐行矩形逼近真实圆角；拖动 / 缩放由子进程轮询 `XQueryPointer` 后直接 `XMoveWindow` / `XMoveResizeWindow`，不依赖窗口管理器是否响应 `_NET_WM_MOVERESIZE`；最小化 / 最大化 / 关闭分别用 `XIconifyWindow`、EWMH `_NET_WM_STATE`、`WM_DELETE_WINDOW`。`windowctl watch` 监视尺寸变化并重刷遮罩，最大化或缩放后四角仍保持圆角。Firefox 侧 `user.js` 设 `browser.tabs.inTitlebar=0` 避免 CSD 阴影边距挡住圆角，`userChrome.css` 用 `visibility: collapse` 隐藏标签栏/地址栏（用 `display: none` 会让该版本 Firefox 停止加载页面）。

### 排查：窗口按钮点了没反应？

通常是有旧版服务占着 10010/10011。旧演示后端的 `/api/health` 是 `"mode":"demo"`，没有 `/api/window/*`，请求会 404。新版 `start.sh` 会校验服务身份（`service: causalnode-webui-c` 与 `Server: CausalNodeWebUI`）：端口被旧版 `server.py` / 旧 C 服务占用时自动停止并重启，被其它进程占用时报错并给出换端口命令。也可以手动 `ss -ltnp | grep -E ':(10010|10011)'` 找到 PID 后 `kill`，或直接 `sh scripts/stop.sh` 再 `start.sh`。

## 目录结构

```
.
├── aic.h              公共类型与常量
├── main.c             命令行入口
├── engine.c           推演引擎：合一、类型门禁、冲突消解、收敛判据（前向）
├── logic.c            回溯求解内核：项、置换链、状态、目标、惰性流（与前向并列）
├── types.c            类型系统与谓词签名
├── memory.c           热记忆：符号、事实、规则、轨迹
├── git_store.c        冷记忆：规则落盘与版本管理
├── nlg.c              自然语言层：文言铭文 + 白文
├── train.c            案例训练器
├── guard.c            防自毁门禁
├── arena.c            对象池
├── asm_probe.c        指令级审计：寄存器记账，判断交给规则
├── harvest.c          收割器：内核 C 源码，以及 --cpp 下的 C++ 源码（独立二进制）
├── cold_repo.tar.xz   冷记忆库压缩包：规则 + 完整 git 历史，首次运行自动解压
├── cold_repo/rules/   解压后的法则库（运行期数据，不入库），每条带前提/结论/来源/支持度
├── samples/           四份真实汇编：一份正确，三份各带一处致命缺陷
├── *_training.txt     训练案例：ISA、编译、汇编、内核、Firefox C++、多语言、类型、严谨性、ABI
├── docs/              多语言 README、Logo、截图
├── webui/             WebUI 控制台：C 前后端、X11 窗口助手、自带 Firefox 离线包与预编译产物
├── build.sh           一键编译 + 演示
└── train_all.sh       全量回归
```

## 已知边界

写在这里，是为了让后来的人不用自己撞一遍。

- **只覆盖两类“看得见”的东西**：C 源码的结构（alloc/free、lock 配对、非空检查）和 x86-64 汇编的栈与寄存器。不是静态分析器，不做跨过程分析。
- **审计只认 AT&T 语法的 64 位寄存器名**，只覆盖三类缺陷（栈不平衡、callee-saved 未存即覆盖、call 点未对齐）。跨函数调用和 xmm 不跟踪。给怪写法可能漏诊——漏诊不是误判。
- **判断全部来自规则，不是硬编码。** 删掉 `cold_repo/rules/R_ABI_*.rule`，审计器只会记账、不会判死。这是特性，也是它能被检验的原因。
- **收敛阈值 100 是经验值。** 不是推导出来的最优解。
- **文言层是模板生成，不是创作。** 它保证措辞可复现、可逐字回到规则三元组，不保证文采。

## 协议

GPLv3，全文见 [`LICENSE`](../LICENSE)。英文声明为具有法律效力的正式文本，本中文说明仅为便利阅读；如与英文原文存在歧义，以英文原文为准。

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0

Additional terms and conditions apply to the Program's original works; see
[`LICENSE-ADDENDUM`](../LICENSE-ADDENDUM) for the binding English text.

Bundled third-party components (Mozilla Firefox ESR under MPL-2.0, Git under
GPLv2, and system X11 libraries) are not owned by the CausalNode author and
are not covered by the addendum; each keeps its own license and all notices
are preserved in full. Trademarks are the property of their respective owners;
no endorsement is implied.

## 联系方式

- 邮箱：wh_12_sail@outlook.com
- QQ：784968803
- B 站：[wh_12_sail](https://space.bilibili.com/3632301611157958)

一个人做不完，多个人可以。缺什么、哪条判错，都欢迎联系。
