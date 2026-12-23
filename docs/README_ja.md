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

[English](README.en.md) | 中文 ([简体](README.md), [繁體](README_zh_Hant.md), [文言](README_lzh.md)) | **日本語** | [español](README_es.md) | [Deutsch](README_de.md) | [русский](README_ru.md) | [українська](README_uk.md)

## 概要

C で書かれたルール推論カーネルです。**重みではなくルールに依存します**：前提が成り立って初めて結論が成り立ち、前提が一つでも欠けていれば何も言いません。

ルールは実際のソースコードとアセンブリから学習されます。学習された各ルールは独自のバージョン管理を備えたコールドメモリリポジトリに格納され、出典まで遡ることができ、「なぜそのように言えるのか」を一文で説明できます。アーカイブは文言（古典中国語）で記述されます。

未完成ではありますが、実際に動作しています。

## 状態

> バージョン表記：この alpha リリースを `0.01.0` としているのはビルドツールとの互換性のためです。プロジェクト本来のバージョンは `0.01` であり、初期の Linux カーネルのバージョン番号に敬意を表したものです。`0.01.0` と `0.01` は同じリリースを指します。

- `sh build.sh` は 1 コマンドでビルドと組み込みデモの実行を行い、サードパーティの依存はありません
- **13 組の回帰テスト、4733 件の判定ケース、すべて 0 不一致**。うち 4230 件は Linux 7.3、248 件は Firefox 145 の C++ ソースコードに由来します。さらに、後方カーネルの 13 条の不変条件と、前方／後方のクロスチェックという 2 つの自己診断を備えています
- 法則ライブラリは **97 条**で、`cold_repo/rules/` に固定され、各条に出典と支持度が付いています。学習を実行すると条数が増えます——開始点（コールドリポジトリに履歴があるか否か）によって学習される条数はわずかに異なります。これは固定テーブルではなく、実際に学習していることを示しています
- 命令レベルの監査が可能です。x86-64 アセンブリを投入すると、スタックの不均衡、callee-saved レジスタが保存される前に上書きされること、call 点が 16 バイト境界に整列していないことを指摘します

<div align="center">

<img src="screens/01_train_all_pass.png" alt="全量回帰の出力" width="880"/>

</div>

## これは何ではないか

この節は上の節よりも重要です。

- **大規模言語モデルではありません。** 重みもベクトル検索も確率的スコアリングもありません。同じ入力に対して最終判定は毎回同じです（探索的な分岐では `/dev/urandom` による真の乱数を使いますが、判定には関与しません）。
- **自然言語から独学しません。** ルールは人間が与えた構造化ケースから得られます。記事を読んで「悟る」ことはありません。それは現在の能力の範囲外です。
- **汎用の Q&A システムではありません。** ルールベースにあることにしか答えず、なければないと明言し、でっち上げません。
- **知覚層がありません。** 画像を読み、音声を読み、会話を扱うことはありません。

## 動作原理

**1. 事実は二値です。** 事実は `主体|谓词|客体`（主体｜述語｜客体）の形式で記述され、極性を持ちます：`+1` は成立することが分かっている、`-1` は成立しないことが分かっていることを表します。記録されていなければ「不明」です——推測せず、確率も与えません。

**2. ルールは三段論法です。** 複数の前提から一つの結論を導きます。変数は `X/Y/Z/W` をプレースホルダとし、`*` はワイルドカードです。前提は否定形でもかまいません：`!X|入栈|Y` は「X がスタックにプッシュされていない（入栈していない）ことが分かっている」を意味します。これは「不明」ではなく、偽であると確定している状態です。

**3. 型ゲートが推論より先に働きます。** 各述語は引数の型を宣言しており、ルールはロード時に静的チェックを受けます。型が一致しないルールは即座に排除され、推論に入りません。この層がブロックするエラーは、推論層よりも多くあります。

**4. 競合解決はメタルールを保護します。** 二つのルールが相反する結論を指す場合、まずどちらがより具体的か、どちらに実証があるかを調べます。メタルール（「どう推論すべきか」を記録したルール）は保護され、通常のルールによって覆されることはありません。

