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

**English** | 中文 ([简体](README.md), [繁體](README_zh_Hant.md), [文言](README_lzh.md)) | [日本語](README_ja.md) | [español](README_es.md) | [Deutsch](README_de.md) | [русский](README_ru.md) | [українська](README_uk.md)

## Introduction

A rule-based inference kernel written in C. **It does not rely on weights—it relies on rules**: a conclusion holds only when its premises hold; if even one premise is missing, it says nothing.

Rules are learned from real source code and assembly. Every rule learned is stored in a self-versioned cold memory repository, traceable back to its origin and able to explain in one sentence "why you should say that". Archives are written in classical Chinese.

A work in progress, but it genuinely runs.

## Status

> Versioning: this alpha release is versioned `0.01.0` for build-tool compatibility. The project's intended version is `0.01`, in homage to the early Linux kernel versioning. `0.01.0` and `0.01` refer to the same release.

- `sh build.sh` compiles and runs the built-in demo with a single command, with no third-party dependencies
- **13 regression suites, 4,733 decision cases, all with 0 mismatches**, of which 4,230 come from Linux 7.3 and 248 from Firefox 145 C++ source code; plus two self-checks: the backward kernel's 13 invariants and the forward/backward cross-check
- The rule base has **97 rules**, locked in `cold_repo/rules/`, each with a source and a support count. Running training adds more—the number learned varies slightly depending on the starting point (whether the cold repository has history), which shows it is genuinely learning, not a fixed table
- Instruction-level auditing is available: feed it a piece of x86-64 assembly and it points out stack imbalance, callee-saved registers overwritten before being saved, and call sites not aligned to 16 bytes

<div align="center">

<img src="screens/01_train_all_pass.png" alt="Full regression output" width="880"/>

</div>

## What It Is Not

This section matters more than the one above.

- **Not a large model.** No weights, no vector retrieval, no probabilistic scoring. For the same input, the final verdict is identical every time (exploratory branches use true randomness from `/dev/urandom`, but it does not participate in decisions).
- **Does not learn from natural language on its own.** Rules come from structured cases fed by humans. It will not read an article and then "enlighten itself"—that is not within its current capabilities.
- **Not a general-purpose Q&A system.** It only answers what is in the rule base; if something is not there, it says so explicitly and does not make things up.
- **No perception layer.** It does not read images, read speech, or handle conversations.

## How It Works

**1. Facts are binary.** A fact is written as `主体|谓词|客体`, with a polarity: `+1` means known to hold, `-1` means known not to hold. If it is not recorded, it is unknown—no guessing, and no probability assigned.

**2. Rules are syllogistic.** Several premises entail one conclusion; variables are placeholders `X/Y/Z/W`, and `*` is a wildcard. Premises can be negative: `!X|入栈|Y` means "X is known not to have been pushed onto the stack"—this is not "unknown", it is known to be false.

**3. Type gating comes before inference.** Each predicate declares argument types, and rules are statically checked at load time: rules with type mismatches are killed outright and never enter inference. This layer blocks more errors than the inference layer does.

**4. Conflict resolution protects meta-rules.** When two rules point to opposite conclusions, it first checks which one is more specific and which one has empirical support; meta-rules (rules that record "how to reason") are protected and may not be overturned by ordinary rules.

**5. Learned rules go into the cold memory repository.** `cold_repo/` is itself a git repository: each major law is committed once, and error corrections get an `error_*` tag. You can look up which rule was learned when, from which case, and by whom it was overturned. Git does not accept nested repositories, so the whole repository is packaged as `cold_repo.tar.xz` and shipped with the source; the first run unpacks it automatically. An existing cold repository is never overwritten. Hot memory lives in the process; cold memory lives on disk and is reloaded on restart.

**6. A convergence loop prevents bootstrap bloat.** If a new candidate is **isomorphic** to an existing law, or is **θ-subsumed** by an existing law (there exists a substitution such that all of the former's premises fall within the latter's premises and the conclusions are identical), it is rejected from the repository—deriving it adds no information. The threshold is 100 empirical instances, and environment variables can be used for A/B testing.

**7. There is a second, independently implemented backward path.** The forward chain starts from facts and derives everything it can; backward solving asks, for a given goal, which bindings make it hold. The two paths share the symbol table, fact base, rule base and type signatures, but the algorithms are written twice—only independent implementations can check each other. Every conclusion the forward chain derives must be re-provable backward, or one of the two is wrong. That cross-check is part of the regression suite, not a one-off.

