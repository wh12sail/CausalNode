<div align="center">
    <img src="logo.png" alt="CausalNode Logo" width="88"/>
</div>

<h1 align="center">CausalNode</h1>

<div align="center">

[![License](https://img.shields.io/badge/License-GPLv3-blue?style=flat-square)](../LICENSE)
[![Language](https://img.shields.io/badge/Written%20in-C-blue?style=flat-square)](https://github.com/wh12sail/CausalNode)
[![Version](https://img.shields.io/badge/version-0.01.0-orange?style=flat-square)](https://github.com/wh12sail/CausalNode/releases)
[![Regression](https://img.shields.io/badge/regression-4733%20cases%2F0%20mismatch-green?style=flat-square)](../train_all.sh)
[![GitHub](https://img.shields.io/badge/GitHub-repo-blue?style=flat-square&logo=github)](https://github.com/wh12sail/CausalNode)
[![Email](https://img.shields.io/badge/Email-contact-gray?style=flat-square&logo=gmail)](mailto:wh_12_sail@outlook.com)
![QQ](https://img.shields.io/badge/QQ-784968803-gray?style=flat-square&logo=qq)

</div>

---

[English](README.en.md) | 中文 ([简体](README.md), **繁體**, [文言](README_lzh.md)) | [日本語](README_ja.md) | [español](README_es.md) | [Deutsch](README_de.md) | [русский](README_ru.md) | [українська](README_uk.md)

## 簡介

一個用 C 寫成的規則推演內核。**它不靠權重，靠規則**：前提成立，結論才成立；缺了一條前提，它就不說話。

規則是從真實原始碼與組合語言中學來的，學到的每一條都放進自帶版本管理的冷記憶庫，能回溯到出處，也能用一句話講清楚「憑什麼這麼說」。歸檔用文言。

半成品，但它確實在跑。

## 狀態

> 版本說明：這個 alpha 版本標記為 `0.01.0` 是為了相容建置工具；專案本意是 `0.01`，致敬早期 Linux 內核的版本號。`0.01.0` 與 `0.01` 指的是同一次發布。

- `sh build.sh` 一條指令就能編譯並跑通內建演示，無需第三方依賴
- **13 套回歸、4733 個判定案例，全部 0 不符**，其中 4230 例來自 Linux 7.3、248 例來自 Firefox 145 的 C++ 原始碼；另有回溯內核 13 條不變數與前後向對拍兩項自檢
- 法則庫 **97 條**，鎖在 `cold_repo/rules/`，每條都附來源與支援度。跑訓練會往上加——起點不同（冷庫有無歷史）學到的條數會略有差異，這是它真的在學，不是固定表
- 指令級稽核可用：餵一段 x86-64 組合語言，指出堆疊不平衡、callee-saved 暫存器未存就覆蓋、call 點未 16 位元組對齊

<div align="center">
    <img src="screens/01_train_all_pass.png" alt="全量回歸輸出" width="880"/>
</div>

## 它不是什麼

這一節比上面更重要。

- **不是大模型。** 沒有權重、沒有向量檢索、沒有機率打分。同一份輸入，終判結論每次都一樣（探索分支用 `/dev/urandom` 真隨機，但不參與判定）。
- **不從自然語言自學。** 規則來自人餵進去的結構化案例。它不會讀一篇文章然後「領悟」，那不是它目前的能力。
- **不是通用問答。** 只回答規則庫裡有的；沒有就明說沒有，不編造。
- **沒有感知層。** 不讀圖、不讀語音、不接對話。

## 工作原理

**1. 事實是二值的。** 一條事實寫成 `主體|謂詞|客體`，帶極性：`+1` 表示已知成立，`-1` 表示已知不成立。沒記下就是不知道——不猜，也不給機率。

**2. 規則是三段式。** 若干前提推出一個結論，變數用 `X/Y/Z/W` 佔位，`*` 為通配。前提可以是否定的：`!X|入棧|Y` 表示「已知 X 沒有入棧」，這不是「不知道」，是確知為假。

**3. 類型門禁先於推理。** 每個謂詞都宣告了參數型別，規則在裝載時就做靜態檢查：型別不符的規則直接判死，不進入推理。這一層擋掉的錯誤比推理層還多。

**4. 衝突消解保護元規則。** 當兩條規則指向相反結論，先看誰更具體、誰有實證；元規則（記錄「該怎麼推理」的規則）受保護，不允許被普通規則推翻。

**5. 學到的規則進冷記憶庫。** `cold_repo/` 本身就是一個 git 儲存庫：每條重大法則提交一次，錯誤修正打一個 `error_*` 標籤。哪條規則什麼時候學的、因為哪個案例、被誰推翻過，都能查。git 不接受巢狀儲存庫，所以整庫打包成 `cold_repo.tar.xz` 隨原始碼發布，首次執行自動解壓縮；已經存在的冷庫絕不覆蓋。熱記憶在行程裡，冷記憶在磁碟上，重啟即回載。

**6. 收斂閉環防自舉膨脹。** 新候選如果與既有法則**同構**，或被既有法則 **θ-包攝**（存在替換使前者前提全落在後者前提裡、結論相同），就拒絕入庫——推導它不增加任何資訊。閾值為 100 次實證，可用環境變數做 A/B。

**7. 還有一條回溯路徑，獨立實作。** 前向鏈是「從事實出發，把所有能推的都推出來」；回溯求解是「給定一個目標，問它在哪些綁定下成立」。兩條路徑共用符號表、事實庫、規則庫與型別簽章，但演算法各寫一份——獨立實作才能互為對照。前向鏈推出的每一條結論，回溯都必須能重證一遍，否則就是其中一邊錯了。這條對拍是回歸的一部分，不是一次性檢查。

回溯內核按 `項 / 置換 / 狀態 / 目標` 四層拆開：置換是不可變鏈（新增綁定只產生一個節點指向舊鏈，不複製整張表），狀態是（置換鏈 + 約束集合），目標是從狀態到惰性解序列的純函數。出現檢查固定為**立即檢查**，`Not` 透過不與合取重排來保證語義。

## 快速開始

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # 編譯 + 跑內建演示
sh train_all.sh      # 13 套回歸，約一兩分鐘
```

需要 `gcc`、POSIX `sh`，以及 `tar` + `xz`（首次執行從壓縮包還原冷庫用）。`git` 可選——裝了，學到的法則就有版本歷史；沒裝，推理照樣跑，只是不落版本。

## 命令

| 命令 | 作用 |
|---|---|
| `./aic_seed` | 內建演示：從餵進事實到規則固化，全流程 |
| `./aic_seed train <文件>` | 從案例檔案訓練（`-` 表示讀標準輸入） |
| `./aic_seed say <主体\|谓词\|客体> [...]` | 餵進事實，讓它用自然語言講出推理 |
| `./aic_seed explain <主体\|谓词\|客体>` | 解釋「憑什麼能得出這個結論」 |
| `./aic_seed report` | 讓它報告自己知道什麼 |
| `./aic_seed audit <汇编.s> [卷宗目录]` | 指令級推演：暫存器記帳 → 規則推演 → 判詞 |
| `./aic_seed compress <文本>` | 文言壓縮：複雜因果 → 成語槽（上限 8191 位元組，超了報錯而不是截斷） |
| `./aic_seed decompress <文本>` | 按需解壓縮，還原原始因果串（同樣 8191 位元組上限） |
| `./aic_seed roundtrip <文本>` | 無損自檢：壓縮再解壓縮，逐位元組比對；有偏差時退出碼 2 |
| `./aic_seed archive [clean]` | 兩層歸檔：`.tar` 歸檔庫 + `.xz` 壓縮庫 |
| `./aic_seed query <主体\|谓词\|客体> [n] [事实…]` | 回溯查詢：`X/Y/Z/W` 為變數，`*` 匿名佔位，`n` 為最多解數 |
| `./aic_seed crosscheck` | 前向鏈與回溯路徑對拍 |
| `./aic_seed logic` | 回溯內核 13 條不變數自檢 |

案例格式見 `train.c` 頂部註解與 [`en/SPEC.md`](en/SPEC.md)，範例見 `train_cases.example.txt`。

## 目錄結構

```
.
├── aic.h              公共類型與常數
├── main.c             命令列入口
├── engine.c           推演引擎：合一、類型門禁、衝突消解、收斂判據（前向）
├── logic.c            回溯求解內核：項、置換鏈、狀態、目標、惰性流（與前向並列）
├── types.c            型別系統與謂詞簽章
├── memory.c           熱記憶：符號、事實、規則、軌跡
├── git_store.c        冷記憶：規則落盤與版本管理
├── nlg.c              自然語言層：文言銘文 + 白話
├── train.c            案例訓練器
├── guard.c            防自毀門禁
├── arena.c            物件池
├── asm_probe.c        指令級稽核：暫存器記帳，判斷交給規則
├── harvest.c          收割器：內核 C 原始碼，以及 --cpp 下的 C++ 原始碼（獨立二進位）
├── cold_repo.tar.xz   冷記憶庫壓縮包：規則 + 完整 git 歷史，首次執行自動解壓縮
├── cold_repo/rules/   解壓後的法則庫（執行期資料，不入庫），每條附前提/結論/來源/支援度
├── samples/           四份真實組合語言：一份正確，三份各帶一處致命缺陷
├── *_training.txt     訓練案例：ISA、編譯、組合語言、內核、Firefox C++、多語言、型別、嚴謹性、ABI
├── docs/              規格、內核收割報告、指令稽核卷一、截圖
├── build.sh           一鍵編譯 + 演示
└── train_all.sh       全量回歸
```

## 已知邊界

寫在這裡，是為了讓後來的人不用自己撞一遍。

- **只覆蓋兩類「看得見」的東西**：C 原始碼的結構（alloc/free、lock 配對、非空檢查）與 x86-64 組合語言的堆疊與暫存器。不是靜態分析器，不做跨程序分析。
- **稽核只認 AT&T 語法的 64 位元暫存器名**，只覆蓋三類缺陷（堆疊不平衡、callee-saved 未存即覆蓋、call 點未對齊）。跨函式呼叫與 xmm 不追蹤。給怪寫法可能漏診——漏診不是誤判。
- **判斷全部來自規則，不是硬編碼。** 刪掉 `cold_repo/rules/R_ABI_*.rule`，稽核器只會記帳、不會判死。這是特性，也是它能被檢驗的原因。
- **收斂閾值 100 是經驗值。** 不是推導出來的最佳解。
- **文言層是模板生成，不是創作。** 它保證措辭可再現、可逐字回到規則三元組，不保證文采。

## 協議

GPLv3，全文見 [`LICENSE`](../LICENSE)。英文聲明為具有法律效力的正式文本，本中文說明僅為便利閱讀；如與英文原文有歧義，以英文原文為準。

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

## 聯絡方式

- 郵箱：wh_12_sail@outlook.com
- QQ：784968803

一個人做不完，多個人可以。缺什麼、哪條判錯，都歡迎聯繫。
