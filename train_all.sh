#!/bin/sh
# CausalNode - Rule-based inference kernel
# Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
# SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
# Additional terms and conditions apply; see LICENSE-ADDENDUM.
# Version: 0.01.0
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
#
# ------------------------------------------------------------------
# 中文说明：本文件是 CausalNode 规则推演内核的一部分，采用 GPLv3 授权。
# 上述英文声明为具有法律效力的正式文本，本段中文仅为便利阅读，
# 如与英文原文存在歧义，以英文原文为准。
# ------------------------------------------------------------------

# 全量训练跑一遍：九套案例，按"从世界知识到推理纪律、再到真实源码"的顺序。
# kernel_harvest_training.txt 由 aic_harvest 从真实 Linux 7.3 源码生成，
# 跑之前先收割：./aic_harvest --dir <内核目录> --max-files 25 --max-lock 60
# 用法：sh train_all.sh
# 幂等：同名规则按本轮授课内容重写，不会并列两份。
# 注意"收敛"这两个字：全新克隆上的第一轮会把学到的两条新规则落进冷库，
# 所以第一轮与第二轮的数字差两条；从第二轮起逐字节相同（事实数靠
# AIC_NO_DIVERGE 固定，规则数靠重写而非追加固定）。要验证幂等请比第 2、3 轮。
set -e
cd "$(dirname "$0")"

# 回归测试要的是"同一输入 → 同一输出"。引擎在推理饱和时会做真随机发散
# （往事实库插 (随机物, 待验证, 随机物) 供探索），那会让"事实=N"每次浮几条，
# 从而没法判断一次改动到底有没有改变行为。测试期间关掉，交互演示仍保留。
AIC_NO_DIVERGE=1
export AIC_NO_DIVERGE

[ -x ./aic_seed ] || sh build.sh >/dev/null

FAIL=0
run() {
    printf '%-31s' "$1"
    out=$(./aic_seed train "$1" 2>/dev/null | grep -E '案例=[0-9]+ 判定不符=[0-9]+' | tail -1)
    echo "$out"
    case "$out" in
        *"判定不符=0"*) ;;
        *) FAIL=$((FAIL + 1)) ;;
    esac
}

echo "========== 全量训练 =========="
run isa_training.txt
run compile_axiom_training.txt
run assembly_training.txt
run kernel_bootstrap_training.txt
run multilang_training.txt
run bootstrap_meta.txt
run rigor_training.txt
run type_training.txt
run asm_abi_training.txt
run kernel_harvest_training.txt
# 大范围收割（fs 500 + mm 164 个源文件，4230 个案例）。没有收割产物就跳过。
if [ -f kernel_harvest_big.txt ]; then
    run kernel_harvest_big.txt
fi

# Firefox 145 的 C++ 收割（new/MakeUnique/RAII 锁，248 案例）。没有产物就跳过。
if [ -f firefox_cpp_training.txt ]; then
    run firefox_cpp_training.txt
fi

# 收敛探针：只在内存里跑（AIC_NO_GIT=1），不写冷记忆。
# 断言两件事：判定 0 不符，且同构候选确实被拦下（拦截数 > 0）。
if [ -f convergence_probe.txt ]; then
    printf '%-31s' convergence_probe.txt
    probe=$(AIC_NO_GIT=1 ./aic_seed train convergence_probe.txt 2>/dev/null \
            | grep -E '判定不符=|收敛：拦截' | tr '\n' ' ')
    echo "$probe"
    case "$probe" in
        *"判定不符=0"*"拦截同构候选=1"*) ;;
        *) FAIL=$((FAIL + 1)); echo "  收敛探针未按预期拦截同构候选" ;;
    esac
fi

