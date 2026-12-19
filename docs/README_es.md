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

[English](README.en.md) | 中文 ([简体](README.md), [繁體](README_zh_Hant.md), [文言](README_lzh.md)) | [日本語](README_ja.md) | **español** | [Deutsch](README_de.md) | [русский](README_ru.md) | [українська](README_uk.md)

## Introducción

Un núcleo de inferencia basado en reglas, escrito en C. **No se apoya en pesos, sino en reglas**: una conclusión solo se sostiene cuando se sostienen sus premisas; si falta una sola premisa, no dice nada.

Las reglas se aprenden de código fuente y ensamblador reales. Cada regla aprendida se guarda en un repositorio de memoria fría con control de versiones propio, rastreable hasta su origen y capaz de explicar con una sola frase «por qué se dice eso». Los archivos se redactan en chino clásico.

Obra en curso, pero funciona de verdad.

## Estado

> Nota de versión: esta versión alpha se etiqueta como `0.01.0` por compatibilidad con las herramientas de compilación. La intención original del proyecto es `0.01`, en homenaje a las primeras versiones del kernel de Linux. `0.01.0` y `0.01` se refieren a la misma publicación.

- `sh build.sh` compila y ejecuta la demostración integrada con un solo comando, sin dependencias de terceros
- **13 suites de regresión, 4733 casos de decisión, todos con 0 discrepancias**, de los cuales 4230 provienen de Linux 7.3 y 248 del código C++ de Firefox 145; además, dos comprobaciones internas: los 13 invariantes del núcleo hacia atrás y la verificación cruzada hacia delante/hacia atrás
- La base de reglas tiene **97 reglas**, fijadas en `cold_repo/rules/`, cada una con su origen y su recuento de soporte. Ejecutar el entrenamiento añade más: el número aprendido varía ligeramente según el punto de partida (si el repositorio frío tiene historial o no), lo cual muestra que realmente aprende y no es una tabla fija
- Auditoría a nivel de instrucción disponible: se le pasa un fragmento de ensamblador x86-64 y señala desequilibrio de pila, registros callee-saved sobrescritos antes de guardarse y puntos de llamada no alineados a 16 bytes

<div align="center">
    <img src="screens/01_train_all_pass.png" alt="Salida de la regresión completa" width="880"/>
</div>

## Lo que no es

Esta sección importa más que la anterior.

- **No es un modelo grande.** Ni pesos, ni recuperación vectorial, ni puntuación probabilística. Para la misma entrada, el veredicto final es idéntico en cada ocasión (las ramas exploratorias usan aleatoriedad real de `/dev/urandom`, pero no participan en la decisión).
- **No aprende por sí solo del lenguaje natural.** Las reglas provienen de casos estructurados aportados por personas. No leerá un artículo y se «iluminará»: eso está fuera de sus capacidades actuales.
- **No es un sistema general de preguntas y respuestas.** Solo responde lo que hay en la base de reglas; si algo no está, lo dice explícitamente y no lo inventa.
- **No tiene capa de percepción.** No lee imágenes, no lee voz ni gestiona conversaciones.

## Cómo funciona

**1. Los hechos son binarios.** Un hecho se escribe como `主体|谓词|客体`, con una polaridad: `+1` significa que se sabe que se cumple, `-1` que se sabe que no se cumple. Si no está registrado, es desconocido: no se adivina ni se asigna probabilidad.

**2. Las reglas son silogísticas.** Varias premisas conllevan una conclusión; las variables son marcadores de posición `X/Y/Z/W` y `*` es un comodín. Las premisas pueden ser negativas: `!X|入栈|Y` significa «se sabe que X no se ha apilado»; esto no es «desconocido», sino que se sabe con certeza que es falso.

**3. La comprobación de tipos precede a la inferencia.** Cada predicado declara los tipos de sus argumentos y las reglas se comprueban estáticamente al cargarse: las reglas con tipos incompatibles se descartan de entrada y nunca entran en la inferencia. Esta capa bloquea más errores que la propia capa de inferencia.

**4. La resolución de conflictos protege las meta-reglas.** Cuando dos reglas apuntan a conclusiones opuestas, primero se comprueba cuál es más específica y cuál cuenta con respaldo empírico; las meta-reglas (reglas que registran «cómo razonar») están protegidas y no pueden ser revocadas por reglas ordinarias.

