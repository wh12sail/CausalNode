<!--
CausalNode - Rule-based inference kernel
Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
SPDX-License-Identifier: GPL-3.0-or-later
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

# 使用手册

面向"我要真的用它做点事"的人。规格与设计理由见 [SPEC.md](SPEC.md)，这里只讲怎么用。

---

## 0. 前置

```bash
gcc --version      # 需要 gcc
git --version      # 可选：装了才有冷记忆的版本历史
```

只有这两个外部依赖。没有 pip、npm、cmake。

```bash
cd <仓库目录>
sh build.sh        # 编译，并跑一遍内置演示
```

`build.sh` 不需要执行权限（用 `sh` 调），也不会碰你的系统目录。

---

## 1. 教它第一条规则

案例文件是纯文本，`key=value`，空行或 `CASE=` 分隔，# 开头是注释。最小可用案例：

```
CASE=P001
TYPE=positive
DECL=文件A:file
DECL=文件B:file
SIG=同源:file>file
FACT=文件A|哈希一致|文件B
FACT=文件A|实体一致|文件B
EXPECT=文件A|同源|文件B
INFER=1
RULE_PREMISE=X|哈希一致|Y
RULE_PREMISE=X|实体一致|Y
RULE_CONCLUSION=X|同源|Y
```

```bash
./aic_seed train my_cases.txt
```

输出里看三件事：

- `案例=N 判定不符=0` —— 全部按预期判定
- `规则=N(生效M)` —— 规则总数与其中未被门禁判死的
- `错误案例=` / `冲突=` —— 反向纠错与规则冲突的数量

`判定不符` 不是"程序崩了"，是**它的判断和你的预期不一致**。这时候要看的不是代码，是那条规则：要么你教错了，要么规则库里有条更一般的法则在压它。

字段全表（`TYPE`、`FACT`、`INFER`、`FIX_RULE`、`RULE_POLARITY`、`REFUTE`、`GENERALIZE` 等）见 `train.c` 顶部注释，示例见 `train_cases.example.txt`。

---

## 2. 教它一个全新领域

顺序照抄，别跳：

1. **声明类型和谓词签名**。`DECL=猫:animal`、`SIG=位于:file>host`。类型名可以写中文。
2. **先给正向案例**（`TYPE=positive`），让它把规则立起来。
3. **再给反向案例**（`TYPE=negative`），用 `FIX_RULE=` 指定要固化的修正规则，让它知道"这么推是错的"。
4. **最后跑一次全量回归**：`sh train_all.sh`，确认新领域没把旧判断顶翻。

反向案例的四字段 `REASON/FLAW/FIX/CHAIN` 是必填的。它们的用处不是给人看的备注——固化时会写进冷记忆，成为"这条规则为什么存在"的证据。

新领域建议单独一个文件，并在 `train_all.sh` 里加一行 `run my_cases.txt`，这样以后每次回归都会带上它。

---

## 3. 直接问它

```bash
./aic_seed say "文件A|哈希一致|文件B"
```

投喂事实，它会把能推出的结论连推理链一起打出来。推不出来时会明说"暂未触发新结论，种子保持沉默"——这是设计，不是故障。

```bash
./aic_seed explain "文件A|同源|文件B"
```

反查：这条结论凭什么成立，用到哪几条规则、哪几条事实。

```bash
./aic_seed report
```

让它报告自己知道什么：符号、事实、规则、错误案例、门禁拒绝次数。

---

## 4. 审计一段汇编

```bash
# 先用自带的四份试（一份正确，三份各带一处致命缺陷）
sh asm_audit.sh samples/bug_stack.s
sh asm_audit.sh samples/ok_accum.s

# 审计自己的：从 C 生成汇编，再交给它
gcc -O0 -S your.c -o your.s
sh asm_audit.sh your.s

# 一次多份，最后一个参数是已存在的目录，就当卷宗输出位置
sh asm_audit.sh a.s b.s c.s /tmp/cases
```

判词落在 `cold_repo/asm_cases/<文件名>.s.txt`（或你指定的目录）。

