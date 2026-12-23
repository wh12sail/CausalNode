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

/*
 * 回溯求解内核。
 *
 * 与前向链接是两条独立路径：前向把事实闭包算到底，回溯只回答
 * "这个目标在哪些绑定下成立"。两条路径共享符号表 / 事实库 / 规则库 /
 * 类型签名，但算法各写一份——独立实现才能互为对照（不变量 6）。
 *
 * 三个必须说清楚的地方：
 *
 * 1) Not 与合取不可交换。negation-as-failure 的语义依赖"执行到该处时
 *    已经绑定了什么"，因此启发式重排只能在【不含 Not 的连续段】内做。
 *    见 order_goals()。若不这么做，"启发任意组合解集相等"这条不变量
 *    在含否定前提的规则集上直接不成立。
 *
 * 2) Not(Not(g)) 与 g 只在可满足性上等价，不同解集。Not 成功时返回的
 *    是原状态 S，不是 g 的解状态；g 有几个解、各带什么绑定，全部丢失。
 *    这是 negation-as-failure 的非单调性，不是实现缺陷。
 *
 * 3) 延迟出现检查与不可变链有张力。不检查就允许 X→f(X)，此后 walk 会
 *    绕圈。所以延迟模式必须靠 Reify 阶段的深度/环检测把该解作废，
 *    否则不是"解作废"而是整个查询挂死。
 */

#include "aic.h"
#include "logic.h"
#include <stdlib.h>
#include <string.h>

/* ---------------- 项 ---------------- */
enum { LT_VAR = 1, LT_ATOM = 2, LT_CONS = 3 };

#define LT_FUN_FACT 0            /* 三元组复合项保留函子 */
#define LG_VARS_CAP 16

struct LTerm {
    unsigned char  kind;
    unsigned char  mark;
    unsigned short arity;
    int            id;           /* VAR: 变量号  ATOM: 符号ID  CONS: 函子符号ID */
    LTerm         *args[1];
};

/* ---------------- 置换：不可变链 ----------------
 * 新增绑定只产生一个新节点指向旧链，旧节点一个字节都不改。
 * 查找从头走，后绑定先命中——这就是"后绑定遮蔽先绑定"。 */
typedef struct LBind LBind;
struct LBind {
    int          var;
    LTerm       *term;
    const LBind *next;
};

/* ---------------- 约束：不等、类型、延迟出现检查 ---------------- */
enum { LC_TYPE = 1, LC_NEQ = 2 };

typedef struct LCon LCon;
struct LCon {
    unsigned char kind;
    int           var;
    int           type;          /* LC_TYPE */
    LTerm        *rhs;           /* LC_NEQ */
    const LCon   *next;
};

typedef struct {
    const LBind *subst;
    const LCon  *cons;
} LState;

/* ---------------- 目标 ---------------- */
enum {
    LG_FAIL = 0, LG_TRUE, LG_UNIFY, LG_AND, LG_OR,
    LG_FRESH, LG_NOT, LG_FACT, LG_RULES
};

typedef struct LGoal LGoal;
struct LGoal {
    unsigned char  kind;
    unsigned char  nkids;
    unsigned char  nvars;
    unsigned short depth;        /* 规则展开深度，防左递归 */
    int            sym;          /* FACT/RULES：谓词符号；-1 = 未知 */
    LGoal        **kids;
    LTerm        **args;
    int            nargs;
    LGoal        *(*mk)(void *, LTerm *);
    void          *mkctx;
    int            vars[LG_VARS_CAP];
};

/* ---------------- 惰性流 ----------------
 * 流是单向链：LStream 节点代表一个已确定的解状态，rest 是"取下一个"的
 * 延迟计算。延迟点是 thunk，只有真的要下一个解时才展开——这是 Or 能
 * 交错的前提。 */
typedef struct LStream LStream;
typedef struct LThunk  LThunk;

struct LStream {
    LState  st;
    LThunk *rest;                /* NULL = 到此为止 */
};

enum { TH_EVAL = 1, TH_BIND, TH_MPLUS, TH_FACT, TH_RULES, TH_GUARD };

struct LThunk {
    unsigned char kind;
    LGoal   *g;
    LState   st;
    LThunk  *src;
    LThunk  *src2;
    LTerm  **pat;
    LGoal  **rest;
    int      nrest;
    int      from;
};

/* ---------------- 上下文 ---------------- */
struct LogicCtx {
    Brain   *b;
    Arena   *arena;
    unsigned heur;
    int      occurs_mode;
    int      fresh_next;         /* 宿主侧变量计数：不属于任何状态，分支间不撞名 */
    int      max_depth;
    long     steps;
    long     step_cap;
    long     pruned;
    long     solutions;
    long     cycles;
    int      truncated;
    int      oom;
    size_t   mark;               /* 创建时的 arena 水位 */
};

typedef int (*LogicSink)(void *ud, const LTerm *const *vals, int n);

/* ================= 分配 ================= */

static LTerm *lt_new(LogicCtx *c, int kind, int arity)
{
    size_t sz;
    LTerm *t;
    int n = arity > 0 ? arity : 1;

    sz = sizeof(LTerm) + (size_t)(n - 1) * sizeof(LTerm *);
    t = (LTerm *)arena_alloc(c->arena, sz);
    if (!t) { c->oom = 1; return NULL; }
    memset(t, 0, sz);
    t->kind = (unsigned char)kind;
    t->arity = (unsigned short)arity;
    return t;
}

static LTerm *lt_fresh(LogicCtx *c)
{
    LTerm *t = lt_new(c, LT_VAR, 0);
    if (t) t->id = ++c->fresh_next;
    return t;
}

static LTerm *lt_atom(LogicCtx *c, int sym)
{
    LTerm *t = lt_new(c, LT_ATOM, 0);
    if (t) t->id = sym;
    return t;
}

static LTerm *lt_cons(LogicCtx *c, int functor, int arity, LTerm **args)
{
    LTerm *t = lt_new(c, LT_CONS, arity);
    int i;
    if (!t) return NULL;
    t->id = functor;
    for (i = 0; i < arity; i++) t->args[i] = args[i];
    return t;
}

static const LBind *lbind_new(LogicCtx *c, const LBind *next, int var, LTerm *term)
{
    LBind *n = (LBind *)arena_alloc(c->arena, sizeof(LBind));
    if (!n) { c->oom = 1; return next; }
    n->var = var;
    n->term = term;
    n->next = next;
    return n;
}

static const LCon *lcon_new(LogicCtx *c, const LCon *next, int kind,
                            int var, int type, LTerm *rhs)
{
    LCon *n = (LCon *)arena_alloc(c->arena, sizeof(LCon));
    if (!n) { c->oom = 1; return next; }
    n->kind = (unsigned char)kind;
    n->var = var;
    n->type = type;
    n->rhs = rhs;
    n->next = next;
    return n;
}

static LStream *st_cons(LogicCtx *c, LState st, LThunk *rest)
{
    LStream *s = (LStream *)arena_alloc(c->arena, sizeof(LStream));
    if (!s) { c->oom = 1; return NULL; }
    s->st = st;
    s->rest = rest;
    return s;
}

static LThunk *th_new(LogicCtx *c, int kind)
{
    LThunk *t = (LThunk *)arena_alloc(c->arena, sizeof(LThunk));
    if (!t) { c->oom = 1; return NULL; }
    memset(t, 0, sizeof(*t));
    t->kind = (unsigned char)kind;
    return t;
}

/* ================= 置换 ================= */

static const LBind *lbind_find(const LBind *s, int var)
{
    for (; s; s = s->next) if (s->var == var) return s;
    return NULL;
}

/* 解析到最具体的值。X→Y→f(a) 一路走到底。
 * 步数上限是防御：延迟出现检查下 X→Y→X 是可能的，不能让 walk 打转。 */
static LTerm *walk(const LBind *s, LTerm *t)
{
    int guard = 0;
    while (t && t->kind == LT_VAR) {
        const LBind *p = lbind_find(s, t->id);
        if (!p) break;
        t = p->term;
        if (++guard > 4096) break;
    }
    return t;
}

