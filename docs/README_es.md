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

[English](README.en.md) | 中文 ([简体](README.md), [繁體](README_zh_Hant.md), [文言](README_lzh.md)) | [日本語](README_ja.md) | **español** | [Deutsch](README_de.md) | [русский](README_ru.md) | [українська](README_uk.md)

## Introducción

Un núcleo de inferencia basado en reglas, escrito en C. **No depende de pesos, sino de reglas**: una conclusión solo se sostiene cuando sus premisas se sostienen; si falta una sola premisa, no dice nada.

Las reglas se aprenden de código fuente y ensamblador reales. Cada regla aprendida se almacena en un repositorio de memoria fría con control de versiones propio, rastreable hasta su origen y capaz de explicar en una frase «por qué deberías decir eso». Los archivos se escriben en chino clásico.

Es un trabajo en curso, pero funciona de verdad.

## Estado

> Nota sobre la versión: esta versión alpha se etiqueta como `0.01.0` por compatibilidad con las herramientas de compilación. La versión prevista por el proyecto es `0.01`, un homenaje a los primeros números de versión del kernel de Linux. `0.01.0` y `0.01` se refieren a la misma publicación.

- `sh build.sh` compila y ejecuta la demostración integrada con un solo comando, sin dependencias de terceros
- **13 suites de regresión, 4733 casos de decisión, todos con 0 discrepancias**, de los cuales 4230 provienen de Linux 7.3 y 248 del código fuente C++ de Firefox 145; además, dos autocomprobaciones: las 13 invariantes del núcleo hacia atrás y la verificación cruzada hacia delante/hacia atrás
- La base de reglas tiene **97 reglas**, fijadas en `cold_repo/rules/`, cada una con su origen y su recuento de soporte. Ejecutar el entrenamiento añade más: el número aprendido varía ligeramente según el punto de partida (si el repositorio frío tiene historial o no), lo que demuestra que realmente aprende y no es una tabla fija
- La auditoría a nivel de instrucción está disponible: alimenta un fragmento de ensamblador x86-64 y señala el desequilibrio de pila, los registros callee-saved sobrescritos antes de guardarse y los puntos de llamada sin alinear a 16 bytes

<div align="center">

<img src="screens/01_train_all_pass.png" alt="Salida de la regresión completa" width="880"/>

</div>

## Lo que no es

Esta sección importa más que la anterior.

- **No es un gran modelo.** No hay pesos, ni búsqueda vectorial, ni puntuación probabilística. Para la misma entrada, el veredicto final es idéntico cada vez (las ramas exploratorias usan aleatoriedad real de `/dev/urandom`, pero no participan en la decisión).
- **No aprende por sí solo del lenguaje natural.** Las reglas provienen de casos estructurados aportados por personas. No leerá un artículo y luego «se iluminará»: eso no está al alcance de sus capacidades actuales.
- **No es un sistema de preguntas y respuestas general.** Solo responde lo que hay en la base de reglas; si algo no está, lo dice explícitamente y no lo inventa.
- **No tiene capa de percepción.** No lee imágenes, no lee voz y no gestiona conversaciones.

## Cómo funciona

**1. Los hechos son binarios.** Un hecho se escribe como `主体|谓词|客体` (sujeto|predicado|objeto), con una polaridad: `+1` significa que se sabe que se cumple, `-1` que se sabe que no se cumple. Si no está registrado, es desconocido: no se adivina ni se asigna probabilidad.

**2. Las reglas son silogísticas.** Varias premisas implican una conclusión; las variables son marcadores de posición `X/Y/Z/W` y `*` es un comodín. Las premisas pueden ser negativas: `!X|入栈|Y` significa «se sabe que X no ha sido apilado (no ha entrado en la pila)»; esto no es «desconocido», sino falsedad confirmada.

**3. La comprobación de tipos precede a la inferencia.** Cada predicado declara los tipos de sus argumentos y las reglas se comprueban estáticamente al cargarse: las reglas con incompatibilidades de tipos se descartan de inmediato y nunca entran en la inferencia. Esta capa bloquea más errores que la propia capa de inferencia.

**4. La resolución de conflictos protege las meta-reglas.** Cuando dos reglas apuntan a conclusiones opuestas, primero se comprueba cuál es más específica y cuál tiene respaldo empírico; las meta-reglas (reglas que registran «cómo razonar») están protegidas y no pueden ser derrocadas por reglas ordinarias.