**它不编译、不反汇编、不执行你的代码。** 它只做寄存器记账（相对进函数时 rsp=0：`pushq -8`、`popq +8`、`subq $N -N`、`call` 对齐判据 `(off-8)%16==0`），然后靠 `cold_repo/rules/R_ABI_*.rule` 推。所以：

- 删掉那几条规则，它就只会记账、不会判死——判断确实来自规则，不是硬编码
- 第一次跑如果提示"ABI 公理不在冷记忆里"，它会自动用 `asm_abi_training.txt` 教一遍，幂等，不会写两份

覆盖范围与漏诊边界见 [ASM_AUDIT.md](ASM_AUDIT.md)。

---

## 5. 冷记忆怎么管

`cold_repo/` 是个独立的 git 仓库，带着规则库和完整提交历史。git 不接受嵌套仓库（外层只记一个 gitlink，clone 下来是空目录），所以整库打包成 `cold_repo.tar.xz` 随源码分发。程序启动时走三段门禁：

1. `cold_repo/` 已存在 → 直接挂载，**绝不覆盖**（哪怕它是空的，或被你改乱了）
2. 目录不存在、`cold_repo.tar.xz` 在 → 自动解压还原
3. 两者都没有 → 初始化一个空库

所以 clone 下来第一次运行会看到 `[CausalNode] 冷记忆库已就绪。`，规则和提交历史一起回来。

```bash
git -C cold_repo log --oneline | head    # 学过哪些法则，按时间倒序
git -C cold_repo tag                     # error_* 标签 = 错误修正的记录点
git -C cold_repo show HEAD~3:rules/X.rule # 某条规则三版之前长什么样
```

每条 `.rule` 文件带结构化字段（`# premise:` / `# conclusion:` / `# vartype:` / `# support:`），人和机器都能读，重启时原样回载。

**想从零开始**：删掉 `cold_repo/rules/` 下除种子外的文件即可；种子规则硬编码在 `engine_load_seed_rules` 里，删不掉。删之前先 `git -C cold_repo log` 看一眼，学了很久的东西别顺手扔了。

**别把整个 `cold_repo/` 目录删掉**：那样下次启动会从 `cold_repo.tar.xz` 原样还原，等于白删。要清空就清空目录里面的规则文件，保留目录本身。

---

## 6. A/B 与压测

| 变量 | 作用 | 典型用法 |
|---|---|---|
| `AIC_NO_GIT=1` | 只推理，不落盘 | `AIC_NO_GIT=1 ./aic_seed train big.txt` 量引擎速度，不被磁盘拖累 |
| `AIC_CONVERGE_N=<N>` | 覆盖收敛阈值（默认 100） | `AIC_CONVERGE_N=1000000` 关掉收敛，看放开后会多出哪些规则 |
| `AIC_LEGACY=1` | 走旧推理路径 | 对照用，确认新路径没改变结论 |
| `AIC_NO_DIVERGE=1` | 关掉推理饱和时的真随机发散 | 回归测试必开：发散每轮往事实库插一条 `(随机物, 待验证, 随机物)`，会让"事实=N"浮动几条。`train_all.sh` 已自带这一项 |
| `AIC_HEUR=0..7` | 回溯查询的启发位组合 | `AIC_HEUR=4 ./aic_seed query "X|同源|Y"` 只开约束传播剪枝 |

`AIC_NO_DIVERGE` 的边界要说清楚：发散**不参与终判**（没有任何规则以待验证为前提），关掉它只影响"事实/轨迹"的统计口径与可复现性，不影响任何 `判定不符` 的结果。

A/B 的正确读法：**阈值关掉规则变多、判定不变**，说明收敛只动知识边界、不动判断。如果判定跟着变了，那是有案例依赖了本该被收敛掉的候选，需要复核。

---

## 7. 排错

