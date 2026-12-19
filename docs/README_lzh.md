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

[English](README.en.md) | 中文 ([简体](README.md), [繁體](README_zh_Hant.md), **文言**) | [日本語](README_ja.md) | [español](README_es.md) | [Deutsch](README_de.md) | [русский](README_ru.md) | [українська](README_uk.md)

## 简介

以 C 撰成之规则推演内核。**不恃权重，惟恃规则**：前提立而后结论立；阙一前提，则默而不言。

规则学诸真实源码与汇编。凡所得一条，咸纳于自具版次之冷记忆库，可溯其本源，能以一语释「何故云然」。归档用文言。

虽为半成品，然实在运行。

## 状态

> 版本之说明：此 alpha 版标为 `0.01.0`，为相容构建工具故也；本意 `0.01`，以志早期 Linux 内核之版本号。`0.01.0` 与 `0.01` 同指一次发行。

- `sh build.sh` 一令编译并运行内置演示，无第三方之倚
- **13 套回归、4733 个判定案例，悉 0 不符**，其中 4230 例出 Linux 7.3，248 例出 Firefox 145 之 C++ 源码；另有回溯内核 13 条不变量、前后向对拍二自检
- 法则库 **97 条**，藏于 `cold_repo/rules/`，各附来源与支持度。跑训练则增益——起点不同（冷库有无历史）所得条数略异，是其一真学，非固定表也
- 指令级稽核可用：喂以 x86-64 汇编一段，指摘栈失衡、callee-saved 寄存器未存即覆、call 点未 16 字节对齐

<div align="center">
    <img src="screens/01_train_all_pass.png" alt="全量回归输出" width="880"/>
</div>

## 它不是什么

此节重于上节。

- **非大模型。** 无权重、无向量检索、无概率打分。同一输入，终判每际皆同（探索分支用 `/dev/urandom` 真随机，然不与判定）。
- **不自自然语言自学。** 规则出于人所喂之结构化案例。不读一文而自「领悟」，非今时之能。
- **非通用问答。** 惟答规则库中所有；无则明言无，不妄造。
- **无感知层。** 不读图、不读语音、不接对话。

## 工作原理

**1. 事实为二值。** 一事书为 `主体|谓词|客体`，附极性：`+1` 谓已知成立，`-1` 谓已知不成立。未录则为不知——不猜，亦不与概率。

**2. 规则为三段式。** 数前提推出一结论；变量以 `X/Y/Z/W` 占位，`*` 为通配。前提可为否定：`!X|入栈|Y` 谓「已知 X 未入栈」，是为确知为假，非「不知」也。

**3. 类型门禁先于推理。** 每谓词皆宣告参数类型，规则载入时即静态检之：类型不合者径判死，不入推理。此层所杜之错，多于推理层。

**4. 冲突消解护元规则。** 两规则指向相反结论时，先视孰为更具体、孰有实证；元规则（记「当如何推理」之规则）受护，不许为常规推翻。

**5. 所学规则入冷记忆库。** `cold_repo/` 自身即一 git 库：每重大法则一提交，错正则打 `error_*` 标签。何时学何规则、因何案例、被谁推翻，皆可查。git 不受巢库，故打包全库为 `cold_repo.tar.xz`，随源码以行，初次运行自动解之；已有冷库，决不覆写。热记忆在进程，冷记忆在磁盘，重启即回载。

**6. 收敛闭环防自举膨胀。** 新候选若与既有法则**同构**，或为既有法则 **θ-包摄**（有替换使前者前提尽落后者前提、结论相同），则拒之入库——推衍之无增信息。阈值 100 次实证，得以环境变量为 A/B。

**7. 另有一回溯路径，独立实现。** 前向链者，「从事实出，推尽其所可推」；回溯求解者，「与一目标，问其于何绑定下成立」。二径共用符号表、事实库、规则库与类型签名，而算法各书一份——必独立实现，乃能互为对照。前向链所推每一结论，回溯皆须重证，否则一边有误。此对拍为回归之一部，非一时之检。

回溯内核析为 `项 / 置换 / 状态 / 目标` 四层：置换为不变链（增一绑定，只生一节点指旧链，不抄全表），状态为（置换链 + 约束集），目标为自状态至惰性解序列之纯函数。出现检查定为**即时检查**，`Not` 以不与合取易序而存其义。

## 快速开始

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # 编译 + 跑内置演示
sh train_all.sh      # 13 套回归，约一两分钟
```

需 `gcc`、POSIX `sh`，及 `tar` + `xz`（初次运行自压缩包还原冷库用）。`git` 可选——有之，所学法则得版本历史；无之，推理仍行，惟不落版本耳。

## 命令

| 命令 | 作用 |
|---|---|
| `./aic_seed` | 内置演示：自喂事实至规则固化，全程 |
| `./aic_seed train <文件>` | 自案例文件训练（`-` 谓读标准输入） |
| `./aic_seed say <主体\|谓词\|客体> [...]` | 喂一事实，令以自然语言述其推理 |
| `./aic_seed explain <主体\|谓词\|客体>` | 释「何故得此结论」 |
| `./aic_seed report` | 令自陈其所知 |
| `./aic_seed audit <汇编.s> [卷宗目录]` | 指令级推演：寄存器记账 → 规则推演 → 判词 |
| `./aic_seed compress <文本>` | 文言压缩：繁复因果 → 成语槽（上限 8191 字节，逾则报错不截断） |
| `./aic_seed decompress <文本>` | 按需解压，还原原始因果串（同 8191 字节上限） |
| `./aic_seed roundtrip <文本>` | 无损自检：压缩复解，逐字节相较；有异则退出码 2 |
| `./aic_seed archive [clean]` | 两层归档：`.tar` 归档库 + `.xz` 压缩库 |
| `./aic_seed query <主体\|谓词\|客体> [n] [事实…]` | 回溯查询：`X/Y/Z/W` 为变量，`*` 匿名占位，`n` 为最多解数 |
| `./aic_seed crosscheck` | 前向链与回溯路径对拍 |
| `./aic_seed logic` | 回溯内核 13 条不变量自检 |

案例格式见 `train.c` 顶部注释与 [`en/SPEC.md`](en/SPEC.md)，示例见 `train_cases.example.txt`。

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
├── docs/              规格、内核收割报告、指令审计卷一、截图
├── build.sh           一键编译 + 演示
└── train_all.sh       全量回归
```

## 已知边界

书于此者，欲使后人无须自触而后知也。

- **仅覆二类「可见」之物**：C 源码之结构（alloc/free、lock 配对、非空检查）与 x86-64 汇编之栈、寄存器。非静态分析器，不作跨过程分析。
- **稽核仅认 AT&T 语法之 64 位寄存器名**，仅覆三类缺陷（栈失衡、callee-saved 未存即覆、call 点未对齐）。跨函数调用与 xmm 不追。遇怪写法或致漏诊——漏诊非误判。
- **判断悉出于规则，非硬编。** 去 `cold_repo/rules/R_ABI_*.rule`，稽核者惟记账，不复判死。是为特性，亦其可验之由。
- **收敛阈值 100 为经验值。** 非推导而得之最优。
- **文言层为模板生成，非创作。** 保措辞可复、可逐字返于规则三元组，不保文采。

## 协议

GPLv3，全文见 [`LICENSE`](../LICENSE)。英文声明为具法律效力之正式文本，此中文说明只为便览；若与英文原文有歧，以英文原文为准。

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

## 联系方式

- 邮箱：wh_12_sail@outlook.com
- QQ：784968803

一人不能竟，数人可也。有所阙、有判误，咸欢迎来讯。