**5. Las reglas aprendidas van al repositorio de memoria fría.** `cold_repo/` es en sí un repositorio git: cada ley importante se confirma en un commit y las correcciones de errores reciben una etiqueta `error_*`. Se puede consultar qué regla se aprendió cuándo, a partir de qué caso y por quién fue derrocada. Git no acepta repositorios anidados, por lo que todo el repositorio se empaqueta como `cold_repo.tar.xz` y se distribuye con el código fuente; la primera ejecución lo descomprime automáticamente. Un repositorio frío existente nunca se sobrescribe. La memoria caliente vive en el proceso; la memoria fría vive en disco y se recarga al reiniciar.

**6. Un bucle de convergencia evita la inflación bootstrap.** Si un nuevo candidato es **isomórfico** con una ley existente, o está **θ-subsumido** por ella (existe una sustitución tal que todas las premisas del primero caen dentro de las premisas del segundo y las conclusiones son idénticas), se rechaza su ingreso al repositorio: derivarlo no añade información. El umbral es de 100 instancias empíricas y se pueden usar variables de entorno para pruebas A/B.

**7. Existe una segunda ruta hacia atrás, implementada de forma independiente.** La cadena hacia delante parte de los hechos y deriva todo lo que puede; la resolución hacia atrás pregunta, dado un objetivo, bajo qué enlaces se cumple. Ambas rutas comparten la tabla de símbolos, la base de hechos, la base de reglas y las firmas de tipos, pero los algoritmos están escritos dos veces: solo las implementaciones independientes pueden verificarse entre sí. Toda conclusión derivada por la cadena hacia delante debe poder volverse a demostrar hacia atrás; si no, uno de los dos está equivocado. Esta verificación cruzada forma parte de la suite de regresión, no es una comprobación única.

El núcleo hacia atrás se divide en cuatro capas: término / sustitución / estado / objetivo. Las sustituciones son cadenas inmutables (un nuevo enlace asigna un nodo que apunta a la cadena anterior; la tabla nunca se copia); un estado es (cadena de sustitución + conjunto de restricciones); un objetivo es una función pura de estado a una secuencia perezosa de soluciones. La comprobación de ocurrencia se fija como **inmediata** y `Not` conserva su significado al no reordenarse nunca a través de una conjunción.

## Inicio rápido

```bash
git clone https://github.com/wh12sail/CausalNode.git && cd CausalNode
sh build.sh          # compilar + ejecutar la demostración integrada
sh train_all.sh      # 13 suites de regresión, aproximadamente uno o dos minutos
```

Necesitas `gcc`, `sh` POSIX y `tar` + `xz` (para restaurar el repositorio frío desde el archivo en la primera ejecución). `git` es opcional: si está instalado, las leyes aprendidas tienen historial de versiones; si no, la inferencia sigue funcionando, pero sin control de versiones.

## Comandos

| Comando | Efecto |
|---|---|
| `./aic_seed` | Demostración integrada: el flujo completo desde la introducción de hechos hasta la fijación de reglas |
| `./aic_seed train <file>` | Entrenar desde un archivo de casos (`-` significa leer de la entrada estándar) |
| `./aic_seed say <主体\|谓词\|客体> [...]` | Introducir un hecho y hacer que explique su razonamiento en lenguaje natural |
| `./aic_seed explain <主体\|谓词\|客体>` | Explicar «por qué se puede llegar a esta conclusión» |
| `./aic_seed report` | Hacer que informe de lo que sabe |
| `./aic_seed audit <汇编.s> [卷宗目录]` | Inferencia a nivel de instrucción: registro de registros → inferencia de reglas → fallo |
| `./aic_seed compress <text>` | Compresión en chino clásico: causalidad compleja → espacios de modismos (límite de 8191 bytes; si se supera, da error en lugar de truncar) |
| `./aic_seed decompress <text>` | Descomprimir cuando se necesite, restaurando la cadena causal original (mismo límite de 8191 bytes) |
| `./aic_seed roundtrip <text>` | Autocomprobación sin pérdidas: comprimir y luego descomprimir, comparar byte a byte; salida con código 2 si hay cualquier desviación |
| `./aic_seed archive [clean]` | Archivado en dos niveles: repositorio de archivo `.tar` + repositorio comprimido `.xz` |
| `./aic_seed query <主体\|谓词\|客体> [n] [事实…]` | Consulta hacia atrás: `X/Y/Z/W` son variables, `*` marcador anónimo, `n` el número máximo de soluciones |
| `./aic_seed crosscheck` | Verificación cruzada de la cadena hacia delante con la ruta hacia atrás |
| `./aic_seed logic` | Autotest de las 13 invariantes del núcleo hacia atrás |