The backward kernel is split into four layers: term, substitution, state, goal. Substitutions are immutable chains (a new binding allocates one node pointing at the old chain; the table is never copied); a state is a substitution chain plus a constraint set; a goal is a pure function from state to a lazy sequence of solutions. Occurs checking is fixed to **immediate**, and `Not` keeps its meaning by never being reordered across a conjunction.

## Quick Start

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # compile + run the built-in demo
sh train_all.sh      # 13 regression suites, about a minute or two
```

You need `gcc`, POSIX `sh`, and `tar` + `xz` (to restore the cold repository from the archive on first run). `git` is optional—if installed, learned laws have version history; if not, inference still runs, just without versioning.

## Commands

| Command | Effect |
|---|---|
| `./aic_seed` | Built-in demo: the full flow from feeding facts to rule solidification |
| `./aic_seed train <file>` | Train from a case file (`-` means read from standard input) |
| `./aic_seed say <subject\|predicate\|object> [...]` | Feed a fact and have it explain its reasoning in natural language |
| `./aic_seed explain <subject\|predicate\|object>` | Explain "why this conclusion can be drawn" |
| `./aic_seed report` | Have it report what it knows |
| `./aic_seed audit <assembly.s> [dossier dir]` | Instruction-level inference: register bookkeeping → rule inference → verdict |
| `./aic_seed compress <text>` | Classical-Chinese compression: complex causality → idiom slots (8191-byte cap; over that it errors instead of truncating) |
| `./aic_seed decompress <text>` | Decompress on demand, restoring the original causal chain (same 8191-byte cap) |
| `./aic_seed roundtrip <text>` | Lossless self-check: compress then decompress, compare byte by byte; exit 2 on any drift |
| `./aic_seed archive [clean]` | Two-tier archiving: a `.tar` archive repository + a `.xz` compressed repository |
| `./aic_seed query <subject\|predicate\|object> [n] [facts…]` | Backward query: `X/Y/Z/W` are variables, `*` an anonymous placeholder, `n` the solution cap |
| `./aic_seed crosscheck` | Cross-check the forward chain against the backward path |
| `./aic_seed logic` | Self-test of the backward kernel's 13 invariants |

For the case format, see the comments at the top of `train.c`; for examples, see `train_cases.example.txt`.

## WebUI Console

`webui/` ships a local Web console for rule inference, fact feeding, audit, and Classical-Chinese compression — not a chatbot. Everything shown comes from the local `./aic_seed` process; the page generates no text and calls no LLM.

<div align="center">

<img src="screens/02_webui.png" alt="CausalNode WebUI console" width="880"/>

</div>

### Start

```bash
sh build.sh                 # optional: compile the kernel with gcc (webui installs the prebuilt one if missing)
cd webui
sh scripts/start.sh         # build/use prebuilt C services, start front/back end, open bundled Firefox frameless window
sh scripts/status.sh
sh scripts/stop.sh
```

- Frontend `http://127.0.0.1:10010`, API `http://127.0.0.1:10011` (loopback only). Ports, window size and corner radius (`WINDOW_RADIUS=20`) live in `webui/config.env`.
- Backend, static server and X11 window helper are pure C (libc + pthread + libX11/Xext); Python, Node and Java are not required. The page itself is HTML/CSS/JS running in Firefox.
- `NO_FIREFOX=1 sh scripts/start.sh` starts services only; `KIOSK=1` runs fullscreen; temporary ports: `API_PORT=10111 WEB_PORT=10110 sh scripts/start.sh`.

### Prebuilt binaries (works without a compiler)

`webui/prebuilt/linux-x64/` contains prebuilt Linux x86-64 binaries: `aic_seed`, `aic_harvest`, `backend-server`, `frontend-server`, `windowctl` (checksums in `BUILDINFO.txt`). `webui/scripts/build.sh` prefers `gcc` when available; if `gcc` is missing or compilation fails it falls back to these binaries and installs `aic_seed` at the repository root when absent. Force them with `USE_PREBUILT=1 sh scripts/build.sh`. Other platforms must compile from source.

### Bundled Firefox

`webui/browser/firefox-esr.tar.xz` bundles Mozilla Firefox 140.15.0esr (Debian build, ~68 MB archive / ~260 MB extracted; license in `webui/browser/firefox-esr.copyright.txt`, MPL-2.0 etc., notes in `webui/browser/README.md`). On first start it is extracted to `webui/.runtime/browser/firefox-esr/` and used preferentially; `USE_SYSTEM_FIREFOX=1` forces the system Firefox. Base desktop libraries such as GTK3 and X11 are still needed.

