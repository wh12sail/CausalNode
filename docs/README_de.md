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

[English](README.en.md) | 中文 ([简体](README.md), [繁體](README_zh_Hant.md), [文言](README_lzh.md)) | [日本語](README_ja.md) | [español](README_es.md) | **Deutsch** | [русский](README_ru.md) | [українська](README_uk.md)

## Einführung

Ein regelbasierter Inferenz-Kernel in C. **Er verlässt sich nicht auf Gewichte, sondern auf Regeln**: eine Konklusion gilt nur, wenn ihre Prämissen gelten; fehlt auch nur eine Prämisse, schweigt er.

Regeln werden aus echtem Quellcode und Assembly gelernt. Jede gelernte Regel landet in einem Cold-Memory-Repository mit eigener Versionsverwaltung, ist bis zu ihrer Quelle zurückverfolgbar und kann in einem Satz erklären, „warum man das sagen sollte". Archive werden in klassischem Chinesisch verfasst.

Ein unfertiges Projekt — aber es läuft wirklich.

## Status

> Versionshinweis: Diese Alpha-Version ist als `0.01.0` markiert, um mit Build-Tools kompatibel zu sein; gemeint ist `0.01`, eine Hommage an die Versionsnummern früher Linux-Kernel. `0.01.0` und `0.01` bezeichnen dieselbe Veröffentlichung.

- `sh build.sh` kompiliert und führt die eingebaute Demo mit einem einzigen Befehl aus, ohne Abhängigkeiten Dritter
- **13 Regressionssuiten, 4733 Entscheidungsfälle, überall 0 Abweichungen**, davon 4230 aus dem C-Quellcode von Linux 7.3 und 248 aus dem C++-Quellcode von Firefox 145; dazu zwei Selbsttests: die 13 Invarianten des Rückwärts-Kernels und der Vorwärts/Rückwärts-Abgleich
- Die Regeldatenbank umfasst **97 Regeln**, festgehalten in `cold_repo/rules/`, jede mit Quelle und Unterstützungszahl. Training fügt weitere hinzu — die Zahl der gelernten Regeln schwankt leicht je nach Ausgangspunkt (ob das Cold-Repository eine Historie hat), was zeigt, dass er wirklich lernt und keine feste Tabelle ist
- Instruction-Level-Auditing ist verfügbar: man gibt ein Stück x86-64-Assembly hinein, und er weist auf Stack-Ungleichgewicht, callee-saved Register, die vor dem Sichern überschrieben werden, und auf Call-Stellen hin, die nicht auf 16 Bytes ausgerichtet sind

<div align="center">

<img src="screens/01_train_all_pass.png" alt="Vollständige Regressionsausgabe" width="880"/>

</div>

## Was er nicht ist

Dieser Abschnitt ist wichtiger als der vorherige.

- **Kein großes Sprachmodell.** Keine Gewichte, keine Vektorsuche, keine probabilistische Bewertung. Bei derselben Eingabe ist das Endurteil jedes Mal identisch (die Explorationszweige nutzen echte Zufälligkeit aus `/dev/urandom`, die aber nicht in die Entscheidung eingeht).
- **Er lernt nicht aus sich selbst heraus aus natürlicher Sprache.** Regeln stammen aus strukturierten Fällen, die von Menschen eingegeben werden. Er wird keinen Artikel lesen und dann „erleuchtet sein" — das liegt nicht in seinen aktuellen Fähigkeiten.
- **Kein universelles Frage-Antwort-System.** Er beantwortet nur, was in der Regeldatenbank steht; fehlt etwas, sagt er das ausdrücklich und erfindet nichts.
- **Keine Wahrnehmungsschicht.** Er liest keine Bilder, keine Sprache und führt keine Dialoge.

## Wie es funktioniert

**1. Fakten sind binär.** Ein Fakt wird als `主体|谓词|客体` (Subjekt|Prädikat|Objekt) mit einer Polarität geschrieben: `+1` bedeutet bekanntlich wahr, `-1` bekanntlich falsch. Was nicht notiert ist, ist unbekannt — kein Raten, keine Wahrscheinlichkeitsangabe.