static int term_occurs(const LBind *s, int var, LTerm *t, int depth)
{
    t = walk(s, t);
    if (!t) return 0;
    if (t->kind == LT_VAR) return t->id == var;
    if (t->kind == LT_CONS) {
        int i;
        /* 深度防御：判不准就说"出现了"，宁可让合一失败也不让栈爆掉。
         * 出现检查的唯一职责是拒绝自引用，误拒一个合法深项不影响正确性
         * （那种项在本工程里也不存在）。 */
        if (depth > 512) return 1;
        for (i = 0; i < t->arity; i++)
            if (term_occurs(s, var, t->args[i], depth + 1)) return 1;
    }
    return 0;
}

/* 绑定 var 时检查它名下的约束。
 * 约束只有在项已经 ground 时才能判定；仍是变量就留着，等它绑定再说。 */
static int con_check_bind(LogicCtx *c, const LCon *cons, int var,
                          LTerm *t, const LBind *s)
{
    const LCon *p;
    LTerm *w = walk(s, t);

    if (!w) return -1;
    for (p = cons; p; p = p->next) {
        if (p->var != var) continue;
        if (p->kind == LC_TYPE) {
            if (w->kind == LT_ATOM) {
                int actual = engine_sym_type(c->b, w->id);
                if (!engine_type_compatible(p->type, actual)) return -1;
            } else if (w->kind == LT_CONS) {
                return -1;           /* 复合项不满足实体类型约束 */
            }
        } else if (p->kind == LC_NEQ) {
            LTerm *r = walk(s, p->rhs);
            if (r && w->kind == LT_ATOM && r->kind == LT_ATOM && w->id == r->id)
                return -1;
        }
    }
    return 0;
}

/* 变量绑到变量时，把约束搬过去。否则 X 的类型约束会在 X→Y 之后丢失。 */
static const LCon *con_transfer(LogicCtx *c, const LCon *cons, int from, int to)
{
    const LCon *p;
    const LCon *head = cons;

    if (from == to) return cons;
    for (p = cons; p; p = p->next) {
        if (p->var != from) continue;
        head = lcon_new(c, head, p->kind, to, p->type, p->rhs);
        if (c->oom) return cons;
    }
    return head;
}

static int bind_var(LogicCtx *c, LState s, int var, LTerm *t, LState *out)
{
    if (t->kind == LT_VAR && t->id == var) { *out = s; return 0; }

    if (c->occurs_mode == AIC_OCCURS_IMMEDIATE) {
        if (term_occurs(s.subst, var, t, 0)) return -1;
    }
    if (con_check_bind(c, s.cons, var, t, s.subst) != 0) return -1;

    out->subst = lbind_new(c, s.subst, var, t);
    out->cons  = (t->kind == LT_VAR) ? con_transfer(c, s.cons, var, t->id) : s.cons;
    if (c->oom) return -1;
    return 0;
}

/* 合一：不修改传入链，只返回新链。 */
static int lunify(LogicCtx *c, LState s, LTerm *a, LTerm *b, LState *out)
{
    a = walk(s.subst, a);
    b = walk(s.subst, b);
    if (!a || !b) return -1;
    if (a == b) { *out = s; return 0; }

    if (a->kind == LT_VAR) return bind_var(c, s, a->id, b, out);
    if (b->kind == LT_VAR) return bind_var(c, s, b->id, a, out);

    if (a->kind == LT_ATOM && b->kind == LT_ATOM) {
        if (a->id != b->id) return -1;
        *out = s;
        return 0;
    }
    if (a->kind == LT_CONS && b->kind == LT_CONS) {
        LState cur = s;
        int i;
        if (a->id != b->id || a->arity != b->arity) return -1;
        for (i = 0; i < a->arity; i++)
            if (lunify(c, cur, a->args[i], b->args[i], &cur) != 0) return -1;
        *out = cur;
        return 0;
    }
    return -1;
}

/* ================= 目标构造 ================= */

static void goal_absorb(LGoal *dst, const LGoal *src)
{
    int i, j;
    if (!dst || !src) return;
    for (i = 0; i < src->nvars; i++) {
        for (j = 0; j < dst->nvars; j++)
            if (dst->vars[j] == src->vars[i]) break;
        if (j == dst->nvars && dst->nvars < LG_VARS_CAP)
            dst->vars[dst->nvars++] = src->vars[i];
    }
}

static void term_absorb(LGoal *g, const LTerm *t)
{
    int i, j;
    if (!g || !t) return;
    if (t->kind == LT_VAR) {
        if (t->id <= 0) return;
        for (j = 0; j < g->nvars; j++) if (g->vars[j] == t->id) return;
        if (g->nvars < LG_VARS_CAP) g->vars[g->nvars++] = t->id;
        return;
    }
    if (t->kind == LT_CONS)
        for (i = 0; i < t->arity; i++) term_absorb(g, t->args[i]);
}

static LGoal *lg_new(LogicCtx *c, int kind)
{
    LGoal *g = (LGoal *)arena_alloc(c->arena, sizeof(LGoal));
    if (!g) { c->oom = 1; return NULL; }
    memset(g, 0, sizeof(*g));
    g->kind = (unsigned char)kind;
    g->sym = -1;
    return g;
}

static LGoal *lg_true(LogicCtx *c) { return lg_new(c, LG_TRUE); }
static LGoal *lg_fail(LogicCtx *c) { return lg_new(c, LG_FAIL); }

static LGoal *lg_unify(LogicCtx *c, LTerm *a, LTerm *b)
{
    LGoal *g = lg_new(c, LG_UNIFY);
    if (!g) return NULL;
    g->args = (LTerm **)arena_alloc(c->arena, 2u * sizeof(LTerm *));
    if (!g->args) { c->oom = 1; return NULL; }
    g->args[0] = a; g->args[1] = b;
    g->nargs = 2;
    term_absorb(g, a);
    term_absorb(g, b);
    return g;
}

static LGoal *lg_unify3(LogicCtx *c, LTerm **a, LTerm **b)
{
    LGoal *kids[3];
    kids[0] = lg_unify(c, a[0], b[0]);
    kids[1] = lg_unify(c, a[1], b[1]);
    kids[2] = lg_unify(c, a[2], b[2]);
    if (!kids[0] || !kids[1] || !kids[2]) return NULL;
    /* 三次合一必须是合取，不能重排成别的意思 */
    {
        LGoal *g = lg_new(c, LG_AND);
        int i;
        if (!g) return NULL;
        g->kids = (LGoal **)arena_alloc(c->arena, 3u * sizeof(LGoal *));
        if (!g->kids) { c->oom = 1; return NULL; }
        for (i = 0; i < 3; i++) { g->kids[i] = kids[i]; goal_absorb(g, kids[i]); }
        g->nkids = 3;
        return g;
    }
}

static int goal_has_not(const LGoal *g)
{
    int i;
    if (!g) return 0;
    if (g->kind == LG_NOT) return 1;
    for (i = 0; i < g->nkids; i++)
        if (goal_has_not(g->kids[i])) return 1;
    return 0;
}

static int shared_vars(const LGoal *a, const LGoal *b)
{
    int i, j, n = 0;
    for (i = 0; i < a->nvars; i++) {
        for (j = 0; j < b->nvars; j++)
            if (a->vars[i] == b->vars[j]) { n++; break; }
    }
    return n;
}