### UI and commands

- Self-drawn title bar: drag blank area; minimize / maximize / close and 8-way resize; the four corners are real X Shape cut-outs (20px default), not CSS masks.
- Commands: `say` (1–32 triples, `!` negates), `explain`, `report`, `query` (target, optional max, optional premises), `audit` (assembly file + optional existing dossier directory inside the repo; blank uses `cold_repo/asm_cases`), `compress` / `decompress` / `roundtrip` (8191-byte cap), `crosscheck`, `logic`, `archive [clean]`, and `train <case file>` (**writes rules and error tags into `cold_repo`**). `report`, `crosscheck`, `logic` and `archive` need no arguments. The bare `./aic_seed` demo and `train -` (stdin) are CLI-only.
- API: `GET /api/health` (reports `service: causalnode-webui-c`), `GET /api/rules`, `GET /api/commands`, `POST /api/run` (SSE with real stdout/stderr and exit code), `POST /api/cancel`, `POST /api/window/*` (loopback only).
- Window buttons unresponsive? An old service probably occupies 10010/10011. New `start.sh` validates service identity and reclaims ports from old CausalNode processes, otherwise reports the occupying PID and suggests another port; or run `sh scripts/stop.sh` then `start.sh`.

## Directory Layout

```
.
├── aic.h              Public types and constants
├── main.c             Command-line entry point
├── engine.c           Inference engine: unification, type gating, conflict resolution, convergence (forward)
├── logic.c            Backward solver: terms, substitution chains, states, goals, lazy streams
├── types.c            Type system and predicate signatures
├── memory.c           Hot memory: symbols, facts, rules, traces
├── git_store.c        Cold memory: rule persistence and version control
├── nlg.c              Natural language layer: classical-Chinese inscriptions + vernacular text
├── train.c            Case trainer
├── guard.c            Self-destruction guard
├── arena.c            Object pool
├── asm_probe.c        Instruction-level auditing: register bookkeeping, judgment left to the rules
├── harvest.c          Harvester: kernel C source, plus C++ source under --cpp (standalone binary)
├── cold_repo.tar.xz   Cold repository archive: rules + full git history, unpacked on first run
├── cold_repo/rules/   Unpacked rule base (runtime data, not tracked), each with premises/conclusion/source/support
├── samples/           Four real assembly samples: one correct, three each with one fatal flaw
├── *_training.txt     Training cases: ISA, compilation, assembly, kernel, Firefox C++, multilingual, types, rigor, ABI
├── docs/              Multilingual READMEs, logo, screenshots
├── build.sh           One-command build + demo
└── train_all.sh       Full regression
```

## Known Limitations

Written here so that those who come later do not have to run into these themselves.

- **Covers only two kinds of "visible" things**: the structure of C source code (alloc/free, lock pairing, non-null checks) and the stack and registers of x86-64 assembly. It is not a static analyzer and does not perform interprocedural analysis.
- **Auditing only recognizes 64-bit register names in AT&T syntax** and covers only three classes of flaws (stack imbalance, callee-saved registers overwritten before being saved, misaligned call sites). Calls across functions and `xmm` registers are not tracked. Unusual code may yield missed detections—a missed detection is not a misjudgment.
- **All judgments come from rules, not hardcoding.** Delete `cold_repo/rules/R_ABI_*.rule` and the auditor will only do bookkeeping, no condemning. This is a feature, and also the reason it can be verified.
- **The convergence threshold of 100 is an empirical value.** It is not a derived optimum.
- **The classical-Chinese layer is template-generated, not authored.** It guarantees reproducible wording and a word-for-word path back to the rule triples, but does not guarantee literary flair.

## License

GPLv3; see [`LICENSE`](../LICENSE) for the full text. The English notice is the legally binding version; the Chinese summary is provided for convenience only, and the English text prevails in case of any discrepancy.

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0

Additional terms and conditions apply to the Program's original works; see
[`LICENSE-ADDENDUM`](../LICENSE-ADDENDUM) for the binding English text.

Bundled third-party components (Mozilla Firefox ESR under MPL-2.0, Git under
GPLv2, and system X11 libraries) are not owned by the CausalNode author and
are not covered by the addendum; each keeps its own license and all notices
are preserved in full. Trademarks are the property of their respective owners;
no endorsement is implied.

## Contact

- Email: wh_12_sail@outlook.com
- QQ: 784968803
- Bilibili: [wh_12_sail](https://space.bilibili.com/3632301611157958)

One person cannot finish this; several can. If something is missing or a judgment is wrong, feel free to get in touch.
