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

[English](README.en.md) | 中文 ([简体](README.md), [繁體](README_zh_Hant.md), **文言**) | [日本語](README_ja.md) | [español](README_es.md) | [Deutsch](README_de.md) | [русский](README_ru.md) | [українська](README_uk.md)

## 簡介

以 C 撰規則推演之核。**不恃權重，恃規則**：前提立，結論乃立；缺一前提，則默不言。

規則學自真實源碼與匯編。每得一條，納入自具版本之冷記憶庫，可溯其源，能以一言釋「何故云然」。歸檔用文言。

未成之器，然實能行。

## 狀態

> 版本之說：此 alpha 版標 `0.01.0`，以合構建之器；本意 `0.01`，致敬早期 Linux 內核之號。`0.01.0` 與 `0.01` 同指一發。

- `sh build.sh` 一令編譯並行內置演示，無第三方之倚
- **13 套回歸，4733 則判定，皆 0 不符**，其中 4230 則取自 Linux 7.3，248 則取自 Firefox 145 之 C++ 源碼；另有二自檢：回溯內核 13 條不變量、前後向對拍
- 法則庫 **97 條**，鎖於 `cold_repo/rules/`，每條附來源與支持度。訓練則增之——起點不同（冷庫有無歷史）所學條數略異，是為真學，非定表也
- 指令級審計可用：饋以 x86-64 匯編，能指棧不平衡、callee-saved 暫存器未存即覆蓋、call 點未 16 位元組對齊

<div align="center">

<img src="screens/01_train_all_pass.png" alt="全量回歸輸出" width="880"/>

</div>

## 非為何物

此節重於上。

- **非大模型。** 無權重、無向量檢索、無概率打分。同此輸入，終判每次皆同（探索分支用 `/dev/urandom` 真隨機，然不與判定）。
- **不自自然語言自學。** 規則出自人投餵之結構化案例。不讀一文而自悟，非今之所能。
- **非通用問答。** 唯答庫中所有；無則明言無，不妄造。
- **無感知層。** 不讀圖、不讀語、不接對話。

## 工作原理

**1. 事實為二值。** 一事書為 `主體|謂詞|客體`，附極性：`+1` 謂已知成立，`-1` 謂已知不成立。未錄則不知——不猜，亦不與概率。

**2. 規則為三段。** 數前提推一結論；變量以 `X/Y/Z/W` 佔位，`*` 為通配。前提可為負：`!X|入棧|Y` 謂「已知 X 未入棧」，此非「不知」，乃確知為假。

**3. 類型門禁先於推理。** 每謂詞聲明參數之型，規則裝載時即靜態驗之：型不合者徑判死，不入推理。此層所擋之錯，多於推理層。

**4. 衝突消解護元規則。** 兩規則指相反結論時，先視誰更具體、誰有實證；元規則（記「如何推理」之規則）受護，不許為常規推翻。

**5. 所學規則入冷記憶庫。** `cold_repo/` 自是一 git 倉庫：每重大法則一提交，錯正則加 `error_*` 標。某規則何時學、因何案例、被誰推翻，皆可查。git 不受嵌套倉庫，故打包全庫為 `cold_repo.tar.xz`，隨源碼分發，首次運行自動解壓；已有之冷庫，決不覆蓋。熱記憶在進程，冷記憶在磁碟，重啟即回載。

**6. 收斂閉環防自舉膨脹。** 新候選若與既有法則**同構**，或為既有法則 **θ-包攝**（存在替換，使前者前提盡落後者前提中，結論相同），則拒之入庫——派生之無增資訊。閾值 100 次實證，可以環境變量為 A/B。

**7. 別有一回溯路徑，獨立實現。** 前向鏈者，「自事實出發，推盡其所能」；回溯求解者，「與一目標，問其於何綁定下成立」。二途共享符號表、事實庫、規則庫與類型簽名，然算法各撰一份——唯獨立實現，乃可互校。前向鏈所推每一結論，回溯必能重證，否則一邊誤矣。此對拍為回歸之一部，非一時之檢。

回溯內核析為四層：項／置換／狀態／目標。置換為不變鏈（增一綁定祗生一節點指舊鏈，不複製全表）；狀態者，（置換鏈 + 約束集合）也；目標者，自狀態至惰性解序列之純函數也。出現檢查定為**立即檢查**，`Not` 不與合取易序，以存其義。