/* 段内重排。n 很小（规则前提不超过 4 条），选择排序足够。 */
static void order_segment(LGoal **kids, int lo, int hi, unsigned heur)
{
    int i, j;

    if (hi - lo < 2) return;

    if (heur & AIC_HEUR_TANGLE) {
        /* 启发B：纠缠重排。与前一项共享变量最多者相邻。 */
        for (i = lo + 1; i < hi; i++) {
            int best = i, bestk = shared_vars(kids[i - 1], kids[i]);
            for (j = i + 1; j < hi; j++) {
                int k = shared_vars(kids[i - 1], kids[j]);
                if (k > bestk) { bestk = k; best = j; }
            }
            if (best != i) { LGoal *t = kids[i]; kids[i] = kids[best]; kids[best] = t; }
        }
        return;
    }

    if (heur & AIC_HEUR_RELEVANCE) {
        /* 启发A：相关性优先。解空间小的前置（涉及变量少者先跑），
         * 其余按与已排序列的共享变量数贪心。 */
        int best = lo;
        for (j = lo + 1; j < hi; j++)
            if (kids[j]->nvars < kids[best]->nvars) best = j;
        if (best != lo) { LGoal *t = kids[lo]; kids[lo] = kids[best]; kids[best] = t; }

        for (i = lo + 1; i < hi; i++) {
            int bj = i, bk = -1, q;
            for (j = i; j < hi; j++) {
                int k = 0;
                for (q = lo; q < i; q++) k += shared_vars(kids[q], kids[j]);
                if (k > bk) { bk = k; bj = j; }
            }
            if (bj != i) { LGoal *t = kids[i]; kids[i] = kids[bj]; kids[bj] = t; }
        }
    }
}

/* Not 与合取不可交换：只在不含 Not 的连续段内重排。
 * 这一段是"启发任意组合解集相等"能成立的唯一理由。 */
static void order_goals(LGoal **kids, int n, unsigned heur)
{
    int lo = 0, i;

    if (!(heur & (AIC_HEUR_RELEVANCE | AIC_HEUR_TANGLE))) return;
    for (i = 0; i <= n; i++) {
        if (i == n || goal_has_not(kids[i])) {
            order_segment(kids, lo, i, heur);
            lo = i + 1;
        }
    }
}

static LGoal *lg_and(LogicCtx *c, LGoal **kids, int n)
{
    LGoal *g;
    int i;

    if (n <= 0) return lg_true(c);
    if (n == 1) return kids[0];

    g = lg_new(c, LG_AND);
    if (!g) return NULL;
    g->kids = (LGoal **)arena_alloc(c->arena, (size_t)n * sizeof(LGoal *));
    if (!g->kids) { c->oom = 1; return NULL; }
    for (i = 0; i < n; i++) { g->kids[i] = kids[i]; goal_absorb(g, kids[i]); }
    g->nkids = (unsigned char)n;
    order_goals(g->kids, n, c->heur);
    return g;
}

static LGoal *lg_or(LogicCtx *c, LGoal *a, LGoal *b)
{
    LGoal *g;
    if (!a) return b;
    if (!b) return a;
    g = lg_new(c, LG_OR);
    if (!g) return NULL;
    g->kids = (LGoal **)arena_alloc(c->arena, 2u * sizeof(LGoal *));
    if (!g->kids) { c->oom = 1; return NULL; }
    g->kids[0] = a;
    g->kids[1] = b;
    g->nkids = 2;
    goal_absorb(g, a);
    goal_absorb(g, b);
    return g;
}

static LGoal *lg_not(LogicCtx *c, LGoal *inner)
{
    LGoal *g = lg_new(c, LG_NOT);
    if (!g) return NULL;
    g->kids = (LGoal **)arena_alloc(c->arena, sizeof(LGoal *));
    if (!g->kids) { c->oom = 1; return NULL; }
    g->kids[0] = inner;
    g->nkids = 1;
    goal_absorb(g, inner);
    return g;
}

static LGoal *lg_fact(LogicCtx *c, LTerm **pat)
{
    LGoal *g = lg_new(c, LG_FACT);
    int i;
    if (!g) return NULL;
    g->args = (LTerm **)arena_alloc(c->arena, 3u * sizeof(LTerm *));
    if (!g->args) { c->oom = 1; return NULL; }
    for (i = 0; i < 3; i++) {
        g->args[i] = pat[i];
        term_absorb(g, pat[i]);
    }
    g->nargs = 3;
    if (pat[1] && pat[1]->kind == LT_ATOM) g->sym = pat[1]->id;
    return g;
}

static LGoal *lg_rules(LogicCtx *c, LTerm **pat, int depth)
{
    LGoal *g = lg_new(c, LG_RULES);
    int i;
    if (!g) return NULL;
    g->args = (LTerm **)arena_alloc(c->arena, 3u * sizeof(LTerm *));
    if (!g->args) { c->oom = 1; return NULL; }
    for (i = 0; i < 3; i++) {
        g->args[i] = pat[i];
        term_absorb(g, pat[i]);
    }
    g->nargs = 3;
    g->depth = (unsigned short)depth;
    if (pat[1] && pat[1]->kind == LT_ATOM) g->sym = pat[1]->id;
    return g;
}

/* ================= 求值 ================= */

static LStream *goal_eval(LogicCtx *c, LGoal *g, LState st);
static LStream *th_run(LogicCtx *c, LThunk *t);
static LStream *stream_mplus(LogicCtx *c, LStream *a, LThunk *b);

/* 合取的结果 = 对前一个目标的每个解状态，应用后一个目标，把结果连起来。
 *
 * bind(cons(st, rest), g) = mplus(eval(g, st), delay(bind(rest, g)))
 *
 * 这里曾经写成"直接把 st 当结果返回"，等于后一个目标根本没跑——
 * 单看每个目标的解都对，合起来就全是未绑定变量。合取的全部力量就在这一行。 */
static LStream *stream_bind(LogicCtx *c, LStream *s, LGoal *g)
{
    LStream *head;
    LThunk *rest;

    if (!s) return NULL;

    head = goal_eval(c, g, s->st);
    if (!head) {
        /* 这个状态过不了后一个目标，跳到下一个源状态 */
        return s->rest ? stream_bind(c, th_run(c, s->rest), g) : NULL;
    }

    rest = th_new(c, TH_BIND);
    if (!rest) return head;
    rest->g = g;
    rest->src = s->rest;
    return stream_mplus(c, head, rest);
}

/* 交错：给 a 的头，下一次先跑 b。
 * 这一行"交换"就是 Or 公平性的全部所在——不交换的话，a 无限时 b 永远轮不到。 */
static LStream *stream_mplus(LogicCtx *c, LStream *a, LThunk *b)
{
    LStream *head = a;
    LThunk *th;

    if (!head) return b ? th_run(c, b) : NULL;
    th = th_new(c, TH_MPLUS);
    if (!th) return NULL;
    th->src  = head->rest;
    th->src2 = b;
    return st_cons(c, head->st, th);
}

static int tri_match(LogicCtx *c, LState *st, LTerm **pat, const int tri[3])
{
    int i;

    for (i = 0; i < 3; i++) {
        LTerm *p = walk(st->subst, pat[i]);
        if (!p) return -1;
        if (p->kind == LT_VAR) {
            LState ns;
            LTerm *a = lt_atom(c, tri[i]);
            if (!a) return -1;
            if (bind_var(c, *st, p->id, a, &ns) != 0) return -1;
            *st = ns;
        } else if (p->kind == LT_ATOM) {
            if (p->id != tri[i]) return -1;
        } else {
            return -1;
        }
    }
    return 0;
}

static LStream *fact_scan(LogicCtx *c, LState st, LTerm **pat, int from)
{
    Brain *b = c->b;
    int i;

    for (i = from; i < b->fact_count; i++) {
        const Fact *f = &b->facts[i];
        LState ns = st;
        LThunk *th;

        /* 正向事实才算"事实"。判假的事实是"已知不成立"，
         * 它在这里不是解，而是 Not 的依据。 */
        if (f->polarity != 1) continue;
        if (tri_match(c, &ns, pat, f->tri) != 0) continue;

        th = th_new(c, TH_FACT);
        if (!th) return NULL;
        th->st  = st;
        th->pat = pat;
        th->from = i + 1;
        return st_cons(c, ns, th);
    }
    return NULL;
}

static LTerm *slot_term(LogicCtx *c, int slot, LTerm **v)
{
    if (AIC_IS_VAR(slot)) return v[AIC_VAR_SLOT(slot)];
    if (slot == AIC_WILDCARD) return lt_fresh(c);   /* 每处占位独立，不接受绑定 */
    return lt_atom(c, slot);
}