**5. Las reglas aprendidas van al repositorio de memoria fría.** `cold_repo/` es en sí mismo un repositorio git: cada ley importante se confirma una vez y las correcciones de errores reciben una etiqueta `error_*`. Se puede consultar qué regla se aprendió cuándo, a partir de qué caso y por quién fue revocada. Git no acepta repositorios anidados, por lo que todo el repositorio se empaqueta como `cold_repo.tar.xz` y se distribuye con el código fuente; la primera ejecución lo descomprime automáticamente. Un repositorio frío existente nunca se sobrescribe. La memoria caliente vive en el proceso; la memoria fría vive en disco y se recarga al reiniciar.

**6. Un bucle de convergencia evita la inflación bootstrap.** Si un nuevo candidato es **isomórfico** respecto de una ley existente, o está **θ-subsumido** por ella (existe una sustitución tal que todas las premisas del primero caen dentro de las premisas del segundo y las conclusiones son idénticas), se rechaza su incorporación al repositorio: derivarlo no añade información. El umbral es de 100 casos empíricos y se pueden usar variables de entorno para pruebas A/B.

**7. Existe una segunda ruta hacia atrás, implementada de forma independiente.** La cadena hacia delante parte de los hechos y deriva todo lo que puede; la resolución hacia atrás pregunta, dado un objetivo, bajo qué enlaces se cumple. Ambas rutas comparten la tabla de símbolos, la base de hechos, la base de reglas y las firmas de tipos, pero los algoritmos están escritos dos veces: solo implementaciones independientes pueden comprobarse entre sí. Toda conclusión que deriva la cadena hacia delante debe poder volver a demostrarse hacia atrás; de lo contrario, una de las dos está equivocada. Esta verificación cruzada forma parte de la suite de regresión, no es una comprobación puntual.

El núcleo hacia atrás se divide en cuatro capas: `项 / 置换 / 状态 / 目标` (término, sustitución, estado, objetivo). Las sustituciones son cadenas inmutables (un nuevo enlace crea un único nodo que apunta a la cadena anterior; la tabla nunca se copia); un estado es una cadena de sustituciones más un conjunto de restricciones; un objetivo es una función pura de un estado a una secuencia perezosa de soluciones. La comprobación de ocurrencia se fija como **inmediata** y `Not` conserva su significado al no reordenarse nunca respecto de una conjunción.