**5. 学習したルールはコールドメモリリポジトリへ入ります。** `cold_repo/` 自体が git リポジトリです：主要な法則は 1 回コミットされ、誤り修正には `error_*` タグが付けられます。どのルールをいつ、どのケースから学習し、誰に覆されたかを調べられます。git は入れ子のリポジトリを許さないため、リポジトリ全体を `cold_repo.tar.xz` にパッケージしてソースと共に配布し、初回実行時に自動展開します。既存のコールドリポジトリは決して上書きされません。ホットメモリはプロセス内に、コールドメモリはディスク上にあり、再起動時に再ロードされます。

**6. 収束ループが自己増殖を防ぎます。** 新しい候補が既存の法則と**同型**であるか、既存の法則に **θ-包摂**（ある置換が存在して、前者の前提がすべて後者の前提に含まれ、結論が同じになること）される場合、リポジトリへの登録を拒否します——それを導出しても情報は増えないからです。閾値は 100 回の実証で、環境変数により A/B 比較が可能です。

**7. 独立的に実装された後方経路もあります。** 前方連鎖は「事実から出発して、導けるものをすべて導く」であり、後方求解は「目標が与えられたとき、どの束縛のもとで成立するかを問う」です。二つの経路は記号表、事実ベース、ルールベース、型シグネチャを共有しますが、アルゴリズムは別々に書かれています——独立した実装であって初めて互いに照合できます。前方連鎖が導いた結論はすべて後方でも再証明できなければならず、そうでなければどちらかが誤っています。このクロスチェックは回帰テストの一部であり、一度きりの検査ではありません。

後方カーネルは `項 / 置換 / 状態 / 目標` の 4 層に分かれています：置換は不変のチェーンです（新しい束縛は古いチェーンを指す 1 ノードを生成し、テーブル全体はコピーしません）；状態は（置換チェーン＋制約集合）です；目標は状態から解の遅延列への純関数です。出現検査は**即時検査**に固定され、`Not` は連言を並べ替えないことで意味を保ちます。

## クイックスタート

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # ビルド＋組み込みデモの実行
sh train_all.sh      # 13 組の回帰テスト、所要時間は 1〜2 分ほど
```

`gcc`、POSIX `sh`、および `tar` + `xz`（初回実行時にアーカイブからコールドリポジトリを復元するため）が必要です。`git` は任意です——インストールされていれば学習した法則にバージョン履歴が付き、なければ推論はそのまま動作しますが、バージョン管理はされません。

## コマンド

| コマンド | 作用 |
|---|---|
| `./aic_seed` | 組み込みデモ：事実の投入からルールの固定までの全フロー |
| `./aic_seed train <文件>` | ケースファイルから学習（`-` は標準入力を表す） |
| `./aic_seed say <主体\|谓词\|客体> [...]` | 事実を投入し、推論を自然言語で語らせる |
| `./aic_seed explain <主体\|谓词\|客体>` | 「なぜこの結論が導けるのか」を説明する |
| `./aic_seed report` | 自分が知っていることを報告させる |
| `./aic_seed audit <汇编.s> [卷宗目录]` | 命令レベルの推論：レジスタの記帳 → ルール推論 → 判決文 |
| `./aic_seed compress <文本>` | 文言圧縮：複雑な因果関係 → 成句スロット（上限 8191 バイト、超過時は切り詰めずエラー） |
| `./aic_seed decompress <文本>` | 必要に応じて展開し、元の因果文字列を復元（同じく 8191 バイト上限） |
| `./aic_seed roundtrip <文本>` | 無損失自己診断：圧縮してから展開し、バイト単位で比較。差分があれば終了コード 2 |
| `./aic_seed archive [clean]` | 二層アーカイブ：`.tar` アーカイブリポジトリ＋`.xz` 圧縮リポジトリ |
| `./aic_seed query <主体\|谓词\|客体> [n] [事实…]` | 後方クエリ：`X/Y/Z/W` が変数、`*` が匿名プレースホルダ、`n` が最大解数 |
| `./aic_seed crosscheck` | 前方連鎖と後方経路のクロスチェック |
| `./aic_seed logic` | 後方カーネルの 13 条の不変条件の自己診断 |

ケース形式は `train.c` 先頭のコメントを、例は `train_cases.example.txt` を参照してください。

## WebUI コンソール

`webui/` はルール推論・事実投入・監査・漢文圧縮のためのローカル Web コンソールです（チャットボットではありません）。表示される内容はすべてローカルの `./aic_seed` の出力で、ページ側で文章を生成したり LLM を呼んだりしません。

<div align="center">

<img src="screens/02_webui.png" alt="CausalNode WebUI コンソール" width="880"/>

</div>

### 起動

```bash
sh build.sh                 # 任意：gcc でカーネル aic_seed をビルド（webui は無ければ同梱バイナリを導入）
cd webui
sh scripts/start.sh         # C サービスをビルド/同梱バイナリで起動し、同梱 Firefox の枠なし角丸ウィンドウを開く
sh scripts/status.sh
sh scripts/stop.sh
```

- フロントエンド `http://127.0.0.1:10010`、API `http://127.0.0.1:10011`（既定はループバックのみ）。ポート・ウィンドウサイズ・角丸半径（`WINDOW_RADIUS=20`）は `webui/config.env` で変更できます。
- バックエンド、静的サーバー、X11 ウィンドウヘルパーはすべて C（libc + pthread + libX11/Xext）で、Python・Node・Java は不要です。ページ本体は Firefox 上で動く HTML/CSS/JS です。
- `NO_FIREFOX=1 sh scripts/start.sh` はサービスのみ起動、`KIOSK=1` は全画面、一時的にポート変更する場合は `API_PORT=10111 WEB_PORT=10110 sh scripts/start.sh`。