/* 前提的展开方式：事实 ∪ 规则结论。
 * 只查事实会漏掉多步推演，只查规则会漏掉外部输入的事实。 */
static LGoal *lg_rules_or_fact(LogicCtx *c, LTerm **pat, int depth)
{
    LGoal *f = lg_fact(c, pat);
    LGoal *r;
    if (!f) return NULL;
    if (depth > c->max_depth) return f;
    r = lg_rules(c, pat, depth);
    if (!r) return f;
    return lg_or(c, f, r);
}

static LGoal *rule_goal(LogicCtx *c, const Rule *r, LTerm **q, int depth,
                        LTerm **vout)
{
    LGoal *kids[AIC_PREMISE_CAP + 1];
    LTerm *con[3];
    int n = 0, i;

    if (depth > c->max_depth) return NULL;

    for (i = 0; i < AIC_BIND_CAP; i++) {
        vout[i] = lt_fresh(c);
        if (!vout[i]) return NULL;
    }

    for (i = 0; i < r->premise_count && i < AIC_PREMISE_CAP; i++) {
        LTerm *pat[3];
        LGoal *fact, *sub;

        pat[0] = slot_term(c, r->premises[i][0], vout);
        pat[1] = slot_term(c, r->premises[i][1], vout);
        pat[2] = slot_term(c, r->premises[i][2], vout);
        if (!pat[0] || !pat[1] || !pat[2]) return NULL;

        fact = lg_fact(c, pat);
        if (!fact) return NULL;

        /* 否定前提 -> Not(合一目标)。翻译器必须识别极性，
         * 当成普通前提就是把"除非"读成"只要"，语义直接反了。 */
        if (r->premise_polarity[i] < 0) {
            sub = lg_not(c, lg_rules_or_fact(c, pat, depth + 1));
            if (!sub) return NULL;
        } else {
            sub = lg_rules_or_fact(c, pat, depth + 1);
            if (!sub) return NULL;
        }
        kids[n++] = sub;
    }

    con[0] = slot_term(c, r->conclusion[0], vout);
    con[1] = slot_term(c, r->conclusion[1], vout);
    con[2] = slot_term(c, r->conclusion[2], vout);
    if (!con[0] || !con[1] || !con[2]) return NULL;

    kids[n] = lg_unify3(c, con, q);
    if (!kids[n]) return NULL;
    n++;

    return lg_and(c, kids, n);
}

static LStream *rules_scan(LogicCtx *c, LState st, LGoal *g, int from)
{
    Brain *b = c->b;
    int i;

    for (i = from; i < b->rule_count; i++) {
        const Rule *r = &b->rules[i];
        LTerm *v[AIC_BIND_CAP];
        LGoal *rg;
        LState s2 = st;
        LStream *r1;
        int k;

        if (!r->active) continue;
        if (r->type_conflict) continue;
        if (r->conclusion_polarity < 0) continue;   /* 本路径只证"为真" */
        if (g->sym >= 0 && r->conclusion[1] != g->sym) continue;
        if (g->depth > c->max_depth) continue;

        rg = rule_goal(c, r, g->args, g->depth, v);
        if (!rg) continue;

        /* 规则变量的类型约束进约束集合：绑定时才判定，不提前拒。
         * 这是回溯路径能跟前向链的类型门禁对齐的原因。 */
        for (k = 0; k < AIC_BIND_CAP; k++) {
            if (r->var_type[k] > TYPE_ANY && v[k])
                s2.cons = lcon_new(c, s2.cons, LC_TYPE, v[k]->id, r->var_type[k], NULL);
        }

        r1 = goal_eval(c, rg, s2);
        if (r1) {
            LThunk *rest = th_new(c, TH_RULES);
            if (!rest) return r1;
            rest->g = g;
            rest->st = st;
            rest->from = i + 1;
            return stream_mplus(c, r1, rest);
        }
    }
    return NULL;
}

static int lg_conflict(LogicCtx *c, LGoal *g, LState st);

static int term_conflict(LogicCtx *c, LTerm *a, LTerm *b, const LBind *s)
{
    int i;
    a = walk(s, a);
    b = walk(s, b);
    if (!a || !b) return 0;
    if (a->kind == LT_VAR || b->kind == LT_VAR) return 0;

    if (a->kind == LT_ATOM && b->kind == LT_ATOM) return a->id != b->id;
    if (a->kind == LT_CONS && b->kind == LT_CONS) {
        if (a->id != b->id || a->arity != b->arity) return 1;
        for (i = 0; i < a->arity; i++)
            if (term_conflict(c, a->args[i], b->args[i], s)) return 1;
        return 0;
    }
    return 1;
}

/* 只做确定性判定：函子冲突、元数冲突、常量不等、类型不符。
 * 不做搜索——所以剪掉的必然是无解分支，不会误伤合法解。 */
static int lg_conflict(LogicCtx *c, LGoal *g, LState st)
{
    int i;

    if (!g) return 0;
    switch (g->kind) {
    case LG_FAIL: return 1;
    case LG_UNIFY: return term_conflict(c, g->args[0], g->args[1], st.subst);
    case LG_AND:
        for (i = 0; i < g->nkids; i++) if (lg_conflict(c, g->kids[i], st)) return 1;
        return 0;
    case LG_OR: {
        int both = 1;
        for (i = 0; i < g->nkids; i++)
            if (!lg_conflict(c, g->kids[i], st)) both = 0;
        return both;
    }
    case LG_FACT:
    case LG_RULES: {
        LTerm *p = walk(st.subst, g->args[1]);
        if (!p) return 0;
        /* 谓词位置已定且与目标不同 -> 确定无解 */
        if (g->sym >= 0 && p->kind == LT_ATOM && p->id != g->sym) return 1;
        /* 主语/宾语若已绑定为复合项（本工程里不会出现），一律判冲突 */
        for (i = 0; i < 3; i++) {
            LTerm *t = walk(st.subst, g->args[i]);
            if (t && t->kind == LT_CONS) return 1;
        }
        return 0;
    }
    default:
        return 0;
    }
}

static LStream *stream_guard(LogicCtx *c, LStream *s, LGoal **rest, int nrest)
{
    while (s) {
        int bad = 0, i;
        for (i = 0; i < nrest && !bad; i++)
            if (lg_conflict(c, rest[i], s->st)) bad = 1;

        if (!bad) {
            LThunk *th = th_new(c, TH_GUARD);
            LGoal **keep;
            if (!th) return s;
            keep = (LGoal **)arena_alloc(c->arena, (size_t)nrest * sizeof(LGoal *));
            if (!keep) { c->oom = 1; return s; }
            for (i = 0; i < nrest; i++) keep[i] = rest[i];
            th->src = s->rest;
            th->rest = keep;
            th->nrest = nrest;
            return st_cons(c, s->st, th);
        }
        c->pruned++;
        s = s->rest ? th_run(c, s->rest) : NULL;
    }
    return NULL;
}

static LStream *and_eval(LogicCtx *c, LGoal *g, LState st)
{
    LStream *r = goal_eval(c, g->kids[0], st);
    int i;

    for (i = 1; i < g->nkids && r; i++) {
        if (c->heur & AIC_HEUR_PROPAGATE)
            r = stream_guard(c, r, g->kids + i, g->nkids - i);
        r = stream_bind(c, r, g->kids[i]);
    }
    return r;
}

static LStream *th_run(LogicCtx *c, LThunk *t)
{
    if (!t) return NULL;
    if (++c->steps > c->step_cap) { c->truncated = 1; return NULL; }

    switch (t->kind) {
    case TH_EVAL:
        return goal_eval(c, t->g, t->st);
    case TH_BIND: {
        LStream *rest = t->src ? th_run(c, t->src) : NULL;
        return stream_bind(c, rest, t->g);
    }
    case TH_MPLUS: {
        LStream *b = t->src2 ? th_run(c, t->src2) : NULL;
        return stream_mplus(c, b, t->src);
    }
    case TH_FACT:
        return fact_scan(c, t->st, t->pat, t->from);
    case TH_RULES:
        return rules_scan(c, t->st, t->g, t->from);
    case TH_GUARD: {
        LStream *rest = t->src ? th_run(c, t->src) : NULL;
        return stream_guard(c, rest, t->rest, t->nrest);
    }
    default:
        return NULL;
    }
}

