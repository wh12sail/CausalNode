/*
 * CausalNode - Rule-based inference kernel
 * Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>
 * SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0
 * Additional terms and conditions apply; see LICENSE-ADDENDUM.
 * Version: 0.01.0
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * ------------------------------------------------------------------
 * 中文说明：本文件是 CausalNode 规则推演内核的一部分，采用 GPLv3 授权。
 * 上述英文声明为具有法律效力的正式文本，本段中文仅为便利阅读，
 * 如与英文原文存在歧义，以英文原文为准。
 * ------------------------------------------------------------------
 */

#ifndef CAUSALNODE_LOGIC_H
#define CAUSALNODE_LOGIC_H

#include "aic.h"

/* ---------------- 回溯求解内核（logic.c） ----------------
 *
 * 与前向链接（engine.c）并列的第二条推演路径。
 * 前向是"从事实出发，把所有能推的都推出来"；
 * 回溯是"给定一个目标，问它能不能成立、在什么绑定下成立"。
 *
 * 两条路径共享同一套符号表、事实库、规则库与类型签名，
 * 但求解算法完全独立——这是刻意的：独立实现才能互为对照。
 */

typedef struct LTerm    LTerm;
typedef struct LogicCtx LogicCtx;

/* 搜索启发式：位掩码，可任意组合。
 * 三条承诺：只改变顺序与速度，不改变解集合。 */
#define AIC_HEUR_RELEVANCE 0x1u   /* 启发A：相关性优先 */
#define AIC_HEUR_TANGLE    0x2u   /* 启发B：纠缠重排 */
#define AIC_HEUR_PROPAGATE 0x4u   /* 启发C：约束传播剪枝（替换原基数剪枝） */
#define AIC_HEUR_ALL       0x7u

/* 出现检查时机：二者必选其一，不得混用。
 * 立即检查在绑定前判定，延迟检查登记约束、由 Reify 统一验证。 */
#define AIC_OCCURS_IMMEDIATE 0
#define AIC_OCCURS_DEFERRED  1

LogicCtx   *logic_ctx_new(Brain *b, unsigned heur, int occurs_mode);
void        logic_ctx_free(LogicCtx *c);
void        logic_ctx_stats(const LogicCtx *c, char *out, size_t cap);
unsigned    logic_heur_from_env(void);       /* AIC_HEUR=0..7 覆盖，便于 A/B 对拍 */

/* 项 → 可读文本。未绑定变量写成 _Gnnn，复合项写成 f(...)。 */
const char *logic_term_text(const LogicCtx *c, const LTerm *t,
                            char *out, size_t cap);

/* 回溯查询入口：spec 形如 "X|同源|Y"。
 * X/Y/Z/W 解释为查询变量，`*` 解释为匿名占位，其余为常量符号。
 * max=0 表示取全部解。返回解个数；-1 表示查询无法解析。 */
int logic_query_cli(Brain *b, const char *spec, int max, unsigned heur);

/* 与前向链对拍：把前向链推出的每一条正结论拿去回溯重证一遍，
 * 同时把回溯查到的每一条拿去前向链核对。返回不一致条数。 */
int logic_crosscheck(Brain *b, int verbose);

/* 不变量自检：返回失败条数（0 = 全通过）。 */
int logic_selftest(Brain *b);

#endif