### 同梱のビルド済みバイナリ（コンパイラ不要）

`webui/prebuilt/linux-x64/` に Linux x86-64 向けのビルド済みバイナリ `aic_seed`、`aic_harvest`、`backend-server`、`frontend-server`、`windowctl` を同梱しています（チェックサムは `BUILDINFO.txt`）。`webui/scripts/build.sh` は `gcc` があればソースからビルドし、無い場合や失敗時は同梱バイナリを使います。ルートに `aic_seed` が無ければ自動で配置します。強制使用は `USE_PREBUILT=1 sh scripts/build.sh`。他のプラットフォームではソースからビルドしてください。

### 同梱 Firefox

`webui/browser/firefox-esr.tar.xz` に Mozilla Firefox 140.15.0esr（Debian 版、圧縮約 68 MB／展開後約 260 MB）を同梱しています。ライセンスは `webui/browser/firefox-esr.copyright.txt`（MPL-2.0 など）、詳細は `webui/browser/README.md`。初回起動時に `webui/.runtime/browser/firefox-esr/` へ展開して優先使用します。`USE_SYSTEM_FIREFOX=1` でシステムの Firefox を強制できます。GTK3 や X11 などの基本的なデスクトップライブラリは引き続き必要です。

### 画面とコマンド

- 自前描画のタイトルバー：余白をドラッグして移動、右側の最小化 / 最大化 / 閉じる、8 方向リサイズ。四隅は X Shape で実際に切り抜いた角丸（既定 20px）で、CSS のマスクではありません。
- コマンド：`say`（1–32 個の三つ組、`!` で否定）、`explain`、`report`、`query`（目標・任意の最大解数・任意の前提）、`audit`（リポジトリ内のアセンブリファイルと任意の既存巻宗ディレクトリ、空欄なら `cold_repo/asm_cases`）、`compress` / `decompress` / `roundtrip`（8191 バイト上限）、`crosscheck`、`logic`、`archive [clean]`、`train <ケースファイル>`（**`cold_repo` にルールとエラータグを書き込みます**）。`report`・`crosscheck`・`logic`・`archive` は引数不要です。引数なしの `./aic_seed` デモと `train -`（標準入力）は CLI 専用です。
- API：`GET /api/health`（`service: causalnode-webui-c`）、`GET /api/rules`、`GET /api/commands`、`POST /api/run`（実際の stdout/stderr と終了コードを SSE 配信）、`POST /api/cancel`、`POST /api/window/*`（ループバックのみ）。
- ウィンドウボタンが効かない場合は、旧サービスが 10010/10011 を占有している可能性があります。新しい `start.sh` はサービス種別を検証し旧 CausalNode プロセスを停止します。他プロセスなら PID を表示して別ポートを案内します。`sh scripts/stop.sh` の後に `start.sh` でも解決します。