static LStream *goal_eval(LogicCtx *c, LGoal *g, LState st)
{
    if (!g) return NULL;
    if (++c->steps > c->step_cap) { c->truncated = 1; return NULL; }

    switch (g->kind) {
    case LG_FAIL: return NULL;
    case LG_TRUE: return st_cons(c, st, NULL);

    case LG_UNIFY: {
        LState out;
        if (lunify(c, st, g->args[0], g->args[1], &out) != 0) return NULL;
        return st_cons(c, out, NULL);
    }
    case LG_AND: return and_eval(c, g, st);

    case LG_OR: {
        LStream *a = goal_eval(c, g->kids[0], st);
        LThunk *b = th_new(c, TH_EVAL);
        if (!b) return a;
        b->g = g->kids[1];
        b->st = st;
        return stream_mplus(c, a, b);
    }
    case LG_FRESH: {
        LTerm *v = lt_fresh(c);
        LGoal *sub;
        if (!v) return NULL;
        sub = g->mk(g->mkctx, v);
        return goal_eval(c, sub, st);
    }
    case LG_NOT: {
        /* "若产出任何解则失败"——取到第一个就够，不需要穷尽。
         * 真正需要穷尽的是"无解"那一侧，由 step_cap 兜住左递归。 */
        LStream *probe = goal_eval(c, g->kids[0], st);
        if (probe) return NULL;
        return st_cons(c, st, NULL);
    }
    case LG_FACT:  return fact_scan(c, st, g->args, 0);
    case LG_RULES: return rules_scan(c, st, g, 0);
    default: return NULL;
    }
}

/* ================= 运行与 Reify ================= */

/* 延迟出现检查下的环检测：X→f(X) 时 walk 会一直返回 f(X)，
 * 递归到深度上限就说明套住了。作废该解，而不是让查询挂死。 */
static int reify_cycle(LogicCtx *c, LState st, LTerm *t, int depth)
{
    int i;
    t = walk(st.subst, t);
    if (!t) return 0;
    if (t->kind == LT_VAR) return 0;
    if (depth > 256) return 1;
    if (t->kind == LT_CONS)
        for (i = 0; i < t->arity; i++)
            if (reify_cycle(c, st, t->args[i], depth + 1)) return 1;
    return 0;
}

static int logic_run(LogicCtx *c, LGoal *g, LTerm **watch, int nwatch, int max,
                     LogicSink sink, void *ud)
{
    size_t mark = c->arena->offset;
    LState s0;
    LStream *s;
    int n = 0;

    s0.subst = NULL;
    s0.cons = NULL;
    if (nwatch > LG_VARS_CAP) nwatch = LG_VARS_CAP;

    s = goal_eval(c, g, s0);

    while (s && (max <= 0 || n < max)) {
        const LTerm *vals[LG_VARS_CAP];
        int i, ok = 1;

        for (i = 0; i < nwatch; i++) {
            if (c->occurs_mode == AIC_OCCURS_DEFERRED) {
                if (reify_cycle(c, s->st, watch[i], 0)) { ok = 0; break; }
            }
            vals[i] = walk(s->st.subst, watch[i]);
        }
        if (ok) {
            n++;
            if (sink && sink(ud, vals, nwatch) != 0) break;
        } else {
            c->cycles++;
        }

        s = s->rest ? th_run(c, s->rest) : NULL;
        if (c->oom || c->truncated) break;
    }

    c->solutions += n;
    c->arena->offset = mark;   /* 单次查询一次性回收，不留残留 */
    return n;
}

/* ================= 项文本 ================= */

const char *logic_term_text(const LogicCtx *c, const LTerm *t,
                            char *out, size_t cap)
{
    size_t used = 0;
    int i;

    if (!out || cap == 0) return "";
    out[0] = '\0';
    if (!t) { snprintf(out, cap, "<null>"); return out; }

    if (t->kind == LT_VAR) {
        snprintf(out, cap, "_G%d", t->id);
        return out;
    }
    if (t->kind == LT_ATOM) {
        snprintf(out, cap, "%s", engine_sym_text(c->b, t->id));
        return out;
    }
    if (t->id == LT_FUN_FACT) {
        for (i = 0; i < t->arity; i++) {
            char sub[256];
            logic_term_text(c, t->args[i], sub, sizeof(sub));
            used += (size_t)snprintf(out + used, used < cap ? cap - used : 0,
                                     "%s%s", i ? "|" : "", sub);
            if (used >= cap) break;
        }
        return out;
    }
    snprintf(out, cap, "f%d(", t->id);
    used = strlen(out);
    for (i = 0; i < t->arity; i++) {
        char sub[256];
        logic_term_text(c, t->args[i], sub, sizeof(sub));
        used += (size_t)snprintf(out + used, used < cap ? cap - used : 0,
                                 "%s%s", i ? "," : "", sub);
        if (used >= cap) break;
    }
    if (used < cap) snprintf(out + used, cap - used, ")");
    return out;
}

/* ================= 上下文 ================= */

unsigned logic_heur_from_env(void)
{
    const char *v = getenv("AIC_HEUR");
    if (!v || !*v) return 0;
    return (unsigned)(atoi(v) & (int)AIC_HEUR_ALL);
}

LogicCtx *logic_ctx_new(Brain *b, unsigned heur, int occurs_mode)
{
    LogicCtx *c;

    if (!b) return NULL;
    c = (LogicCtx *)calloc(1, sizeof(LogicCtx));
    if (!c) return NULL;

    /* 回溯查询要造成千上万个项与置换节点，1MB 的池撑不住。
     * 扩到 16MB，只加容量不动 offset，回收仍是 O(1)。 */
    if (arena_reserve(&b->arena, 16u * 1024u * 1024u) != 0) {
        free(c);
        return NULL;
    }

    c->b = b;
    c->arena = &b->arena;
    c->heur = heur;
    c->occurs_mode = occurs_mode;
    c->max_depth = 8;
    c->step_cap = 20000000L;
    c->mark = b->arena.offset;
    return c;
}

void logic_ctx_free(LogicCtx *c)
{
    if (!c) return;
    if (c->arena && c->arena->offset > c->mark) c->arena->offset = c->mark;
    free(c);
}

void logic_ctx_stats(const LogicCtx *c, char *out, size_t cap)
{
    if (!c || !out) return;
    snprintf(out, cap,
             "步数=%ld 剪枝=%ld 解=%ld 环解作废=%ld%s",
             c->steps, c->pruned, c->solutions, c->cycles,
             c->truncated ? " 已达步数上限" : "");
}

/* ================= 查询 ================= */

/* 去重表容量。解数超过它以后只能照实打印、不再去重，
 * 所以 nseen（已报解的序号）与 stored（表里实际存了几条）必须分开记：
 * 早先版本拿 nseen 当数组上界遍历，解数一过 128 就越界读表（UBSan 能当场揪出）。 */
#define QUERY_SEEN_CAP 256

typedef struct {
    LogicCtx   *c;
    LTerm      *watch[4];
    const char *name[4];
    int         n;
    char        seen[QUERY_SEEN_CAP][256];
    int         nseen;      /* 已报出的解序号（含未去重的） */
    int         stored;     /* seen 里真实写入了多少条 */
    int         dup;
    int         spill;      /* 表满之后又来了新解：去重能力已失效 */
} QueryCtx;

