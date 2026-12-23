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

[English](README.en.md) | 中文 ([简体](README.md), **繁體**, [文言](README_lzh.md)) | [日本語](README_ja.md) | [español](README_es.md) | [Deutsch](README_de.md) | [русский](README_ru.md) | [українська](README_uk.md)

## 簡介

一個用 C 寫的規則推演內核。**它不靠權重，靠規則**：前提成立，結論才成立；缺一條前提，它就不說話。

規則是從真實源碼和匯編裡學來的，學到的每一條都落進自帶版本管理的冷記憶庫，能追溯到出處，也能用一句話講清「憑什麼這麼說」。歸檔用文言。

半成品，但它是真的在跑。

## 狀態

> 版本說明：這個 alpha 版本標記為 `0.01.0` 是為了兼容構建工具；項目本意是 `0.01`，致敬早期 Linux 內核的版本號。`0.01.0` 與 `0.01` 指同一次發布。

- `sh build.sh` 一條命令編譯並跑通內置演示，無第三方依賴
- **13 套回歸、4733 個判定案例，全部 0 不符**，其中 4230 例來自 Linux 7.3、248 例來自 Firefox 145 的 C++ 源碼；另有回溯內核 13 條不變量與前後向對拍兩項自檢
- 法則庫 **97 條**，鎖在 `cold_repo/rules/`，每條帶來源與支持度。跑訓練會往上加——起點不同（冷庫有無歷史）學到的條數會略有差異，這是它真在學，不是固定表
- 指令級審計可用：餵一段 x86-64 匯編，指出棧不平衡、callee-saved 暫存器未存就覆蓋、call 點未 16 位元組對齊

<div align="center">

<img src="screens/01_train_all_pass.png" alt="全量回歸輸出" width="880"/>

</div>

## 它不是什麼

這一節比上面重要。

- **不是大模型。** 沒有權重、沒有向量檢索、沒有概率打分。同一份輸入，終判結論每次都一樣（探索分支用 `/dev/urandom` 真隨機，但不參與判定）。
- **不從自然語言自學。** 規則來自人投餵的結構化案例。它不會讀一篇文章然後「領悟」，那不是它現在的能力。
- **不是通用問答。** 只答規則庫裡有的；沒有就明說沒有，不編。
- **沒有感知層。** 不讀圖、不讀語音、不接對話。

## 工作原理

**1. 事實是二值的。** 一條事實寫成 `主體|謂詞|客體`，帶極性：`+1` 已知成立，`-1` 已知不成立。沒記下就是不知道——不猜，也不給概率。

**2. 規則是三段式。** 若干前提推出一個結論，變量用 `X/Y/Z/W` 佔位，`*` 為通配。前提可以是否定的：`!X|入棧|Y` 表示「已知 X 沒有入棧」，這不是「不知道」，是確知為假。

**3. 類型門禁先於推理。** 每個謂詞聲明了參數類型，規則在裝載時就做靜態檢查：類型不匹配的規則直接判死，不進入推理。這一層擋掉的錯誤比推理層多。

**4. 衝突消解保護元規則。** 當兩條規則指向相反結論，先看誰更具體、誰有實證；元規則（記錄「該怎麼推理」的規則）受保護，不允許被普通規則推翻。

**5. 學到的規則進冷記憶庫。** `cold_repo/` 本身是一個 git 倉庫：每條重大法則提交一次，錯誤修正打一個 `error_*` 標籤。哪條規則什麼時候學的、因為哪個案例、被誰推翻過，都能查。git 不接受嵌套倉庫，所以整庫打包成 `cold_repo.tar.xz` 隨源碼分發，首次運行自動解壓；已經存在的冷庫絕不覆蓋。熱記憶在進程裡，冷記憶在磁碟上，重啟即回載。

**6. 收斂閉環防自舉膨脹。** 新候選如果與既有法則**同構**，或被既有法則 **θ-包攝**（存在替換使前者前提全落在後者前提裡、結論相同），就拒絕入庫——派生它不增加任何資訊。閾值 100 次實證，可用環境變量做 A/B。

**7. 還有一條回溯路徑，獨立實現。** 前向鏈是「從事實出發，把所有能推的都推出來」；回溯求解是「給定一個目標，問它在哪些綁定下成立」。兩條路徑共享符號表、事實庫、規則庫和類型簽名，但算法各寫一份——獨立實現才能互為對照。前向鏈推出的每一條結論，回溯都必須能重證一遍，否則就是其中一邊錯了。這條對拍是回歸的一部分，不是一次性檢查。

回溯內核按 `項 / 置換 / 狀態 / 目標` 四層拆開：置換是不可變鏈（新增綁定只產生一個節點指向舊鏈，不複製整張表），狀態是（置換鏈 + 約束集合），目標是從狀態到惰性解序列的純函數。出現檢查固定為**立即檢查**，`Not` 通過與合取不重排來保證語義。