| 现象 | 原因 | 处理 |
|---|---|---|
| `判定不符=N` | 规则库与预期不一致 | 看该案例的 `EXPECT` 是否被更一般的规则覆盖；用 `explain` 反查依据 |
| `规则=N(生效M)`，M 远小于 N | 大量规则被类型门禁判死 | 检查 `DECL`/`SIG` 是否缺；缺类型时谓词退化为 `*`，规则会被静态拒 |
| 审计"观察不足"、没判死 | 只记账到一半就断了 | 只认 AT&T 64 位寄存器名；检查是否用了 32 位名或 Intel 语法 |
| `[Git] ...` 后面没有新提交 | `git` 未装，或冷库无身份 | 装上 `git`；程序会补一个仓库局部身份，仍失败就手动 `git -C cold_repo config user.email` |
| `收敛：拦截同构候选=0` | 候选还不够多，或阈值被调大 | 正常。回归里那条断言要求 ≥1，用的是专门构造的探针文件 |
| 跑完 `git status` 看见规则文件有改动 | 运行会刷新规则的 `support` / `origin` 字段 | 正常。规则是学习状态，不是只读配置。产物与日志已被 `.gitignore` 排除 |

---

## 8. 清理

```bash
rm -f aic_seed aic_harvest data/*.log     # 产物与运行日志
rm -rf cold_repo/asm_cases                # 审计卷宗
rm -rf cold_repo/.git                     # 连冷记忆的版本历史一起清（不可逆）
```

`cold_repo/rules/` 里的规则不会被上面这些命令删掉——那是它的知识，删了就得重教。

连 `cold_repo/` 整个目录一起删也不会真的清空：下次启动会检测到 `cold_repo.tar.xz`，自动解压还原出打包时的规则和历史。这是保护机制，不是 bug——误删了能救回来。

---

## 9. 从 C++ 源码收割案例（Firefox 145）

默认收割只认 Linux 内核的 `kmalloc` / `kfree` / `mutex_lock`。`--cpp` 打开 C++ 模式：目录扫描纳入 `.cc` / `.cpp` / `.cxx`，识别 `new`、`MakeUnique`、`moz_xmalloc` 分配，`delete` 释放，以及 `MutexAutoLock` 的 RAII 配对。

```bash
./aic_harvest --cpp --dir <源码目录>/xpcom --dir <源码目录>/mfbt \
              --max-files 400 --max-lock 200 \
              -o firefox_cpp_training.txt -i evidence/firefox_index.tsv
./aic_seed train firefox_cpp_training.txt
```

两条纪律，别绕过去：

- `new` 和 `MakeUnique` 失败时抛异常，**不会返回空**，所以它们不进「分配即判空」法则，只记证据并参与释放配对。真正可能返回空的 `malloc` / `moz_xmalloc` / `PR_Malloc` 照常参与判空教学。把前者当后者教，是在教错误规则。
- `MutexAutoLock guard(mtx)` 出作用域自动解锁，收割器把函数末行当作解锁点，因此这类站点都是配对正例；不存在「加锁后忘了 unlock」这种负例。

证据只写相对 `--dir` 源码根的路径。只传单个文件而不给 `--dir` 时，证据只留文件名，绝不写本机绝对路径。

**收割器不会覆盖已有语料**：扫到 0 个源文件、或 0 个案例时，若目标文件已有内容，程序拒绝写入并返回 2（产物先写 `.tmp`，成功才改名）。这样"拿一个文件试着跑一下"不会把整份 `kernel_harvest_training.txt` 清空。确实要清空重来，自己删目标文件，或 `-o` 指到别处。

---

## 10. 回溯查询：问"这个目标在什么条件下成立"

前向链算的是闭包，"所有能推出来的"；回溯求解算的是另一件事，"**给定目标，它需要哪些绑定才成立**"。两条路径共享同一套符号、事实、规则和类型签名，但算法是两份独立实现。

```bash
# 已知事实：文件A 与 文件B 哈希一致、实体一致
./aic_seed query "X|同源|Y" 文件A|哈希一致|文件B 文件A|实体一致|文件B
```

```
========== 回溯查询 ==========
查询: X|同源|Y   启发=0  最大解数=0
  解1: X=文件A, Y=文件B
共 1 个解；步数=43 剪枝=0 解=2 环解作废=0
```

写法规则：