# 指令级审计回归：三段带 bug 的汇编必须被判死，一份正确的必须放过。
# 这段不是在测"能不能跑"，是在测"判断有没有失准"——
# 少判一个是漏诊，多判一个是误诊，两者都要算失败。
if [ -f samples/bug_stack.s ]; then
    printf '%-31s' "samples/ (asm audit)"
    ASMTMP="${TMPDIR:-/tmp}/aic_asm_cases"
    mkdir -p "$ASMTMP"
    ok=1
    ./aic_seed audit samples/bug_stack.s   "$ASMTMP" 2>/dev/null | grep -q "2 个函数中 2 个存在致命缺陷" || ok=0
    ./aic_seed audit samples/bug_clobber.s "$ASMTMP" 2>/dev/null | grep -q "2 个函数中 1 个存在致命缺陷" || ok=0
    ./aic_seed audit samples/bug_align.s   "$ASMTMP" 2>/dev/null | grep -q "1 个函数中 1 个存在致命缺陷" || ok=0
    ./aic_seed audit samples/ok_accum.s    "$ASMTMP" 2>/dev/null | grep -q "2 个函数中 0 个存在致命缺陷" || ok=0
    if [ "$ok" -eq 1 ]; then
        echo "三病皆中，良品不冤 -> 判定一致"
    else
        echo "审计判定与预期不符"
        FAIL=$((FAIL + 1))
    fi
fi

# 回溯内核不变量：13 条必须全通过。这不是"跑通就行"的测试，
# 每一条都对应一个真会出错的语义点（自引用、交错公平、State 不可变、
# 置换链共享、否定前提翻译、两条路径对拍）。少一条都可能悄悄退化。
printf '%-31s' "回溯内核不变量"
logic_out=$(./aic_seed logic 2>/dev/null | grep -E '条不变量：通过')
echo "$logic_out"
case "$logic_out" in
    *"失败 0"*) ;;
    *) FAIL=$((FAIL + 1)); echo "  回溯内核存在失败的不变量" ;;
esac

# 两条路径对拍：前向链推出的每条结论，回溯必须能重证一遍。
# 这是"同一个知识有两个独立实现"的唯一证明，不是重复计数。
printf '%-31s' "前后向对拍"
cc_out=$(./aic_seed crosscheck 2>/dev/null | grep -E '两条路径结论一致|存在不一致')
echo "$cc_out"
case "$cc_out" in
    *"一致"*) ;;
    *) FAIL=$((FAIL + 1)) ;;
esac

# 三条"静默损坏"回归。它们不是算错，而是**以成功回报丢东西**：
# 越界读去重表、试跑清空语料、超长输入截断后报 0。算错能看出来，静默丢不能。
printf '%-31s' "静默损坏回归"
SLT="${TMPDIR:-/tmp}/aic_silent"
mkdir -p "$SLT"
slt_bad=""

# 1) 解数超过去重表容量：不许越界，且必须把解列全
facts=""
n=0
while [ "$n" -lt 200 ]; do
    facts="$facts 甲${n}|测|乙${n}"
    n=$((n + 1))
done
# shellcheck disable=SC2086
big_out=$(./aic_seed query "X|测|Y" $facts 2>/dev/null) || big_out=""
big_n=$(printf '%s\n' "$big_out" | grep -c '解[0-9]*:' || true)
[ "$big_n" -eq 200 ] || slt_bad="$slt_bad 去重越界($big_n/200)"

# 2) 超长文本不许截断后报成功
long=$(printf '%08000d' 0)
long="$long$long$long"
if ./aic_seed compress "$long" >/dev/null 2>&1; then
    slt_bad="$slt_bad 超长压缩未报错"
fi

# 3) 0 案例的收割不许覆盖已有语料
if [ -x ./aic_harvest ]; then
    printf 'keep\n' > "$SLT/keep.txt"
    if ./aic_harvest samples/accum.c -o "$SLT/keep.txt" -i "$SLT/keep.tsv" >/dev/null 2>&1; then
        slt_bad="$slt_bad 收割未拒绝(rc)"
    fi
    grep -q '^keep$' "$SLT/keep.txt" || slt_bad="$slt_bad 收割覆盖了语料"
fi

if [ -z "$slt_bad" ]; then
    echo "越界、截断、误覆盖 -> 三处都拒绝"
else
    echo "回归失败:$slt_bad"
    FAIL=$((FAIL + 1))
fi

echo "=============================="
if [ "$FAIL" -eq 0 ]; then
    echo "全部通过：没有判定不符的案例。"
else
    echo "有 $FAIL 套案例存在判定不符，需要复核。"
fi
exit "$FAIL"