## 快速入門

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # 編譯 + 行內置演示
sh train_all.sh      # 13 套回歸，約一兩分鐘
```

需 `gcc`、POSIX `sh`，及 `tar` + `xz`（首次運行自壓縮包還原冷庫用）。`git` 可選——裝之，所學法則有版本歷史；不裝，推理仍行，唯不落版本耳。

## 命令

| 命令 | 作用 |
|---|---|
| `./aic_seed` | 內置演示：自投餵事實至規則固化，全流程 |
| `./aic_seed train <文件>` | 自案例文件訓練（`-` 謂讀標準輸入） |
| `./aic_seed say <主體\|謂詞\|客體> [...]` | 投餵事實，使之以自然語言述其推理 |
| `./aic_seed explain <主體\|謂詞\|客體>` | 釋「何故得此結論」 |
| `./aic_seed report` | 使之報告其所知 |
| `./aic_seed audit <匯編.s> [卷宗目錄]` | 指令級推演：暫存器記帳 → 規則推演 → 判詞 |
| `./aic_seed compress <文本>` | 文言壓縮：複雜因果 → 成語槽（上限 8191 位元組，逾之則報錯，不截斷） |
| `./aic_seed decompress <文本>` | 按需解壓，還原原始因果串（同上 8191 位元組之限） |
| `./aic_seed roundtrip <文本>` | 無損自檢：壓縮而復解，逐位元組比對；有差則退出碼 2 |
| `./aic_seed archive [clean]` | 兩層歸檔：`.tar` 歸檔庫 + `.xz` 壓縮庫 |
| `./aic_seed query <主體\|謂詞\|客體> [n] [事實…]` | 回溯查詢：`X/Y/Z/W` 為變量，`*` 為匿名佔位，`n` 為最多解數 |
| `./aic_seed crosscheck` | 前向鏈與回溯路徑對拍 |
| `./aic_seed logic` | 回溯內核 13 條不變量自檢 |

案例格式見 `train.c` 頂部註釋，示例見 `train_cases.example.txt`。

## WebUI 控制臺

`webui/` 為本機網頁控制臺，司規則推演、事實投餵、審計、文言壓縮，非談天機器人也。所出皆自本機 `./aic_seed`，網頁不綴文、不接大模型。

<div align="center">

<img src="screens/02_webui.png" alt="CausalNode WebUI 控制臺" width="880"/>

</div>

### 啟動

```bash
sh build.sh                 # 可選：以 gcc 編核心 aic_seed（webui 缺之則自裝預編譯之物）
cd webui
sh scripts/start.sh         # 構建或取預編譯 C 服務，起前後端，開自帶 Firefox 無框圓角之窗
sh scripts/status.sh
sh scripts/stop.sh
```

- 前端 `http://127.0.0.1:10010`，後端 API `http://127.0.0.1:10011`，默認唯綁本機回環。端口、窗之尺寸、圓角半徑（`WINDOW_RADIUS=20`）於 `webui/config.env` 調之。
- 後端、靜態服務、X11 窗助皆 C 程序（libc + pthread + libX11/Xext），不須 Python、Node、Java；網頁本體乃 HTML/CSS/JavaScript，由 Firefox 行之。
- `NO_FIREFOX=1 sh scripts/start.sh` 唯起服務；`KIOSK=1` 全屏；暫換端口：`API_PORT=10111 WEB_PORT=10110 sh scripts/start.sh`。

### 自帶預編譯之物（無編譯器亦可）

`webui/prebuilt/linux-x64/` 隨庫備 Linux x86-64 預編譯之物：`aic_seed`、`aic_harvest`、`backend-server`、`frontend-server`、`windowctl`（校驗見 `BUILDINFO.txt`）。`webui/scripts/build.sh` 有 `gcc` 則先自源編之；無之或編敗，則取預編譯之物，並於根目錄缺 `aic_seed` 時補之。欲強用預編譯：`USE_PREBUILT=1 sh scripts/build.sh`。他平臺仍須自編。

### 自帶 Firefox 離線包

`webui/browser/firefox-esr.tar.xz` 藏 Mozilla Firefox 140.15.0esr（Debian 所包，縮約 68 MB，解約 260 MB；授權見 `webui/browser/firefox-esr.copyright.txt`，MPL-2.0 等，說見 `webui/browser/README.md`）。初啟解於 `webui/.runtime/browser/firefox-esr/` 而先用之；`USE_SYSTEM_FIREFOX=1` 可強用系統 Firefox。運行仍須桌面常備之 GTK3、X11 等圖形庫。