| 位置 | 含义 |
|---|---|
| `X` `Y` `Z` `W` | 查询变量。同名多次出现是同一个变量（`X|同源|X` 问的是"谁跟自己同源"） |
| `*` | 匿名占位，不接受绑定 |
| 其他 | 常量符号，必须已在符号表里 |
| 第四个参数是纯数字 | 最多取几个解，`0` 或不写表示取全部 |
| 之后的三元组参数 | 本次查询的前提，直接投喂，不必先 `say` 一遍 |

输出里的 `_G1` 之类是**未被任何前提约束住**的变量。它表示"这个位置可以是任何东西"，不是错误。

### 启发式开关

```bash
AIC_HEUR=4 ./aic_seed query "X|同源|Y" 文件A|实体一致|文件B
```

| 位 | 含义 |
|---|---|
| `1` | 相关性优先：解空间小的目标前置，其余按共享变量数贪心 |
| `2` | 纠缠重排：按两两共享变量数把高纠缠者排在一起 |
| `4` | 约束传播剪枝：每完成一个目标，把新绑定立刻代入剩余目标，只判确定性矛盾 |

三条承诺：**只改变顺序和速度，不改变解集合**。`./aic_seed logic` 的第 3 条与第 10 条不变量就是守这个的。原设计里的"解数上界乘积"剪枝已经废弃——合取上界是各目标解数之乘，实际是天文量级，阈值永远越不过去，那段代码是死的。

### 两条路径对拍

```bash
./aic_seed crosscheck
```

前向链推出的每一条结论，回溯必须能重证一遍。这是"同一知识有两个独立实现"的唯一证明，也是 `train_all.sh` 里的一项。

### 13 条不变量

```bash
./aic_seed logic
```

每条都对应一个真会出错的语义点，不是凑数：

1. 变量自引用合一必失败（出现检查）
2. `Or` 交错：第一分支无限时，第二分支仍须产出解
3. 启发开关任意组合，解集合完全相等
4. `State` 不可变：调用前后结构等价
5. arena 单次查询后无残留
6. 前向链与回溯查询结论一致
7. 置换链共享：新增绑定不复制旧链
8. `Not` 幂等性（**只在可满足性上成立**，见下）
9. 否定前提翻译完整性：`!X|入栈|Y` 必须翻成 `Not`，不能当普通前提
10. 约束传播剪枝不误伤合法解
11. 延迟出现检查与立即检查对拍（循环解都被排除）
12. 左递归如实上报
13. `Fresh` 不撞名

### 三处必须知道的语义边界

**否定前提与合取不可交换。** `And(Not(g), h)` 和 `And(h, Not(g))` 不是一回事——`Not` 判定的是"执行到该处、在当前绑定下 g 有没有解"。所以启发式重排只在**不含 `Not` 的连续段**内做，`Not` 目标钉在原位。不这么做，含否定前提的规则集上"任意启发解集相等"直接不成立。

**`Not(Not(g))` 与 `g` 只同可满足性，不同解集。** `Not` 成功时返回的是原状态 S，`g` 有几个解、各带什么绑定全部丢失。这是 negation-as-failure 的非单调性，不是实现缺陷。第 8 条不变量按可满足性写，没有假装它更强。

**延迟出现检查与不可变链有张力。** 不检查就允许 `X→f(X)`，之后 `walk` 会绕圈。所以延迟模式靠 `Reify` 阶段的环检测把该解作废，否则不是"该解作废"，而是整个查询挂死。第 11 条不变量用同一组用例对拍两种实现，两边都必须给 0 个解。

### 什么时候回溯比前向合适

- **定向提问**：只想知道一个具体目标成不成立，不想把整个闭包算完。
- **要绑定**："哪些 X 和 Y 满足这个关系"——前向链给的是事实，回溯给的是解。
- **交叉验证**：两条独立实现算出同一个答案，比一条实现跑通一百次更能说明问题。

不适合的场景：需要完整闭包时（回溯是按需展开，不做饱和），以及规则库含左递归时（`Not` 不终止，第 12 条不变量会把左递归如实报出来，翻译器须拒绝或先做不动点预处理）。