Para el formato de los casos, consulta los comentarios al inicio de `train.c`; para ejemplos, consulta `train_cases.example.txt`.

## Consola WebUI

`webui/` ofrece una consola web local para inferencia de reglas, ingesta de hechos, auditoría y compresión en chino clásico; no es un chatbot. Todo lo que se muestra proviene del proceso local `./aic_seed`; la página no genera texto ni llama a ningún LLM.

<div align="center">

<img src="screens/02_webui.png" alt="Consola WebUI de CausalNode" width="880"/>

</div>

### Inicio

```bash
sh build.sh                 # opcional: compilar el núcleo con gcc (webui instala el binario precompilado si falta)
cd webui
sh scripts/start.sh         # compila/usa los servicios C, inicia front/back y abre la ventana sin marco de Firefox incluido
sh scripts/status.sh
sh scripts/stop.sh
```

- Frontend `http://127.0.0.1:10010`, API `http://127.0.0.1:10011` (solo bucle local por defecto). Puertos, tamaño de ventana y radio de esquinas (`WINDOW_RADIUS=20`) en `webui/config.env`.
- Backend, servidor estático y ayudante de ventana X11 están en C puro (libc + pthread + libX11/Xext); no requieren Python, Node ni Java. La página es HTML/CSS/JS ejecutada por Firefox.
- `NO_FIREFOX=1 sh scripts/start.sh` solo inicia servicios; `KIOSK=1` pantalla completa; puertos temporales: `API_PORT=10111 WEB_PORT=10110 sh scripts/start.sh`.

### Binarios precompilados (funciona sin compilador)

`webui/prebuilt/linux-x64/` incluye binarios Linux x86-64 precompilados: `aic_seed`, `aic_harvest`, `backend-server`, `frontend-server`, `windowctl` (sumas de verificación en `BUILDINFO.txt`). `webui/scripts/build.sh` prefiere `gcc`; si falta o falla la compilación, usa estos binarios e instala `aic_seed` en la raíz si no existe. Forzar con `USE_PREBUILT=1 sh scripts/build.sh`. Otras plataformas deben compilar desde el código.

### Firefox incluido

`webui/browser/firefox-esr.tar.xz` incluye Mozilla Firefox 140.15.0esr (paquete Debian, ~68 MB comprimido / ~260 MB extraído; licencia en `webui/browser/firefox-esr.copyright.txt`, MPL-2.0 etc., notas en `webui/browser/README.md`). En el primer arranque se extrae en `webui/.runtime/browser/firefox-esr/` y se usa con preferencia; `USE_SYSTEM_FIREFOX=1` fuerza el Firefox del sistema. Siguen haciendo falta bibliotecas básicas de escritorio como GTK3 y X11.

### Interfaz y comandos

- Barra de título dibujada por la web: arrastrar zona vacía; minimizar / maximizar / cerrar y redimensionar por 8 lados; las cuatro esquinas son recortes reales de X Shape (20px por defecto), no máscaras CSS.
- Comandos: `say` (1–32 tripletas, `!` niega), `explain`, `report`, `query` (objetivo, máximo opcional, premisas opcionales), `audit` (archivo de ensamblador + directorio de expediente opcional ya existente dentro del repositorio; vacío usa `cold_repo/asm_cases`), `compress` / `decompress` / `roundtrip` (límite 8191 bytes), `crosscheck`, `logic`, `archive [clean]` y `train <archivo de casos>` (**escribe reglas y etiquetas de error en `cold_repo`**). `report`, `crosscheck`, `logic` y `archive` no necesitan argumentos. La demo `./aic_seed` sin argumentos y `train -` (stdin) solo están en la CLI.
- API: `GET /api/health` (informa `service: causalnode-webui-c`), `GET /api/rules`, `GET /api/commands`, `POST /api/run` (SSE con stdout/stderr reales y código de salida), `POST /api/cancel`, `POST /api/window/*` (solo bucle local).
- ¿Botones de ventana sin respuesta? Suele haber un servicio antiguo ocupando 10010/10011. El nuevo `start.sh` valida la identidad del servicio y detiene procesos CausalNode viejos; si es otro proceso, muestra el PID y sugiere otro puerto. También `sh scripts/stop.sh` y luego `start.sh`.

