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

[English](README.en.md) | 中文 ([简体](README.md), [繁體](README_zh_Hant.md), [文言](README_lzh.md)) | [日本語](README_ja.md) | [español](README_es.md) | **Deutsch** | [русский](README_ru.md) | [українська](README_uk.md)

## Einleitung

Ein in C geschriebener Kernel für regelbasierte Inferenz. **Er verlässt sich nicht auf Gewichte, sondern auf Regeln**: Eine Konklusion gilt nur dann, wenn ihre Prämissen gelten; fehlt auch nur eine Prämisse, schweigt er.

Die Regeln werden aus echtem Quellcode und Assembly gelernt. Jede gelernte Regel landet in einem Cold-Memory-Repository mit eigener Versionsverwaltung, ist bis zur Quelle zurückverfolgbar und kann mit einem Satz erklären, „warum man das sagen sollte". Archive werden in klassischem Chinesisch verfasst.

Ein unfertiges Projekt, aber es läuft wirklich.

## Status

> Versionshinweis: Diese Alpha-Version ist als `0.01.0` gekennzeichnet, um mit den Build-Tools kompatibel zu sein. Gemeint ist eigentlich `0.01`, als Hommage an die Versionierung der frühen Linux-Kernel. `0.01.0` und `0.01` bezeichnen dieselbe Veröffentlichung.

- `sh build.sh` kompiliert und führt die integrierte Demo mit einem einzigen Befehl aus, ohne Abhängigkeiten von Drittanbietern
- **13 Regressionssuiten, 4733 Entscheidungsfälle, alle mit 0 Abweichungen**, davon 4230 aus dem Linux 7.3-Quellcode und 248 aus dem C++-Quellcode von Firefox 145; zusätzlich zwei Selbsttests: die 13 Invarianten des Backward-Kernels und der Forward/Backward-Crosscheck
- Die Regeldatenbank umfasst **97 Regeln**, festgehalten in `cold_repo/rules/`, jede mit Quelle und Unterstützungszahl. Durch das Training kommen weitere hinzu — je nach Ausgangspunkt (ob das Cold-Repository eine Historie hat) variiert die Zahl der gelernten Regeln leicht; das zeigt, dass es wirklich lernt und keine feste Tabelle ist
- Instruktionsbezogenes Audit ist verfügbar: Füttert man es mit einem Stück x86-64-Assembly, weist es auf Stack-Ungleichgewicht hin, auf callee-saved-Register, die überschrieben wurden, bevor sie gespeichert wurden, sowie auf Call-Stellen, die nicht auf 16 Bytes ausgerichtet sind

<div align="center">
    <img src="screens/01_train_all_pass.png" alt="Vollständige Regressionsausgabe" width="880"/>
</div>

## Was es nicht ist

Dieser Abschnitt ist wichtiger als der obige.

- **Kein großes Modell.** Keine Gewichte, keine Vektorsuche, keine probabilistische Bewertung. Bei derselben Eingabe ist das endgültige Urteil jedes Mal identisch (exploratorische Zweige nutzen echte Zufälligkeit aus `/dev/urandom`, die aber nicht in die Entscheidung eingeht).
- **Lernt nicht aus sich selbst heraus aus natürlicher Sprache.** Die Regeln stammen aus strukturierten Fällen, die von Menschen eingegeben werden. Es wird keinen Artikel lesen und dann „erleuchtet sein" — das liegt nicht in seinen aktuellen Fähigkeiten.
- **Kein allgemeines Frage-Antwort-System.** Es beantwortet nur, was in der Regeldatenbank vorhanden ist; fehlt etwas, sagt es das ausdrücklich und erfindet nichts.
- **Keine Wahrnehmungsschicht.** Es liest keine Bilder, keine Sprache und verarbeitet keine Gespräche.

## Wie es funktioniert

**1. Fakten sind binär.** Eine Tatsache schreibt sich `主体|谓词|客体` (Subjekt|Prädikat|Objekt) und trägt eine Polarität: `+1` bedeutet bekannt wahr, `-1` bedeutet bekannt falsch. Was nicht erfasst ist, ist unbekannt — es wird nicht geraten und keine Wahrscheinlichkeit zugewiesen.