## ディレクトリ構成

```
.
├── aic.h              共通の型と定数
├── main.c             コマンドラインのエントリポイント
├── engine.c           推論エンジン：単一化、型ゲート、競合解決、収束判定（前方）
├── logic.c            後方求解カーネル：項、置換チェーン、状態、目標、遅延ストリーム（前方と並列）
├── types.c            型システムと述語シグネチャ
├── memory.c           ホットメモリ：記号、事実、ルール、軌跡
├── git_store.c        コールドメモリ：ルールの永続化とバージョン管理
├── nlg.c              自然言語層：文言の銘文＋白話
├── train.c            ケース学習器
├── guard.c            自壊防止ゲート
├── arena.c            オブジェクトプール
├── asm_probe.c        命令レベル監査：レジスタの記帳、判定はルールに委ねる
├── harvest.c          ハーベスタ：カーネル C ソース、および --cpp 下の C++ ソース（独立バイナリ）
├── cold_repo.tar.xz   コールドメモリリポジトリのアーカイブ：ルール＋完全な git 履歴、初回実行時に自動展開
├── cold_repo/rules/   展開後の法則ライブラリ（実行時データ、リポジトリ管理外）、各条に前提／結論／出典／支持度
├── samples/           実在のアセンブリ 4 つ：1 つは正しく、3 つはそれぞれ 1 箇所の致命的な欠陥を持つ
├── *_training.txt     学習ケース：ISA、コンパイル、アセンブリ、カーネル、Firefox C++、多言語、型、厳密性、ABI
├── docs/              多言語 README、ロゴ、スクリーンショット
├── build.sh           ワンコマンドビルド＋デモ
└── train_all.sh       全量回帰
```

## 既知の限界

ここに記すのは、後から来る人が自ら突き当たらなくて済むようにするためです。

- **「見える」2 種類のものだけをカバーします**：C ソースコードの構造（alloc/free、ロックの対応、非 null チェック）と x86-64 アセンブリのスタックとレジスタです。静的解析ツールではなく、プロシージャ間解析も行いません。
- **監査が認識するのは AT&T 構文の 64 ビットレジスタ名のみ**で、3 種類の欠陥（スタックの不均衡、callee-saved レジスタの保存前上書き、call 点の整列違反）だけをカバーします。関数をまたぐ呼び出しや `xmm` は追跡しません。特異な記述では検出漏れがあり得ます——検出漏れは誤判定ではありません。
- **判定はすべてルールに基づき、ハードコードではありません。** `cold_repo/rules/R_ABI_*.rule` を削除すると、監査ツールは記帳するだけで、断定しなくなります。これは機能であり、検証可能である理由でもあります。
- **収束閾値 100 は経験値です。** 導出された最適解ではありません。
- **文言層はテンプレート生成であり、創作ではありません。** 表現の再現性と、ルール三元组への逐語的な遡及を保証しますが、文学的な巧みさは保証しません。

## ライセンス

GPLv3 です。全文は [`LICENSE`](../LICENSE) を参照してください。英文声明が法的効力を持つ正式なテキストであり、本日本語版は便宜上の訳です。英文原文と齟齬がある場合は英文原文を優先します。

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0

Additional terms and conditions apply to the Program's original works; see
[`LICENSE-ADDENDUM`](../LICENSE-ADDENDUM) for the binding English text.

Bundled third-party components (Mozilla Firefox ESR under MPL-2.0, Git under
GPLv2, and system X11 libraries) are not owned by the CausalNode author and
are not covered by the addendum; each keeps its own license and all notices
are preserved in full. Trademarks are the property of their respective owners;
no endorsement is implied.

## 連絡先

- メール：wh_12_sail@outlook.com
- QQ：784968803
- B 站：[wh_12_sail](https://space.bilibili.com/3632301611157958)

一人では成し遂げられませんが、複数人なら可能です。足りないものや誤った判定がありましたら、お気軽にご連絡ください。