static int query_sink(void *ud, const LTerm *const *vals, int n)
{
    QueryCtx *q = (QueryCtx *)ud;
    char line[512], buf[256];
    size_t used = 0;
    int i, dup = 0;

    line[0] = '\0';
    for (i = 0; i < n; i++) {
        logic_term_text(q->c, vals[i], buf, sizeof(buf));
        used += (size_t)snprintf(line + used,
                                 used < sizeof(line) ? sizeof(line) - used : 0,
                                 "%s%s=%s", i ? ", " : "", q->name[i], buf);
        if (used >= sizeof(line)) break;
    }

    /* 只遍历真实写入过的条目：stored 才是数组上界 */
    for (i = 0; i < q->stored; i++)
        if (strcmp(q->seen[i], line) == 0) { dup = 1; break; }

    /* 事实与规则结论可能重叠（同一条三元组既被外部断言过、又能被规则推出），
     * 那是同一条知识，不该当两个解报两遍。 */
    if (dup) { q->dup++; return 0; }
    if (q->stored < QUERY_SEEN_CAP) {
        snprintf(q->seen[q->stored], 256, "%s", line);
        q->stored++;
    } else {
        q->spill = 1;
    }
    q->nseen++;
    printf("  解%d: %s\n", q->nseen, line);
    return 0;
}

int logic_query_cli(Brain *b, const char *spec, int max, unsigned heur)
{
    static const char *slot_name[4] = { "X", "Y", "Z", "W" };
    LogicCtx *c;
    QueryCtx q;
    char buf[512], *p[3], *save = NULL;
    LTerm *pat[3];
    LTerm *vslot[4] = { NULL, NULL, NULL, NULL };
    LGoal *goal;
    int i, n;

    if (!b || !spec) return -1;

    snprintf(buf, sizeof(buf), "%s", spec);
    p[0] = strtok_r(buf, "|", &save);
    p[1] = strtok_r(NULL, "|", &save);
    p[2] = strtok_r(NULL, "|", &save);
    if (!p[0] || !p[1] || !p[2]) return -1;

    c = logic_ctx_new(b, heur, AIC_OCCURS_IMMEDIATE);
    if (!c) return -1;

    memset(&q, 0, sizeof(q));
    q.c = c;

    for (i = 0; i < 3; i++) {
        int slot = -1;

        if (strcmp(p[i], "X") == 0) slot = 0;
        else if (strcmp(p[i], "Y") == 0) slot = 1;
        else if (strcmp(p[i], "Z") == 0) slot = 2;
        else if (strcmp(p[i], "W") == 0) slot = 3;

        if (slot >= 0) {
            /* 同名多次出现必须是同一个变量："X|同源|X" 问的是
             * "谁跟自己同源"，不是两个互不相干的自由变量。 */
            if (!vslot[slot]) vslot[slot] = lt_fresh(c);
            if (!vslot[slot]) { logic_ctx_free(c); return -1; }
            pat[i] = vslot[slot];
        } else if (strcmp(p[i], "*") == 0) {
            pat[i] = lt_fresh(c);        /* 匿名占位，不接受绑定 */
            if (!pat[i]) { logic_ctx_free(c); return -1; }
        } else {
            int sym = engine_sym_find(b, p[i]);
            if (sym <= 0) {
                printf("未知符号: %s（符号表里没有这个名字，查询不成立）\n", p[i]);
                logic_ctx_free(c);
                return -1;
            }
            pat[i] = lt_atom(c, sym);
            if (!pat[i]) { logic_ctx_free(c); return -1; }
        }
    }

    for (i = 0; i < 4; i++) {
        if (!vslot[i]) continue;
        q.watch[q.n] = vslot[i];
        q.name[q.n] = slot_name[i];
        q.n++;
    }

    printf("\n========== 回溯查询 ==========\n");
    printf("查询: %s   启发=%u  最大解数=%d\n", spec, heur, max);

    goal = lg_rules_or_fact(c, pat, 0);
    if (!goal) { logic_ctx_free(c); return -1; }

    n = logic_run(c, goal, q.watch, q.n, max, query_sink, &q);

    {
        char st[256];
        logic_ctx_stats(c, st, sizeof(st));
        /* 报去重后的条数：同一个解从多条路径得出，对使用者仍是一条知识 */
        printf("共 %d 个解；%s\n", q.nseen, st);
        if (q.spill)
            printf("（去重表上限 %d 条已满，此后只按原样列出，不再判重）\n",
                   QUERY_SEEN_CAP);
    }
    logic_ctx_free(c);
    return n;
}

/* ================= 与前向链对拍（不变量 6） =================
 *
 * 前向链说"这条结论成立"，回溯就必须能把它重证一遍；
 * 反过来，回溯在前向链已经算完的闭包上再查，不应该多出前向链没有的东西——
 * 但因为回溯是按需展开、前向是饱和展开，两者只在"共同可达"的范围内可比。
 * 所以这里做的是单向但严格的一侧：前向推出的每一条正结论，回溯必须能证。
 */

int logic_crosscheck(Brain *b, int verbose)
{
    LogicCtx *c;
    int i, bad = 0, checked = 0;
    size_t loop_mark;

    if (!b) return 0;
    c = logic_ctx_new(b, 0, AIC_OCCURS_IMMEDIATE);
    if (!c) return 0;

    /* 每条结论都重新构造查询项；从同一水位起步，避免几千条结论累积把池撑爆 */
    loop_mark = c->arena->offset;

    for (i = 0; i < b->fact_count; i++) {
        const Fact *f = &b->facts[i];
        LTerm *pat[3];
        LGoal *goal;
        int n;

        if (f->polarity != 1) continue;
        if (f->origin_rule < 0) continue;      /* 只看推出来的，不看外部输入 */

        c->arena->offset = loop_mark;
        pat[0] = lt_atom(c, f->tri[0]);
        pat[1] = lt_atom(c, f->tri[1]);
        pat[2] = lt_atom(c, f->tri[2]);
        if (!pat[0] || !pat[1] || !pat[2]) { bad++; break; }

        goal = lg_rules_or_fact(c, pat, 0);
        if (!goal) { bad++; break; }

        n = logic_run(c, goal, NULL, 0, 1, NULL, NULL);
        checked++;
        if (n <= 0) {
            bad++;
            if (verbose)
                printf("  [不一致] 前向链推出 %s|%s|%s，回溯查不到\n",
                       engine_sym_text(b, f->tri[0]),
                       engine_sym_text(b, f->tri[1]),
                       engine_sym_text(b, f->tri[2]));
        }
        if (c->truncated) break;
    }

    if (verbose)
        printf("[对拍] 前向结论 %d 条，回溯无法重证 %d 条%s\n",
               checked, bad, c->truncated ? "（搜索达上限，未跑完）" : "");
    logic_ctx_free(c);
    return bad;
}

/* ================= 不变量自检 ================= */

/* 不变量 3 要比较"两种启发下解集是否相等"。
 * 容量必须 >= query_set 的采样上限（64），否则第 33 条以后的解根本没进表，
 * 比较就成了"前 32 条相同即相等"——那是把测试本身做松了，不是把引擎做对了。 */
#define SOLSET_CAP 64

typedef struct {
    LogicCtx *c;
    char      s[SOLSET_CAP][256];
    int       n;       /* 解总数（可能大于 CAP） */
    int       spill;   /* 有解没能进表 */
} SolSet;

static int collect_sink(void *ud, const LTerm *const *vals, int n)
{
    SolSet *set = (SolSet *)ud;
    char line[256], buf[128];
    size_t used = 0;
    int i;

    line[0] = '\0';
    for (i = 0; i < n; i++) {
        logic_term_text(set->c, vals[i], buf, sizeof(buf));
        used += (size_t)snprintf(line + used,
                                 used < sizeof(line) ? sizeof(line) - used : 0,
                                 "%s%s", i ? "," : "", buf);
        if (used >= sizeof(line)) break;
    }
    if (set->n < SOLSET_CAP) snprintf(set->s[set->n], 256, "%s", line);
    else set->spill = 1;
    set->n++;
    return 0;
}