## 快速開始

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # 編譯 + 跑內置演示
sh train_all.sh      # 13 套回歸，約一兩分鐘
```

需要 `gcc`、POSIX `sh`，以及 `tar` + `xz`（首次運行從壓縮包還原冷庫用）。`git` 可選——裝了，學到的法則就有版本歷史；沒裝，推理照樣跑，只是不落版本。

## 命令

| 命令 | 作用 |
|---|---|
| `./aic_seed` | 內置演示：從投餵事實到規則固化，全流程 |
| `./aic_seed train <文件>` | 從案例文件訓練（`-` 表示讀標準輸入） |
| `./aic_seed say <主體\|謂詞\|客體> [...]` | 投餵事實，讓它用自然語言講出推理 |
| `./aic_seed explain <主體\|謂詞\|客體>` | 解釋「憑什麼能得出這個結論」 |
| `./aic_seed report` | 讓它報告自己知道什麼 |
| `./aic_seed audit <匯編.s> [卷宗目錄]` | 指令級推演：暫存器記帳 → 規則推演 → 判詞 |
| `./aic_seed compress <文本>` | 文言壓縮：複雜因果 → 成語槽（上限 8191 位元組，超了報錯而不是截斷） |
| `./aic_seed decompress <文本>` | 按需解壓，還原原始因果串（同樣 8191 位元組上限） |
| `./aic_seed roundtrip <文本>` | 無損自檢：壓縮再解壓，逐位元組比對；有偏差時退出碼 2 |
| `./aic_seed archive [clean]` | 兩層歸檔：`.tar` 歸檔庫 + `.xz` 壓縮庫 |
| `./aic_seed query <主體\|謂詞\|客體> [n] [事實…]` | 回溯查詢：`X/Y/Z/W` 為變量，`*` 匿名佔位，`n` 為最多解數 |
| `./aic_seed crosscheck` | 前向鏈與回溯路徑對拍 |
| `./aic_seed logic` | 回溯內核 13 條不變量自檢 |

案例格式見 `train.c` 頂部註釋，示例見 `train_cases.example.txt`。

## WebUI 控制台

`webui/` 提供本機 Web 控制台：規則推演、事實投餵、審計與文言壓縮，不是聊天機器人。所有輸出都來自本機 `./aic_seed`，頁面不生成文字、不接大模型。

<div align="center">

<img src="screens/02_webui.png" alt="CausalNode WebUI 控制台" width="880"/>

</div>

### 啟動

```bash
sh build.sh                 # 選用：用 gcc 編譯核心 aic_seed（webui 缺少時也會自動安裝預編譯產物）
cd webui
sh scripts/start.sh         # 建置/使用預編譯 C 服務，啟動前後端並開啟自帶 Firefox 無邊框圓角視窗
sh scripts/status.sh
sh scripts/stop.sh
```

- 前端 `http://127.0.0.1:10010`，後端 API `http://127.0.0.1:10011`，預設只綁定回環位址；連接埠、視窗尺寸與圓角半徑 `WINDOW_RADIUS=20` 在 `webui/config.env` 調整。
- 後端、靜態服務與 X11 視窗助手皆為 C 程式（libc + pthread + libX11/Xext），不需要 Python、Node 或 Java；頁面本身是 HTML/CSS/JavaScript，由 Firefox 執行。
- `NO_FIREFOX=1 sh scripts/start.sh` 只啟動服務；`KIOSK=1` 全螢幕；臨時換埠 `API_PORT=10111 WEB_PORT=10110 sh scripts/start.sh`。

### 自帶預編譯產物（沒有編譯器也能跑）

`webui/prebuilt/linux-x64/` 隨倉庫提供 Linux x86-64 預編譯產物：`aic_seed`、`aic_harvest`、`backend-server`、`frontend-server`、`windowctl`（校驗值見 `BUILDINFO.txt`）。`webui/scripts/build.sh` 有 `gcc` 時優先從原始碼編譯；沒有 `gcc` 或編譯失敗時自動改用預編譯產物，並在根目錄缺少 `aic_seed` 時自動安裝。強制只用預編譯產物：`USE_PREBUILT=1 sh scripts/build.sh`。其他平台仍需自行編譯。

### 自帶 Firefox 離線包

`webui/browser/firefox-esr.tar.xz` 打包了 Mozilla Firefox 140.15.0esr（Debian 打包，約 68 MB 壓縮 / 260 MB 解壓；授權見 `webui/browser/firefox-esr.copyright.txt`，MPL-2.0 等，說明見 `webui/browser/README.md`）。首次啟動會解壓到 `webui/.runtime/browser/firefox-esr/` 並優先使用；`USE_SYSTEM_FIREFOX=1` 可強制改用系統 Firefox。執行仍需桌面 Linux 一般已有的 GTK3、X11 等基礎圖形庫。