### 界面與命令

- 自繪標題欄：按空白處可拖，右上可最小化、最大化、關閉，八邊四角可縮放；四角乃 X Shape 實裁之圓角（默認 20px），非網頁遮罩也。
- 命令：`say`（一至三十二條三元組，`!` 首判假）、`explain`、`report`、`query`（目標、可選最多解數、可選本次前提）、`audit`（庫內彙編檔與可選卷宗目錄，目錄須已存；空則用 `cold_repo/asm_cases`）、`compress`／`decompress`／`roundtrip`（限 8191 位元組）、`crosscheck`、`logic`、`archive [clean]`、`train <案例檔>`（**會寫入 `cold_repo`，提交規則並打錯誤標籤**）。`report`、`crosscheck`、`logic`、`archive` 無需參數。無參之 `./aic_seed` 演示與 `train -`（標準輸入）唯命令行有之。
- API：`GET /api/health`（含 `service: causalnode-webui-c`）、`GET /api/rules`、`GET /api/commands`、`POST /api/run`（SSE 真 stdout/stderr 與退出碼）、`POST /api/cancel`、`POST /api/window/*`（唯本機回環）。
- 窗鈕不應？多是舊服務據 10010/10011。新 `start.sh` 驗服務之身，遇舊 CausalNode 則止而重啟；遇他程則報其 PID 並告以換端口。亦可先 `sh scripts/stop.sh`，再 `start.sh`。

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
├── asm_probe.c        指令級審計：暫存器記帳，判斷付之規則
├── harvest.c          收割器：內核 C 源碼，及 --cpp 下之 C++ 源碼（獨立二進位）
├── cold_repo.tar.xz   冷記憶庫壓縮包：規則 + 完整 git 歷史，首次運行自動解壓
├── cold_repo/rules/   解壓後之法則庫（運行期數據，不入庫），每條附前提/結論/來源/支持度
├── samples/           四份真實匯編：一正，三各含一致命缺陷
├── *_training.txt     訓練案例：ISA、編譯、匯編、內核、Firefox C++、多語言、類型、嚴謹性、ABI
├── docs/              諸語 README、徽誌、截圖
├── build.sh           一鍵編譯 + 演示
└── train_all.sh       全量回歸
```

## 已知之限

書於此，使後來者不必自撞一遍。

- **僅覆蓋二類「可見」之物**：C 源碼之結構（alloc/free、鎖配對、非空檢查）與 x86-64 匯編之棧與暫存器。非靜態分析器，不作跨過程分析。
- **審計只認 AT&T 語法之 64 位暫存器名**，僅覆蓋三類缺陷（棧不平衡、callee-saved 未存即覆蓋、call 點未對齊）。跨函數調用與 xmm 不跟。怪寫法或致漏診——漏診非誤判。
- **判斷悉出於規則，非硬編碼。** 刪 `cold_repo/rules/R_ABI_*.rule`，審計者惟記帳，不復判死。此為特性，亦其可驗之由。
- **收斂閾值 100 乃經驗之值。** 非推導所得之最優。
- **文言層為模板生成，非創作。** 保措辭可復現、可逐字返於規則三元組，不保文采。

## 協議

GPLv3，全文見 [`LICENSE`](../LICENSE)。英文聲明為具法律效力之正式文本，本中文說明僅為便利閱讀；若與英文原文有歧義，以英文原文為準。

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0

Additional terms and conditions apply to the Program's original works; see
[`LICENSE-ADDENDUM`](../LICENSE-ADDENDUM) for the binding English text.

Bundled third-party components (Mozilla Firefox ESR under MPL-2.0, Git under
GPLv2, and system X11 libraries) are not owned by the CausalNode author and
are not covered by the addendum; each keeps its own license and all notices
are preserved in full. Trademarks are the property of their respective owners;
no endorsement is implied.

## 聯絡

- 郵箱：wh_12_sail@outlook.com
- QQ：784968803
- B 站：[wh_12_sail](https://space.bilibili.com/3632301611157958)

一人不能竟，數人可也。有所缺、有判誤，皆歡迎聯絡。