static int cmp_str(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

/* 用一个查询在指定启发下跑一遍，解集排序后写入 out */
static int query_set(Brain *b, const char *spec, unsigned heur, SolSet *out)
{
    char buf[512], *p[3], *save = NULL;
    LTerm *pat[3];
    LTerm *v[4] = { NULL, NULL, NULL, NULL };
    LTerm *watch[4];
    const char *name[4];
    LogicCtx *c;
    LGoal *goal;
    int i, nw = 0, n;

    memset(out, 0, sizeof(*out));
    c = logic_ctx_new(b, heur, AIC_OCCURS_IMMEDIATE);
    if (!c) return -1;
    out->c = c;

    snprintf(buf, sizeof(buf), "%s", spec);
    p[0] = strtok_r(buf, "|", &save);
    p[1] = strtok_r(NULL, "|", &save);
    p[2] = strtok_r(NULL, "|", &save);
    if (!p[0] || !p[1] || !p[2]) { logic_ctx_free(c); return -1; }

    for (i = 0; i < 3; i++) {
        int slot = -1;
        if (strcmp(p[i], "X") == 0) slot = 0;
        else if (strcmp(p[i], "Y") == 0) slot = 1;
        else if (strcmp(p[i], "Z") == 0) slot = 2;
        else if (strcmp(p[i], "W") == 0) slot = 3;

        if (slot >= 0) {
            if (!v[slot]) v[slot] = lt_fresh(c);
            pat[i] = v[slot];
        } else if (strcmp(p[i], "*") == 0) {
            pat[i] = lt_fresh(c);
        } else {
            pat[i] = lt_atom(c, engine_sym_find(b, p[i]));
        }
        if (!pat[i]) { logic_ctx_free(c); return -1; }
    }

    for (i = 0; i < 4; i++) {
        if (!v[i]) continue;
        watch[nw] = v[i];
        name[nw] = "V";
        nw++;
    }
    (void)name;

    goal = lg_rules_or_fact(c, pat, 0);
    if (!goal) { logic_ctx_free(c); return -1; }

    n = logic_run(c, goal, watch, nw, 64, collect_sink, out);
    qsort(out->s, (size_t)(out->n < SOLSET_CAP ? out->n : SOLSET_CAP), 256, cmp_str);
    if (n < 0) n = 0;
    logic_ctx_free(c);
    out->c = NULL;
    return n;
}

static int same_solution_set(const SolSet *a, const SolSet *b)
{
    int n = a->n < SOLSET_CAP ? a->n : SOLSET_CAP;
    int m = b->n < SOLSET_CAP ? b->n : SOLSET_CAP;
    int i;

    if (a->n != b->n) return 0;
    /* 有一条解没能进表，就不能声称"解集相等"——宁可判不等，也不放过 */
    if (a->spill || b->spill) return 0;
    for (i = 0; i < n && i < m; i++)
        if (strcmp(a->s[i], b->s[i]) != 0) return 0;
    return 1;
}

/* --- 1. 变量自引用合一必失败 --- */
static int t_occurs(Brain *b)
{
    LogicCtx *c = logic_ctx_new(b, 0, AIC_OCCURS_IMMEDIATE);
    LTerm *v, *args[1], *f;
    LState s, o;
    int rc;

    if (!c) return 1;
    v = lt_fresh(c);
    args[0] = v;
    f = lt_cons(c, LT_FUN_FACT, 1, args);
    s.subst = NULL; s.cons = NULL;
    if (!v || !f) { logic_ctx_free(c); return 1; }
    rc = (lunify(c, s, v, f, &o) == 0) ? 1 : 0;
    logic_ctx_free(c);
    return rc;
}

/* --- 2. Or 交错：第一分支无限时，第二分支仍须产出解 --- */
static int t_interleave(Brain *b)
{
    LogicCtx *c = logic_ctx_new(b, 0, AIC_OCCURS_IMMEDIATE);
    LGoal *ga, *gb, *root;
    LTerm *v;
    int sym, n, rc = 1;

    if (!c) return 1;
    sym = engine_sym_find(b, "文件A");
    if (sym <= 0) { logic_ctx_free(c); return 1; }

    /* ga = Or(true, ga)：解无限多，且永远轮不到"结束" */
    ga = lg_new(c, LG_OR);
    if (!ga) { logic_ctx_free(c); return 1; }
    ga->kids = (LGoal **)arena_alloc(c->arena, 2u * sizeof(LGoal *));
    ga->kids[0] = lg_true(c);
    ga->kids[1] = ga;
    ga->nkids = 2;

    v = lt_fresh(c);
    gb = lg_unify(c, v, lt_atom(c, sym));
    root = lg_or(c, ga, gb);
    if (!gb || !root) { logic_ctx_free(c); return 1; }

    /* 取两个解：第二个必须来自 gb，而不是在 ga 里无限打转 */
    n = logic_run(c, root, &v, 1, 2, NULL, NULL);
    if (n == 2 && !c->truncated) rc = 0;
    logic_ctx_free(c);
    return rc;
}

/* --- 3. 启发开关任意组合，解集合完全相等 --- */
static int t_heur_equal(Brain *b)
{
    static const unsigned hs[] = { 0, 1, 2, 4, 3, 5, 6, 7 };
    SolSet base;
    size_t i;

    if (query_set(b, "X|需二次核验|Y", 0, &base) <= 0) return 1;
    for (i = 0; i < sizeof(hs) / sizeof(hs[0]); i++) {
        SolSet cur;
        if (query_set(b, "X|需二次核验|Y", hs[i], &cur) < 0) return 1;
        if (!same_solution_set(&base, &cur)) return 1;
    }
    return 0;
}

/* --- 4. State 不可变：调用前后结构等价 --- */
static int t_state_immutable(Brain *b)
{
    LogicCtx *c = logic_ctx_new(b, 0, AIC_OCCURS_IMMEDIATE);
    LState s, o;
    LBind snap;
    LTerm *v, *a;
    int rc;

    if (!c) return 1;
    v = lt_fresh(c);
    a = lt_atom(c, engine_sym_find(b, "文件B"));
    if (!v || !a) { logic_ctx_free(c); return 1; }

    s.subst = lbind_new(c, NULL, v->id, a);
    s.cons  = NULL;
    snap = *s.subst;

    o = s;
    (void)lunify(c, s, v, a, &o);      /* 无论成败，都不得改动 s */

    rc = (s.subst->var != snap.var || s.subst->term != snap.term ||
          s.subst->next != snap.next) ? 1 : 0;
    logic_ctx_free(c);
    return rc;
}

/* --- 5. arena 单次查询后无残留 --- */
static int t_arena_clean(Brain *b)
{
    LogicCtx *c = logic_ctx_new(b, 0, AIC_OCCURS_IMMEDIATE);
    LTerm *v;
    LGoal *g;
    size_t after, before;
    int rc;

    if (!c) return 1;
    v = lt_fresh(c);
    g = lg_unify(c, v, lt_atom(c, engine_sym_find(b, "文件A")));
    if (!g) { logic_ctx_free(c); return 1; }

    before = c->arena->offset;
    (void)logic_run(c, g, &v, 1, 0, NULL, NULL);
    after = c->arena->offset;
    rc = (after == before) ? 0 : 1;
    logic_ctx_free(c);
    return rc;
}

/* --- 6. 同一规则走前向链与走回溯查询，结论一致 --- */
static int t_crosscheck(Brain *b)
{
    return logic_crosscheck(b, 0) == 0 ? 0 : 1;
}

/* --- 7. 置换链共享：新增绑定不复制旧链 --- */
static int t_chain_share(Brain *b)
{
    LogicCtx *c = logic_ctx_new(b, 0, AIC_OCCURS_IMMEDIATE);
    const LBind *l0, *l1;
    LTerm *a;
    size_t m0, m1, m2;
    int rc;

    if (!c) return 1;
    a = lt_atom(c, engine_sym_find(b, "文件A"));
    if (!a) { logic_ctx_free(c); return 1; }

    m0 = c->arena->offset;
    l0 = lbind_new(c, NULL, 1, a);
    m1 = c->arena->offset;
    l1 = lbind_new(c, l0, 2, a);
    m2 = c->arena->offset;

    /* 旧链节点地址不变；新增只多出一个节点，不是整表复制 */
    rc = (l1->next != l0) ? 1 : 0;
    if (rc == 0 && (m2 - m1) != (m1 - m0)) rc = 1;
    logic_ctx_free(c);
    return rc;
}

/* --- 8. Not 幂等性（限定：只在可满足性上等价） --- */
static int t_not_not(Brain *b)
{
    LogicCtx *c = logic_ctx_new(b, 0, AIC_OCCURS_IMMEDIATE);
    LGoal *tt, *ff;
    int n1, n2, rc = 1;

    if (!c) return 1;
    tt = lg_not(c, lg_not(c, lg_true(c)));
    ff = lg_not(c, lg_not(c, lg_fail(c)));
    n1 = tt ? logic_run(c, tt, NULL, 0, 4, NULL, NULL) : -1;
    n2 = ff ? logic_run(c, ff, NULL, 0, 4, NULL, NULL) : -1;

    /* Not(Not(true)) 有解，Not(Not(false)) 无解：可满足性一致。
     * 注意这只在 ground 目标上成立——含自由变量时 Not 丢掉了绑定，
     * 两者解集本来就不相同，这里不假装它相同。 */
    if (n1 == 1 && n2 == 0) rc = 0;
    logic_ctx_free(c);
    return rc;
}

/* --- 9. 否定前提翻译完整性 --- */
static int t_neg_translate(Brain *b)
{
    LogicCtx *c = logic_ctx_new(b, 0, AIC_OCCURS_IMMEDIATE);
    Rule r;
    LTerm *q[3], *v[AIC_BIND_CAP];
    LGoal *rg;
    int h, need, rc;

    if (!c) return 1;
    h = engine_sym_find(b, "哈希一致");
    need = engine_sym_find(b, "需二次核验");
    if (h <= 0 || need <= 0) { logic_ctx_free(c); return 1; }

    memset(&r, 0, sizeof(r));
    snprintf(r.rule_id, sizeof(r.rule_id), "SELFTEST_NEG");
    r.premises[0][0] = AIC_VAR_X;
    r.premises[0][1] = h;
    r.premises[0][2] = AIC_VAR_Y;
    r.premise_polarity[0] = -1;              /* 除非…… */
    r.premise_count = 1;
    r.conclusion[0] = AIC_VAR_X;
    r.conclusion[1] = need;
    r.conclusion[2] = AIC_VAR_Y;
    r.conclusion_polarity = 1;

    q[0] = lt_fresh(c);
    q[1] = lt_atom(c, need);
    q[2] = lt_fresh(c);

    rg = rule_goal(c, &r, q, 0, v);
    rc = (rg && goal_has_not(rg)) ? 0 : 1;
    logic_ctx_free(c);
    return rc;
}

/* --- 10. 约束传播不误伤：剪枝开关开/关解集一致 --- */
static int t_propagate_safe(Brain *b)
{
    SolSet a, c2;

    if (query_set(b, "X|需二次核验|Y", 0, &a) < 0) return 1;
    if (query_set(b, "X|需二次核验|Y", AIC_HEUR_PROPAGATE, &c2) < 0) return 1;
    return same_solution_set(&a, &c2) ? 0 : 1;
}

/* --- 11. 延迟出现检查与立即检查对拍（循环解被排除） --- */
static int t_occurs_parity(Brain *b)
{
    int mode, results[2];

    for (mode = 0; mode < 2; mode++) {
        LogicCtx *c = logic_ctx_new(b, 0, mode);
        LTerm *v, *args[1], *f;
        LGoal *g;
        if (!c) return 1;
        v = lt_fresh(c);
        args[0] = v;
        f = lt_cons(c, LT_FUN_FACT, 1, args);
        g = lg_unify(c, v, f);
        results[mode] = g ? logic_run(c, g, &v, 1, 4, NULL, NULL) : -1;
        logic_ctx_free(c);
    }
    /* 两种实现都必须给出 0 个解：自引用不成立 */
    return (results[0] == 0 && results[1] == 0) ? 0 : 1;
}

/* --- 12. 左递归如实上报：翻译器必须看见它，不能假装没有 --- */
static int t_left_recursion(Brain *b)
{
    int i, j, n = 0;

    for (i = 0; i < b->rule_count; i++) {
        const Rule *r = &b->rules[i];
        if (!r->active) continue;
        for (j = 0; j < r->premise_count; j++)
            if (r->premises[j][1] == r->conclusion[1]) n++;
    }
    /* 直接左递归是 Not 不终止的唯一成因；有就必须在报告里说出来。
     * 这条不改判定，只保证"看得见"。 */
    if (n > 0) printf("    注意：规则库含 %d 处直接左递归，否定前提需先做不动点预处理\n", n);
    return 0;
}

/* --- 13. Fresh 不撞名，分支之间不互相污染 --- */
static int t_fresh_unique(Brain *b)
{
    LogicCtx *c = logic_ctx_new(b, 0, AIC_OCCURS_IMMEDIATE);
    LTerm *a, *d;
    int rc;

    if (!c) return 1;
    a = lt_fresh(c);
    d = lt_fresh(c);
    rc = (!a || !d || a->id == d->id) ? 1 : 0;
    logic_ctx_free(c);
    return rc;
}

typedef struct {
    const char *name;
    int (*fn)(Brain *b);
} LogicTest;

int logic_selftest(Brain *b)
{
    static const LogicTest tests[] = {
        { "变量自引用合一必失败",              t_occurs },
        { "Or 交错：第一分支无限仍产出第二分支", t_interleave },
        { "启发开关任意组合解集相等",          t_heur_equal },
        { "State 不可变",                      t_state_immutable },
        { "arena 单次查询后无残留",            t_arena_clean },
        { "前向链与回溯查询结论一致",          t_crosscheck },
        { "置换链共享：新增绑定不复制旧链",    t_chain_share },
        { "Not 幂等性（可满足性）",            t_not_not },
        { "否定前提翻译完整性",                t_neg_translate },
        { "约束传播剪枝不误伤合法解",          t_propagate_safe },
        { "延迟与立即出现检查对拍",            t_occurs_parity },
        { "左递归如实上报",                    t_left_recursion },
        { "Fresh 不撞名",                      t_fresh_unique }
    };
    int i, fail = 0;
    const int n = (int)(sizeof(tests) / sizeof(tests[0]));

    /* 自检场景：给前向链与回溯查询一个共同的出发点。
     * 两个方向都给，是为了让"需要二次核验"这类查询真的有多解——
     * 单解的话，重排与剪枝的开关根本测不出差别，测试就成了摆设。 */
    {
        int a = engine_sym_find(b, "文件A");
        int bb = engine_sym_find(b, "文件B");
        int h = engine_sym_find(b, "哈希一致");
        int e = engine_sym_find(b, "实体一致");
        int tri[3];
        if (a > 0 && bb > 0 && h > 0) {
            tri[0] = a; tri[1] = h; tri[2] = bb;
            engine_fact_assert(b, tri, 1, -1, "selftest:scene");
            tri[0] = bb; tri[1] = h; tri[2] = a;
            engine_fact_assert(b, tri, 1, -1, "selftest:scene");
        }
        if (a > 0 && bb > 0 && e > 0) {
            tri[0] = a; tri[1] = e; tri[2] = bb;
            engine_fact_assert(b, tri, 1, -1, "selftest:scene");
        }
        engine_think(b, 32);
    }

    printf("\n========== 回溯内核不变量自检 ==========\n");
    for (i = 0; i < n; i++) {
        int rc = tests[i].fn(b);
        printf("  [%2d] %-36s %s\n", i + 1, tests[i].name, rc == 0 ? "通过" : "失败");
        if (rc != 0) fail++;
    }
    printf("------------------------------------------\n");
    printf("%d 条不变量：通过 %d，失败 %d\n", n, n - fail, fail);
    return fail;
}