**2. Regeln sind syllogistisch.** Mehrere Prämissen erzwingen eine Konklusion; Variablen sind Platzhalter `X/Y/Z/W`, `*` ist ein Wildcard. Prämissen können negiert sein: `!X|入栈|Y` („X wurde nachweislich nicht auf den Stack gelegt") bedeutet nicht „unbekannt", sondern nachweislich falsch.

**3. Typ-Gating geht der Inferenz voraus.** Jedes Prädikat deklariert Argumenttypen; Regeln werden beim Laden statisch geprüft: Regeln mit Typkonflikten werden ohne Gnade verworfen und gelangen nie in die Inferenz. Diese Schicht fängt mehr Fehler ab als die Inferenzschicht.

**4. Konfliktauflösung schützt Meta-Regeln.** Wenn zwei Regeln zu gegensätzlichen Konklusionen führen, wird zuerst geprüft, welche spezifischer und welche empirisch gestützt ist; Meta-Regeln (Regeln, die „wie man schließt" festhalten) sind geschützt und dürfen nicht von gewöhnlichen Regeln umgestürzt werden.

**5. Gelernte Regeln wandern in das Cold-Memory-Repository.** `cold_repo/` ist selbst ein git-Repository: jedes große Gesetz wird einmal committet, Fehlerkorrekturen erhalten ein `error_*`-Tag. Man kann nachschlagen, welche Regel wann, aus welchem Fall gelernt und von wem sie widerlegt wurde. Git akzeptiert keine verschachtelten Repositories, daher wird das gesamte Repository als `cold_repo.tar.xz` gepackt und mit dem Quellcode ausgeliefert; der erste Lauf entpackt es automatisch. Ein bereits vorhandenes Cold-Repository wird nie überschrieben. Heißer Speicher liegt im Prozess, kalter Speicher auf der Platte und wird beim Neustart wieder geladen.

**6. Eine Konvergenzschleife verhindert Bootstrap-Aufblähung.** Ist ein neuer Kandidat zu einem bestehenden Gesetz **isomorph** oder von ihm **θ-subsumiert** (es existiert eine Substitution, bei der alle Prämissen des ersteren in den Prämissen des letzteren liegen und die Konklusionen identisch sind), wird er nicht in das Repository aufgenommen — ihn abzuleiten bringt keine neuen Informationen. Der Schwellwert liegt bei 100 empirischen Fällen; Umgebungsvariablen ermöglichen A/B-Tests.

**7. Es gibt einen zweiten, unabhängig implementierten Rückwärts-Pfad.** Die Vorwärtsverkettung beginnt bei den Fakten und leitet alles ab, was möglich ist; das Rückwärts-Lösen fragt für ein gegebenes Ziel, unter welchen Bindungen es gilt. Beide Pfade teilen Symboltabelle, Faktenbasis, Regeldatenbank und Typ-Signaturen, aber die Algorithmen sind zweimal geschrieben — nur unabhängige Implementierungen können einander überprüfen. Jede von der Vorwärtsverkettung abgeleitete Konklusion muss rückwärts erneut beweisbar sein, sonst ist eine der beiden Seiten falsch. Dieser Abgleich ist Teil der Regression, keine einmalige Prüfung.

Der Rückwärts-Kernel ist in vier Schichten zerlegt: Term / Substitution / Zustand / Ziel. Substitutionen sind unveränderliche Ketten (eine neue Bindung erzeugt einen einzigen Knoten, der auf die alte Kette zeigt, ohne die Tabelle zu kopieren); ein Zustand ist eine Substitutionskette plus eine Menge von Constraints; ein Ziel ist eine reine Funktion vom Zustand zu einer trägen Folge von Lösungen. Die Occurs-Prüfung ist fest auf **sofort** eingestellt, und `Not` behält seine Bedeutung dadurch, dass es nie über eine Konjunktion hinweg umgeordnet wird.

## Schnellstart

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # kompilieren + eingebaute Demo ausführen
sh train_all.sh      # 13 Regressionssuiten, etwa ein bis zwei Minuten
```

Benötigt werden `gcc`, POSIX `sh` sowie `tar` + `xz` (um das Cold-Repository beim ersten Lauf aus dem Archiv wiederherzustellen). `git` ist optional — ist es installiert, haben gelernte Gesetze eine Versionshistorie; anderenfalls läuft die Inferenz trotzdem, nur ohne Versionierung.

## Befehle

| Befehl | Wirkung |
|---|---|
| `./aic_seed` | Eingebaute Demo: der gesamte Ablauf vom Eingeben von Fakten bis zur Festigung der Regeln |
| `./aic_seed train <Datei>` | Training aus einer Fall-Datei (`-` bedeutet Lesen von der Standardeingabe) |
| `./aic_seed say <Subjekt\|Prädikat\|Objekt> [...]` | Einen Fakt eingeben und sich den Schlussweg in natürlicher Sprache erklären lassen |
| `./aic_seed explain <Subjekt\|Prädikat\|Objekt>` | Erklären, „warum dieser Schluss gezogen werden kann" |
| `./aic_seed report` | Sich von ihm berichten lassen, was es weiß |
| `./aic_seed audit <Assembly.s> [Dossier-Verzeichnis]` | Inferenz auf Instruction-Ebene: Registerbuchhaltung → Regel-Inferenz → Urteil |
| `./aic_seed compress <Text>` | Kompression in klassischem Chinesisch: komplexe Kausalität → Idiom-Slots (Obergrenze 8191 Bytes; bei Überschreitung ein Fehler statt eines Abbruchs) |
| `./aic_seed decompress <Text>` | Bedarfsgerechte Dekompression, Wiederherstellung der ursprünglichen Kausalkette (ebenfalls 8191 Bytes Obergrenze) |
| `./aic_seed roundtrip <Text>` | Verlustfreie Selbstprüfung: komprimieren, dekomprimieren, Byte für Byte vergleichen; bei Abweichung Exit-Code 2 |
| `./aic_seed archive [clean]` | Zweistufige Archivierung: ein `.tar`-Archiv-Repository + ein `.xz`-komprimiertes Repository |
| `./aic_seed query <Subjekt\|Prädikat\|Objekt> [n] [Fakten…]` | Rückwärts-Abfrage: `X/Y/Z/W` sind Variablen, `*` ein anonymer Platzhalter, `n` die maximale Anzahl an Lösungen |
| `./aic_seed crosscheck` | Vorwärtsverkettung gegen den Rückwärts-Pfad abgleichen |
| `./aic_seed logic` | Selbsttest der 13 Invarianten des Rückwärts-Kernels |

Das Format der Fälle steht in den Kommentaren am Anfang von `train.c`, Beispiele in `train_cases.example.txt`.

## WebUI-Konsole

`webui/` enthält eine lokale Web-Konsole für Regelableitung, Faktenzufuhr, Audit und klassisch-chinesische Kompression — kein Chatbot. Alle Ausgaben stammen aus dem lokalen `./aic_seed`; die Seite erzeugt keinen Text und ruft kein LLM auf.

<div align="center">

<img src="screens/02_webui.png" alt="CausalNode WebUI-Konsole" width="880"/>

</div>

### Start

```bash
sh build.sh                 # optional: Kernel mit gcc bauen (webui installiert sonst die mitgelieferte Binärdatei)
cd webui
sh scripts/start.sh         # C-Dienste bauen/mitgeliefert nutzen, Front-/Backend starten, Firefox-Rahmenfenster öffnen
sh scripts/status.sh
sh scripts/stop.sh
```

- Frontend `http://127.0.0.1:10010`, API `http://127.0.0.1:10011` (standardmäßig nur Loopback). Ports, Fenstergröße und Eckenradius (`WINDOW_RADIUS=20`) stehen in `webui/config.env`.
- Backend, statischer Server und X11-Fensterhelfer sind reines C (libc + pthread + libX11/Xext); Python, Node und Java werden nicht benötigt. Die Seite selbst ist HTML/CSS/JS in Firefox.
- `NO_FIREFOX=1 sh scripts/start.sh` startet nur die Dienste; `KIOSK=1` startet im Vollbild; temporäre Ports: `API_PORT=10111 WEB_PORT=10110 sh scripts/start.sh`.

### Mitgelieferte Binärdateien (läuft ohne Compiler)

`webui/prebuilt/linux-x64/` enthält vorgebaute Linux-x86-64-Binärdateien: `aic_seed`, `aic_harvest`, `backend-server`, `frontend-server`, `windowctl` (Prüfsummen in `BUILDINFO.txt`). `webui/scripts/build.sh` bevorzugt `gcc`; fehlt es oder schlägt der Build fehl, werden diese Binärdateien verwendet und `aic_seed` bei Bedarf im Repository-Stamm installiert. Erzwingen mit `USE_PREBUILT=1 sh scripts/build.sh`. Andere Plattformen müssen aus dem Quellcode bauen.

### Mitgelieferter Firefox

`webui/browser/firefox-esr.tar.xz` enthält Mozilla Firefox 140.15.0esr (Debian-Build, ca. 68 MB Archiv / 260 MB entpackt; Lizenz in `webui/browser/firefox-esr.copyright.txt`, MPL-2.0 u. a., Hinweise in `webui/browser/README.md`). Beim ersten Start wird es nach `webui/.runtime/browser/firefox-esr/` entpackt und bevorzugt genutzt; `USE_SYSTEM_FIREFOX=1` erzwingt den System-Firefox. Grundlegende Desktop-Bibliotheken wie GTK3 und X11 werden weiterhin benötigt.

### Oberfläche und Befehle

- Selbst gezeichnete Titelleiste: leere Fläche ziehen; Minimieren / Maximieren / Schließen und 8-Wege-Größenänderung; die vier Ecken sind echte X-Shape-Ausschnitte (Standard 20px), keine CSS-Masken.
- Befehle: `say` (1–32 Tripel, `!` negiert), `explain`, `report`, `query` (Ziel, optional max. Lösungen, optionale Prämissen), `audit` (Assembly-Datei + optionales vorhandenes Dossier-Verzeichnis im Repository; leer nutzt `cold_repo/asm_cases`), `compress` / `decompress` / `roundtrip` (8191-Byte-Grenze), `crosscheck`, `logic`, `archive [clean]` und `train <Fall-Datei>` (**schreibt Regeln und Fehler-Tags in `cold_repo`**). `report`, `crosscheck`, `logic`, `archive` brauchen keine Argumente. Die Demo `./aic_seed` ohne Argumente und `train -` (stdin) gibt es nur in der CLI.
- API: `GET /api/health` (meldet `service: causalnode-webui-c`), `GET /api/rules`, `GET /api/commands`, `POST /api/run` (SSE mit echtem stdout/stderr und Exit-Code), `POST /api/cancel`, `POST /api/window/*` (nur Loopback).
- Fensterknöpfe ohne Wirkung? Meist belegt ein alter Dienst 10010/10011. Das neue `start.sh` prüft die Dienstidentität und beendet alte CausalNode-Prozesse; sonst nennt es PID und anderen Port. Alternativ `sh scripts/stop.sh` und danach `start.sh`.

## Verzeichnisstruktur

```
.
├── aic.h              Öffentliche Typen und Konstanten
├── main.c             Einstiegspunkt der Kommandozeile
├── engine.c           Inferenz-Engine: Unifikation, Typ-Gating, Konfliktauflösung, Konvergenzkriterium (vorwärts)
├── logic.c            Rückwärts-Solver: Terme, Substitutionsketten, Zustände, Ziele, träge Ströme (parallel zur Vorwärtslogik)
├── types.c            Typsystem und Prädikat-Signaturen
├── memory.c           Heißer Speicher: Symbole, Fakten, Regeln, Spuren
├── git_store.c        Kalter Speicher: Regelpersistenz und Versionsverwaltung
├── nlg.c              Schicht für natürliche Sprache: Inschriften in klassischem Chinesisch + Umgangssprache
├── train.c            Fall-Trainer
├── guard.c            Schutz vor Selbstzerstörung
├── arena.c            Objekt-Pool
├── asm_probe.c        Instruction-Level-Auditing: Registerbuchhaltung, das Urteil obliegt den Regeln
├── harvest.c          Harvester: Kernel-C-Quellcode sowie C++-Quellcode unter --cpp (eigenständiges Binary)
├── cold_repo.tar.xz   Archiv des Cold-Repositories: Regeln + vollständige git-Historie, beim ersten Lauf automatisch entpackt
├── cold_repo/rules/   Entpackte Regeldatenbank (Laufzeitdaten, nicht versioniert), jede mit Prämissen/Konklusion/Quelle/Support
├── samples/           Vier echte Assembly-Dateien: eine korrekt, drei mit je einem tödlichen Fehler
├── *_training.txt     Trainingsfälle: ISA, Kompilierung, Assembly, Kernel, Firefox C++, Mehrsprachigkeit, Typen, Strenge, ABI
├── docs/              Mehrsprachige READMEs, Logo, Screenshots
├── build.sh           Build mit einem Befehl + Demo
└── train_all.sh       Vollständige Regression
```

## Bekannte Grenzen

Hier notiert, damit Nachkommende nicht selbst dagegenstoßen müssen.

- **Es werden nur zwei Arten von „sichtbaren" Dingen abgedeckt**: die Struktur von C-Quellcode (alloc/free, paarweise Locks, Nicht-Null-Prüfungen) sowie Stack und Register von x86-64-Assembly. Es ist kein statischer Analysator und führt keine interprozedurale Analyse durch.
- **Auditing erkennt nur 64-Bit-Registernamen in AT&T-Syntax** und deckt nur drei Fehlerklassen ab (Stack-Ungleichgewicht, callee-saved Register vor dem Sichern überschrieben, nicht ausgerichtete Call-Stellen). Funktionsübergreifende Aufrufe und `xmm` werden nicht verfolgt. Ungewöhnliche Schreibweisen können zu übersehenen Erkennungen führen — ein Übersehen ist kein Fehlurteil.
- **Alle Urteile stammen aus Regeln, nicht aus Hartcodierung.** Löscht man `cold_repo/rules/R_ABI_*.rule`, führt der Auditor nur noch Buchhaltung und verurteilt nicht mehr. Das ist ein Feature und zugleich der Grund, warum er überprüfbar ist.
- **Der Konvergenzschwellwert 100 ist ein empirischer Wert.** Er ist kein hergeleitetes Optimum.
- **Die klassisch-chinesische Schicht ist templaterzeugt, nicht eigenständig verfasst.** Sie garantiert reproduzierbare Formulierungen und einen wortgetreuen Weg zurück zu den Regel-Tripeln, aber keine literarische Eleganz.

## Lizenz

GPLv3, der vollständige Text steht in [`LICENSE`](../LICENSE). Die englische Erklärung ist die rechtlich verbindliche Fassung; diese deutsche Beschreibung dient nur der leichteren Lektüre; bei Abweichungen vom englischen Original gilt der englische Text.

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0

Additional terms and conditions apply to the Program's original works; see
[`LICENSE-ADDENDUM`](../LICENSE-ADDENDUM) for the binding English text.

Bundled third-party components (Mozilla Firefox ESR under MPL-2.0, Git under
GPLv2, and system X11 libraries) are not owned by the CausalNode author and
are not covered by the addendum; each keeps its own license and all notices
are preserved in full. Trademarks are the property of their respective owners;
no endorsement is implied.

## Kontakt

- E-Mail: wh_12_sail@outlook.com
- QQ: 784968803
- Bilibili: [wh_12_sail](https://space.bilibili.com/3632301611157958)

Einer allein schafft es nicht; mehrere schaffen es. Wenn etwas fehlt oder ein Urteil falsch ist, meldet euch gern.