## Estructura de directorios

```
.
├── aic.h              Tipos y constantes comunes
├── main.c             Punto de entrada de la línea de comandos
├── engine.c           Motor de inferencia: unificación, comprobación de tipos, resolución de conflictos, convergencia (hacia delante)
├── logic.c            Núcleo de resolución hacia atrás: términos, cadenas de sustitución, estados, objetivos, flujos perezosos (paralelo al hacia delante)
├── types.c            Sistema de tipos y firmas de predicados
├── memory.c           Memoria caliente: símbolos, hechos, reglas, trazas
├── git_store.c        Memoria fría: persistencia de reglas y control de versiones
├── nlg.c              Capa de lenguaje natural: inscripciones en chino clásico + texto vernáculo
├── train.c            Entrenador de casos
├── guard.c            Protección contra autodestrucción
├── arena.c            Reserva de objetos
├── asm_probe.c        Auditoría a nivel de instrucción: registro de registros, juicio dejado a las reglas
├── harvest.c          Recolector: código fuente C del núcleo y código C++ bajo --cpp (binario independiente)
├── cold_repo.tar.xz   Archivo del repositorio de memoria fría: reglas + historial git completo, descomprimido en la primera ejecución
├── cold_repo/rules/   Base de reglas descomprimida (datos de ejecución, no versionados), cada una con premisas/conclusión/origen/soporte
├── samples/           Cuatro ejemplos reales de ensamblador: uno correcto, tres con un defecto fatal cada uno
├── *_training.txt     Casos de entrenamiento: ISA, compilación, ensamblador, núcleo, Firefox C++, multilingüe, tipos, rigor, ABI
├── docs/              README en varios idiomas, logotipo, capturas de pantalla
├── build.sh           Compilación + demostración con un comando
└── train_all.sh       Regresión completa
```

## Límites conocidos

Escrito aquí para que quienes vengan después no tengan que tropezar con esto por sí mismos.

- **Cubre solo dos tipos de cosas «visibles»**: la estructura del código fuente C (alloc/free, emparejamiento de bloqueos, comprobaciones de no nulo) y la pila y los registros del ensamblador x86-64. No es un analizador estático y no realiza análisis entre procedimientos.
- **La auditoría solo reconoce nombres de registros de 64 bits en sintaxis AT&T** y cubre solo tres clases de defectos (desequilibrio de pila, registros callee-saved sobrescritos antes de guardarse, puntos de llamada desalineados). No se rastrean las llamadas entre funciones ni los registros `xmm`. Un código poco convencional puede dar lugar a detecciones omitidas; una detección omitida no es un juicio erróneo.
- **Todos los juicios provienen de reglas, no de código fijo.** Elimina `cold_repo/rules/R_ABI_*.rule` y el auditor solo llevará la cuenta, sin condenar. Esto es una característica y también la razón por la que puede verificarse.
- **El umbral de convergencia de 100 es un valor empírico.** No es un óptimo deducido.
- **La capa de chino clásico se genera con plantillas, no se redacta.** Garantiza una redacción reproducible y una ruta palabra por palabra de vuelta a las ternas de reglas, pero no garantiza elegancia literaria.

## Licencia

GPLv3; consulta el texto completo en [`LICENSE`](../LICENSE). El aviso en inglés es la versión jurídicamente vinculante; este resumen en español se ofrece solo para mayor comodidad, y el texto en inglés prevalece en caso de discrepancia.

Copyright (C) 2026 wh12sail <wh_12_sail@outlook.com>

SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-CausalNode-Addendum-1.0

Additional terms and conditions apply to the Program's original works; see
[`LICENSE-ADDENDUM`](../LICENSE-ADDENDUM) for the binding English text.

Bundled third-party components (Mozilla Firefox ESR under MPL-2.0, Git under
GPLv2, and system X11 libraries) are not owned by the CausalNode author and
are not covered by the addendum; each keeps its own license and all notices
are preserved in full. Trademarks are the property of their respective owners;
no endorsement is implied.

## Contacto

- Correo: wh_12_sail@outlook.com
- QQ: 784968803
- Bilibili: [wh_12_sail](https://space.bilibili.com/3632301611157958)

Una persona no puede terminarlo; varias sí. Si falta algo o un juicio es incorrecto, no dudes en ponerte en contacto.