**2. Regeln sind dreiteilig.** Mehrere Prämissenimplizieren eine Konklusion; Variablen sind Platzhalter `X/Y/Z/W`, `*` ist ein Wildcard. Prämissen können negiert sein: `!X|入栈|Y` (入栈 = „auf den Stack legen") bedeutet „X ist bekanntermaßen nicht auf den Stack gelegt worden" — das ist kein „unbekannt", sondern bekannt falsch.

**3. Die Typprüfung geht der Inferenz voraus.** Jedes Prädikat deklariert Argumenttypen, und die Regeln werden beim Laden statisch geprüft: Regeln mit Typfehlern werden sofort verworfen und gelangen nie in die Inferenz. Diese Schicht fängt mehr Fehler ab als die Inferenzschicht selbst.

**4. Die Konfliktauflösung schützt Metaregeln.** Wenn zwei Regeln zu gegensätzlichen Konklusionen führen, wird zuerst geprüft, welche spezifischer ist und welche empirische Unterstützung hat; Metaregeln (Regeln, die „wie man schließt" festhalten) sind geschützt und dürfen nicht von gewöhnlichen Regeln gestürzt werden.

**5. Gelernte Regeln wandern in das Cold-Memory-Repository.** `cold_repo/` ist selbst ein Git-Repository: Jedes wichtige Gesetz wird einmal committet, Fehlerkorrekturen erhalten ein `error_*`-Tag. Man kann nachvollziehen, welche Regel wann, aus welchem Fall gelernt wurde und von wem sie gestürzt wurde. Git akzeptiert keine verschachtelten Repositories, deshalb wird das gesamte Repository als `cold_repo.tar.xz` gepackt und mit dem Quellcode ausgeliefert; beim ersten Lauf wird es automatisch entpackt. Ein bereits vorhandenes Cold-Repository wird niemals überschrieben. Das Hot Memory liegt im Prozess, das Cold Memory auf der Platte und wird beim Neustart wieder geladen.

**6. Eine Konvergenzschleife verhindert Bootstrap-Aufblähung.** Wenn ein neuer Kandidat **isomorph** zu einem bestehenden Gesetz ist oder von einem bestehenden Gesetz **θ-subsumiert** wird (es existiert eine Substitution, bei der alle Prämissen des ersteren innerhalb der Prämissen des letzteren liegen und die Konklusionen identisch sind), wird er nicht in das Repository aufgenommen — aus ihm abzuleiten bringt keine neuen Informationen. Der Schwellenwert liegt bei 100 empirischen Fällen; über Umgebungsvariablen lassen sich A/B-Tests durchführen.

**7. Es gibt einen zweiten, unabhängig implementierten Backward-Pfad.** Die Forward-Chain startet von den Fakten und leitet alles ab, was sich ableiten lässt; das Backward-Solving fragt für ein gegebenes Ziel, unter welchen Bindungen es gilt. Beide Pfade teilen sich Symboltabelle, Faktenbasis, Regeldatenbank und Typensignaturen, aber die Algorithmen sind zweimal geschrieben — nur unabhängige Implementierungen können sich gegenseitig prüfen. Jede Konklusion, die die Forward-Chain ableitet, muss auch rückwärts wieder beweisbar sein, sonst ist eine von beiden falsch. Dieser Crosscheck ist Teil der Regression, keine einmalige Prüfung.

Der Backward-Kernel ist in vier Schichten zerlegt: Term / Substitution / Zustand / Ziel. Substitutionen sind unveränderliche Ketten (eine neue Bindung erzeugt nur einen Knoten, der auf die alte Kette zeigt; die Tabelle wird nicht kopiert); ein Zustand ist (Substitutionskette + Menge von Constraints); ein Ziel ist eine reine Funktion von einem Zustand zu einer lazy Folge von Lösungen. Die Occurs-Prüfung ist fest auf **sofortige Prüfung** eingestellt, und `Not` behält seine Semantik dadurch, dass es nie über eine Konjunktion hinweg umsortiert wird.

## Schnellstart

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # kompilieren + integrierte Demo ausführen
sh train_all.sh      # 13 Regressionssuiten, etwa ein bis zwei Minuten
```

Benötigt werden `gcc`, POSIX-`sh` sowie `tar` + `xz` (um das Cold-Repository beim ersten Lauf aus dem Archiv wiederherzustellen). `git` ist optional — ist es installiert, haben gelernte Gesetze eine Versionshistorie; ist es nicht installiert, läuft die Inferenz trotzdem, nur ohne Versionierung.

## Befehle

| Befehl | Wirkung |
|---|---|
| `./aic_seed` | Integrierte Demo: der komplette Ablauf von der Fakteneingabe bis zur Regelverfestigung |
| `./aic_seed train <Datei>` | Aus einer Datei mit Fällen trainieren (`-` bedeutet Lesen von der Standardeingabe) |
| `./aic_seed say <主体\|谓词\|客体> [...]` | Einen Fakt eingeben und ihn die Schlussfolgerung in natürlicher Sprache erklären lassen |
| `./aic_seed explain <主体\|谓词\|客体>` | Erklären, „warum diese Konklusion gezogen werden kann" |
| `./aic_seed report` | Es berichten lassen, was es weiß |
| `./aic_seed audit <Assembly.s> [Dossier-Verzeichnis]` | Instruktionsbezogene Inferenz: Registerbuchhaltung → Regelinferenz → Urteil |
| `./aic_seed compress <Text>` | Komprimierung in klassischem Chinesisch: komplexe Kausalität → Idiom-Slots (Obergrenze 8191 Bytes; bei Überschreitung wird ein Fehler gemeldet statt zu kürzen) |
| `./aic_seed decompress <Text>` | Bedarfsgerechtes Dekomprimieren, Wiederherstellung der ursprünglichen Kausalkette (ebenfalls 8191-Byte-Obergrenze) |
| `./aic_seed roundtrip <Text>` | Verlustfreier Selbsttest: komprimieren, dann dekomprimieren, Byte für Byte vergleichen; Exit-Code 2 bei jeder Abweichung |
| `./aic_seed archive [clean]` | Zweistufige Archivierung: ein `.tar`-Archiv-Repository + ein `.xz`-komprimiertes Repository |
| `./aic_seed query <主体\|谓词\|客体> [n] [Fakten…]` | Backward-Abfrage: `X/Y/Z/W` sind Variablen, `*` ein anonymer Platzhalter, `n` die maximale Anzahl der Lösungen |
| `./aic_seed crosscheck` | Forward-Chain gegen den Backward-Pfad abgleichen |
| `./aic_seed logic` | Selbsttest der 13 Invarianten des Backward-Kernels |

Das Format der Fälle entnehmen Sie den Kommentaren am Anfang von `train.c` und [en/SPEC.md](en/SPEC.md); Beispiele finden Sie in `train_cases.example.txt`.

## Verzeichnisstruktur

```
.
├── aic.h               Öffentliche Typen und Konstanten
├── main.c              Kommandozeilen-Einstiegspunkt
├── engine.c            Inferenz-Engine: Unifikation, Typprüfung, Konfliktauflösung, Konvergenzkriterium (Forward)
├── logic.c             Backward-Solver: Terme, Substitutionsketten, Zustände, Ziele, lazy Ströme (parallel zum Forward-Pfad)
├── types.c             Typsystem und Prädikatsignaturen
├── memory.c            Hot Memory: Symbole, Fakten, Regeln, Spuren
├── git_store.c         Cold Memory: Persistierung und Versionsverwaltung der Regeln
├── nlg.c               Sprachebene: Inschriften in klassischem Chinesisch + Umgangssprache
├── train.c             Trainer für Fälle
├── guard.c             Schutz gegen Selbstzerstörung
├── arena.c             Objektpool
├── asm_probe.c         Instruktionsbezogenes Audit: Registerbuchhaltung, das Urteil bleibt den Regeln überlassen
├── harvest.c           Harvester: Kernel-C-Quellcode sowie C++-Quellcode unter --cpp (eigenständiges Binary)
├── cold_repo.tar.xz    Archiv des Cold-Memory-Repositories: Regeln + vollständige Git-Historie, beim ersten Lauf automatisch entpackt
├── cold_repo/rules/    Entpackte Regeldatenbank (Laufzeitdaten, nicht versioniert), jede mit Prämissen/Konklusion/Quelle/Unterstützung
├── samples/            Vier echte Assembly-Beispiele: eines korrekt, drei mit je einem tödlichen Fehler
├── *_training.txt      Trainingsfälle: ISA, Kompilierung, Assembly, Kernel, Firefox C++, Mehrsprachigkeit, Typen, Stringenz, ABI
├── docs/               Spezifikationen, Kernel-Harvest-Berichte, Instruktions-Audit Band eins, Screenshots
├── build.sh            Build + Demo mit einem Befehl
└── train_all.sh        Vollständige Regression
```

## Bekannte Grenzen

Das steht hier, damit spätere Leser nicht selbst in diese Fallen tappen müssen.

- **Deckt nur zwei Arten „sichtbarer" Dinge ab**: die Struktur von C-Quellcode (alloc/free, lock-Paarung, Prüfungen auf nicht-null) sowie Stack und Register von x86-64-Assembly. Es ist kein statischer Analysator und führt keine prozedurübergreifende Analyse durch.
- **Das Audit erkennt nur 64-Bit-Registernamen in AT&T-Syntax** und deckt nur drei Fehlerklassen ab (Stack-Ungleichgewicht, callee-saved-Register, die vor dem Speichern überschrieben wurden, nicht ausgerichtete Call-Stellen). Aufrufe über Funktionsgrenzen hinweg und `xmm` werden nicht verfolgt. Ungewöhnliche Schreibweisen können zu übersehenen Fehlern führen — ein übersehener Fehler ist keine Fehlentscheidung.
- **Alle Urteile stammen aus Regeln, nicht aus hart codierter Logik.** Löscht man `cold_repo/rules/R_ABI_*.rule`, führt der Auditor nur noch Buchhaltung durch und verurteilt nichts mehr. Das ist ein Feature und zugleich der Grund, warum er überprüfbar ist.
- **Der Konvergenzschwellenwert 100 ist ein Erfahrungswert.** Er ist kein hergeleitetes Optimum.
- **Die Ebene des klassischen Chinesisch ist vorlagenbasiert erzeugt, nicht verfasst.** Sie garantiert reproduzierbare Formulierungen und einen Wort-für-Wort-Weg zurück zu den Regel-Tripeln, aber keine literarische Qualität.

## Lizenz

GPLv3; den vollständigen Text finden Sie in [`LICENSE`](../LICENSE). Die englische Erklärung ist die rechtlich verbindliche Fassung; diese deutsche Fassung dient nur der leichteren Lektüre; bei Abweichungen vom englischen Original gilt der englische Text.

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

## Kontakt

- E-Mail: wh_12_sail@outlook.com
- QQ: 784968803

Einer allein schafft es nicht, mehrere schon. Was fehlt oder welche Entscheidung falsch ist — melden Sie sich gerne.