## Inicio rápido

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # compilar + ejecutar la demostración integrada
sh train_all.sh      # 13 suites de regresión, aproximadamente uno o dos minutos
```

Se necesitan `gcc`, `sh` POSIX y `tar` + `xz` (para restaurar el repositorio frío desde el archivo en la primera ejecución). `git` es opcional: si está instalado, las leyes aprendidas tienen historial de versiones; si no lo está, la inferencia sigue funcionando, pero sin control de versiones.

## Comandos

| Comando | Efecto |
|---|---|
| `./aic_seed` | Demostración integrada: el flujo completo desde la introducción de hechos hasta la fijación de reglas |
| `./aic_seed train <file>` | Entrena a partir de un archivo de casos (`-` significa leer de la entrada estándar) |
| `./aic_seed say <主体\|谓词\|客体> [...]` | Introduce un hecho y hace que explique su razonamiento en lenguaje natural |
| `./aic_seed explain <主体\|谓词\|客体>` | Explica «por qué se puede extraer esta conclusión» |
| `./aic_seed report` | Hace que informe de lo que sabe |
| `./aic_seed audit <assembly.s> [dossier dir]` | Inferencia a nivel de instrucción: contabilidad de registros → inferencia de reglas → veredicto |
| `./aic_seed compress <text>` | Compresión en chino clásico: causalidad compleja → espacios de modismos (límite de 8191 bytes; si se supera, da error en lugar de truncar) |
| `./aic_seed decompress <text>` | Descomprime cuando se necesita, restaurando la cadena causal original (mismo límite de 8191 bytes) |
| `./aic_seed roundtrip <text>` | Autocomprobación sin pérdida: comprime y luego descomprime, comparando byte a byte; si hay alguna desviación, sale con código 2 |
| `./aic_seed archive [clean]` | Archivado en dos niveles: repositorio de archivo `.tar` + repositorio comprimido `.xz` |
| `./aic_seed query <主体\|谓词\|客体> [n] [事实…]` | Consulta hacia atrás: `X/Y/Z/W` son variables, `*` un marcador anónimo, `n` el número máximo de soluciones |
| `./aic_seed crosscheck` | Verificación cruzada de la cadena hacia delante y la ruta hacia atrás |
| `./aic_seed logic` | Autotest de los 13 invariantes del núcleo hacia atrás |

Para el formato de los casos, véanse los comentarios al inicio de `train.c` y [en/SPEC.md](en/SPEC.md); para ejemplos, véase `train_cases.example.txt`.

## Estructura de directorios

```
.
├── aic.h              Tipos y constantes públicos
├── main.c             Punto de entrada de la línea de comandos
├── engine.c           Motor de inferencia: unificación, comprobación de tipos, resolución de conflictos, convergencia (hacia delante)
├── logic.c            Solucionador hacia atrás: términos, cadenas de sustitución, estados, objetivos, flujos perezosos (paralelo al hacia delante)
├── types.c            Sistema de tipos y firmas de predicados
├── memory.c           Memoria caliente: símbolos, hechos, reglas, trazas
├── git_store.c        Memoria fría: persistencia y control de versiones de reglas
├── nlg.c              Capa de lenguaje natural: inscripciones en chino clásico + texto vernáculo
├── train.c            Entrenador de casos
├── guard.c            Protección contra autodestrucción
├── arena.c            Grupo de objetos
├── asm_probe.c        Auditoría a nivel de instrucción: contabilidad de registros, juicio delegado a las reglas
├── harvest.c          Recolector: código C del kernel y, con --cpp, código C++ (binario independiente)
├── cold_repo.tar.xz   Archivo del repositorio de memoria fría: reglas + historial git completo, descomprimido en la primera ejecución
├── cold_repo/rules/   Base de reglas descomprimida (datos de ejecución, no versionados), cada una con premisas/conclusión/origen/soporte
├── samples/           Cuatro ejemplos reales de ensamblador: uno correcto, tres con una falla fatal cada uno
├── *_training.txt     Casos de entrenamiento: ISA, compilación, ensamblador, kernel, C++ de Firefox, multilingüe, tipos, rigor, ABI
├── docs/              Especificaciones, informes de recolección del kernel, auditoría de instrucciones vol. 1, capturas de pantalla
├── build.sh           Compilación + demostración con un comando
└── train_all.sh       Regresión completa
```

## Límites conocidos

Se escriben aquí para que quienes vengan después no tengan que tropezar con ellos por su cuenta.

- **Solo cubre dos clases de cosas «visibles»**: la estructura del código C (alloc/free, emparejamiento de lock, comprobaciones de no nulo) y la pila y los registros del ensamblador x86-64. No es un analizador estático y no realiza análisis interprocedural.
- **La auditoría solo reconoce nombres de registros de 64 bits en sintaxis AT&T** y cubre solo tres clases de fallos (desequilibrio de pila, registros callee-saved sobrescritos antes de guardarse, puntos de llamada desalineados). Las llamadas entre funciones y los registros `xmm` no se rastrean. Un código poco convencional puede dar lugar a detecciones omitidas: una omisión no es un juicio erróneo.
- **Todos los juicios provienen de reglas, no de código fijo.** Elimine `cold_repo/rules/R_ABI_*.rule` y el auditor solo llevará la cuenta, sin condenar. Esto es una característica y también la razón por la que puede verificarse.
- **El umbral de convergencia de 100 es un valor empírico.** No es un óptimo derivado.
- **La capa de chino clásico se genera con plantillas, no se redacta.** Garantiza una redacción reproducible y una vuelta literal a las ternas de reglas, pero no garantiza elegancia literaria.

## Licencia

GPLv3; el texto completo está en [`LICENSE`](../LICENSE). El aviso en inglés es la versión oficial con fuerza legal; la presente versión en español se ofrece únicamente para facilitar la lectura, y en caso de discrepancia prevalece el texto en inglés.

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

## Contacto

- Correo electrónico: wh_12_sail@outlook.com
- QQ: 784968803

Una persona no puede terminarlo; varias sí. Si falta algo o algún juicio es incorrecto, no dude en contactar.