### 介面與命令

- 自繪標題列：空白處按住拖動，右側最小化 / 最大化 / 關閉，八邊與四角可縮放；四角是 X Shape 裁出的真實圓角（預設 20px），不是網頁遮罩。
- 命令：`say`（1–32 條三元組，`!` 前綴判假）、`explain`、`report`、`query`（目標、可選最多解數、可選本次前提）、`audit`（倉庫內彙編檔與可選卷宗目錄，目錄需已存在；留空用 `cold_repo/asm_cases`）、`compress` / `decompress` / `roundtrip`（8191 位元組上限）、`crosscheck`、`logic`、`archive [clean]`、`train <案例檔>`（**會寫入 `cold_repo` 並提交規則、錯誤標籤**）。`report`、`crosscheck`、`logic`、`archive` 無需參數。無參 `./aic_seed` 演示與 `train -`（標準輸入）僅限終端。
- API：`GET /api/health`（含 `service: causalnode-webui-c`）、`GET /api/rules`、`GET /api/commands`、`POST /api/run`（SSE 真實 stdout/stderr 與退出碼）、`POST /api/cancel`、`POST /api/window/*`（僅回環）。
- 視窗按鈕沒反應？通常是舊服務佔著 10010/10011。新版 `start.sh` 會校驗服務身分並清理舊 CausalNode 行程，否則印出佔用 PID 並提示換埠；也可先 `sh scripts/stop.sh` 再 `start.sh`。

## 目錄結構

```
.
├── aic.h              公共類型與常量
├── main.c             命令行入口
├── engine.c           推演引擎：合一、類型門禁、衝突消解、收斂判據（前向）
├── logic.c            回溯求解內核：項、置換鏈、狀態、目標、惰性流（與前向並列）
├── types.c            類型系統與謂詞簽名
├── memory.c           熱記憶：符號、事實、規則、軌跡
├── git_store.c        冷記憶：規則落盤與版本管理
├── nlg.c              自然語言層：文言銘文 + 白文
├── train.c            案例訓練器
├── guard.c            防自毀門禁
├── arena.c            對象池
├── asm_probe.c        指令級審計：暫存器記帳，判斷交給規則
├── harvest.c          收割器：內核 C 源碼，以及 --cpp 下的 C++ 源碼（獨立二進位）
├── cold_repo.tar.xz   冷記憶庫壓縮包：規則 + 完整 git 歷史，首次運行自動解壓
├── cold_repo/rules/   解壓後的法則庫（運行期數據，不入庫），每條帶前提/結論/來源/支持度
├── samples/           四份真實匯編：一份正確，三份各帶一處致命缺陷
├── *_training.txt     訓練案例：ISA、編譯、匯編、內核、Firefox C++、多語言、類型、嚴謹性、ABI
├── docs/              多語言 README、Logo、截圖
├── build.sh           一鍵編譯 + 演示
└── train_all.sh       全量回歸
```

## 已知邊界

寫在這裡，是為了讓後來的人不用自己撞一遍。

- **只覆蓋兩類「看得見」的東西**：C 源碼的結構（alloc/free、鎖配對、非空檢查）和 x86-64 匯編的棧與暫存器。不是靜態分析器，不做跨過程分析。
- **審計只認 AT&T 語法的 64 位暫存器名**，只覆蓋三類缺陷（棧不平衡、callee-saved 未存即覆蓋、call 點未對齊）。跨函數調用和 xmm 不跟蹤。給怪寫法可能漏診——漏診不是誤判。
- **判斷全部來自規則，不是硬編碼。** 刪掉 `cold_repo/rules/R_ABI_*.rule`，審計器只會記帳、不會判死。這是特性，也是它能被檢驗的原因。
- **收斂閾值 100 是經驗值。** 不是推導出來的最優解。
- **文言層是模板生成，不是創作。** 它保證措辭可復現、可逐字回到規則三元組，不保證文采。

## 協議

GPLv3，全文見 [`LICENSE`](../LICENSE)。英文聲明為具有法律效力的正式文本，本中文說明僅為便利閱讀；如與英文原文存在歧義，以英文原文為準。

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0

Additional terms and conditions apply to the Program's original works; see
[`LICENSE-ADDENDUM`](../LICENSE-ADDENDUM) for the binding English text.

Bundled third-party components (Mozilla Firefox ESR under MPL-2.0, Git under
GPLv2, and system X11 libraries) are not owned by the CausalNode author and
are not covered by the addendum; each keeps its own license and all notices
are preserved in full. Trademarks are the property of their respective owners;
no endorsement is implied.

## 聯絡方式

- 郵箱：wh_12_sail@outlook.com
- QQ：784968803
- B 站：[wh_12_sail](https://space.bilibili.com/3632301611157958)

一個人做不完，多個人可以。缺什麼、哪條判錯，都歡迎聯絡。
