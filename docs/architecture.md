# Arquitectura

## Capas

```mermaid
flowchart TB
    subgraph EXE["urban_os (ejecutable)"]
        MAIN["src/cli/main.cpp<br/>UTF-8 en Windows · última barrera de excepciones"]
    end
    subgraph CLI["urban_cli (biblioteca)"]
        APP["app.cpp · despacho de comandos"]
        ARGS["args.cpp · parseo no interactivo"]
        MENU["menu.cpp · menú interactivo"]
        RUN["runner.cpp · ejecutar, imprimir, list, validate"]
    end
    subgraph MOD["urban_modules (biblioteca)"]
        ALL["register_all.cpp"]
        M2["routing/ · M2"]
        M3["infrastructure/ · M3"]
        M4["logistics/ · M4"]
        M5["sectorization/ · M5"]
    end
    subgraph CORE["urban_core (biblioteca)"]
        CSV["csv · lector streaming"]
        LOAD["loaders · records · validación"]
        REG["registry · contrato de algoritmos"]
        TIM["timer"]
        RES["result · JSON + benchmarks.csv"]
        JSON["json_writer"]
        TXT["text · platform · errors"]
    end
    MAIN --> APP
    APP --> ARGS & MENU & RUN
    APP --> ALL
    ALL --> M2 & M3 & M4 & M5
    RUN --> REG & LOAD & TIM & RES
    M2 & M3 & M4 & M5 --> REG
    LOAD --> CSV
    RES --> JSON
```

Las dependencias van **solo hacia abajo**: `urban_core` no conoce a ningún
módulo ni al CLI; un módulo no conoce a otro módulo ni al CLI. Cada capa es una
biblioteca estática de CMake, así que una dependencia en sentido contrario ni
siquiera enlaza.

| Objetivo CMake | Contenido | Dueño |
|---|---|---|
| `urban_core` | `include/urban/core/`, `src/core/` | René Cano (Integration Architect) |
| `urban_modules` | `src/modules/routing/`, `src/modules/infrastructure/` y estructura de grafo compartida | Vanessa Hermosillo (Core 1) |
| `urban_modules` | `src/modules/logistics/`, `src/modules/sectorization/` | Yael (Core 2) |
| `urban_modules` | `register_all.cpp`, `include/urban/modules/all.hpp` | René Cano |
| `urban_cli` | `src/cli/` (excepto `main.cpp`) | René Cano |
| `urban_os` | `src/cli/main.cpp` | René Cano |
| `urban_core_tests`, `urban_cli_tests` | `tests/core/`, `tests/cli/` | René Cano |
| `urban_<modulo>_tests` | `tests/modules/<modulo>/` | responsable del módulo, con casos de Alberto Guillen (Data & QA) |
| Datos y benchmarks | `data/`, `scripts/` (conversión OSM/DENUE, estrés) | Alberto Guillen (Data & QA) |

### Responsables por algoritmo

Cada stub lleva su responsable en el comentario de cabecera de su archivo.
Quien implementa un algoritmo lo defiende individualmente; René Cano revisa y
fusiona todos los PRs.

| Algoritmo | Módulo | Archivo | Responsable | Rama |
|---|---|---|---|---|
| `dijkstra` | 2 – Ruteo de emergencias | `src/modules/routing/dijkstra.cpp` | Vanessa Hermosillo (Core 1) | `feature/dijkstra` |
| `dag_shortest_path` | 2 – Ruteo de emergencias | `src/modules/routing/dag_shortest_path.cpp` | Vanessa Hermosillo (Core 1) | `feature/dag_shortest_path` |
| `kruskal` | 3 – Infraestructura y evacuación | `src/modules/infrastructure/kruskal.cpp` | Vanessa Hermosillo (Core 1) | `feature/kruskal` |
| `max_flow_edmonds_karp` | 3 – Infraestructura y evacuación | `src/modules/infrastructure/max_flow_edmonds_karp.cpp` | Vanessa Hermosillo (Core 1) | `feature/max_flow_edmonds_karp` |
| `knapsack_01` | 4 – Logística operativa | `src/modules/logistics/knapsack_01.cpp` | Yael (Core 2) | `feature/knapsack_01` |
| `tsp_branch_and_bound` | 4 – Logística operativa | `src/modules/logistics/tsp_branch_and_bound.cpp` | Yael (Core 2) | `feature/tsp_branch_and_bound` |
| `voronoi_locate` | 5 – Sectorización | `src/modules/sectorization/voronoi_locate.cpp` | Yael (Core 2) | `feature/voronoi_locate` |
| `optimal_bst` | 5 – Sectorización | `src/modules/sectorization/optimal_bst.cpp` | Yael (Core 2) | `feature/optimal_bst` |

La **estructura de grafo** (lista de adyacencia propia y mapeo de IDs a índices
densos, ver *IDs de 64 bits* abajo) es responsabilidad de Vanessa Hermosillo
(Core 1). La comparten `dijkstra`, `dag_shortest_path`, `kruskal` y
`max_flow_edmonds_karp`, todos en sus módulos.

## Registro de algoritmos

Cada algoritmo se describe con un `AlgorithmInfo` (`include/urban/core/registry.hpp`):

| Campo | Para qué |
|---|---|
| `name` | identificador único `snake_case` (CLI, JSON, rama `feature/<name>`) |
| `module` | clave del módulo (`routing`, `infrastructure`, `logistics`, `sectorization`) |
| `description` | texto del menú y de `list` |
| `time_complexity`, `space_complexity` | cota declarada; se muestra en `list` y se justifica en el PR |
| `inputs` | tipos de archivo que requiere; el CLI los carga y valida **antes** de llamar `run` |
| `params` | `ParamSpec` con tipo (`Integer`, `Real`, `Text`), requerido/default y `choices` opcionales |
| `run` | `Expected<AlgorithmOutput>(const RunContext&)` |

`Registry::add` rechaza registros inválidos: nombres que no son `snake_case`,
duplicados, módulo inexistente, falta de `run` o de complejidades, parámetros
repetidos, o defaults que no cumplen su propio tipo. Un registro inválido hace
fallar las pruebas de inmediato.

Flujo para agregar un algoritmo (sin tocar `main.cpp`, el CLI ni otro módulo):

1. `src/modules/<modulo>/<algoritmo>.cpp` con la función `run_<algoritmo>`.
2. Declararla en `include/urban/modules/<modulo>.hpp`.
3. Agregar el `.cpp` a `src/modules/<modulo>/CMakeLists.txt`.
4. Registrarla en `src/modules/<modulo>/<modulo>_module.cpp`.
5. Pruebas en `tests/modules/<modulo>/`.

### Contrato de ejecución

```
CLI: resolve_params(spec, --param)        -> ParamMap (tipos validados, defaults)
     load_dataset(--input/--file, inputs) -> Dataset   (medido una vez: load_ms)
     measure(repeat, warmup, run(ctx))    -> TimingStats (cada llamada completa)
     Result + export_result               -> JSON + fila de benchmarks.csv
```

- `run` recibe registros ya validados (`ctx.data.nodes()`...) y parámetros ya
  tipados (`ctx.params.integer("origin")`). Pedir una entrada no declarada lanza
  `std::logic_error`, que el CLI reporta como error interno.
- **Qué mide `timing`:** la llamada completa a `run`, es decir, construcción de
  estructuras + algoritmo + armado de la salida. La ingesta del CSV no entra
  (va en `load_ms`). Si un ingeniero quiere separar fases, agrega métricas propias
  (p. ej. `build_ms`) en `metrics`.
- Errores esperables se **regresan** (`ErrorCode::InvalidArgument`,
  `AlgorithmError`...) y nunca se lanzan. Aun así, cualquier excepción que escape
  de `run` (incluida `std::bad_alloc`) se atrapa y se convierte en un error
  reportable: el programa nunca colapsa.
- Los stubs regresan `core::not_implemented(...)`; el CLI responde código 4 y
  `ctest` marca la prueba de humo como *Skipped* hasta que exista la
  implementación.

## Decisiones

### Sin dependencias de terceros en el motor

Lector CSV, escritor JSON, conversión de números, validación UTF-8 y fechas UTC
son propios. Razones: el reto lo exige, el binario compila igual en MSVC, GCC y
Clang sin gestor de paquetes, y cada componente tiene pruebas propias. La única
dependencia externa es **GoogleTest 1.17.0**, solo en pruebas, descargada con
`FetchContent` y fijada por hash SHA-256.

### Ingesta por streaming

`CsvReader` lee byte a byte de un `std::streambuf` y entrega una fila a la vez.
La memoria de lectura es O(registro más grande), con tope configurable de 1 MiB.
Nunca carga el archivo completo en un `std::string`. Los cargadores sí acumulan
los registros validados en vectores (eso es inevitable para los algoritmos); la
memoria total es O(filas). Con la laptop de 8 GB del equipo como referencia, un
millón de calles ocupa unos 40 MB como `StreetRecord`.

### Conversión estricta e independiente del locale

Números con `std::from_chars`/`std::to_chars`: sin coma decimal, sin `NaN`/`inf`
y sin depender de la configuración regional del sistema (en Windows en español
`printf` podría usar coma). Los reales se escriben con la representación más
corta que conserva el valor exacto.

### IDs de 64 bits y mapeo a índices densos

`NodeId` es `int64_t` porque los IDs de OpenStreetMap ya superan 2³². Los
cargadores **conservan los IDs originales**: no construyen el grafo. La
estructura de grafo de Core 1 (Vanessa Hermosillo) debe:

1. construir un mapeo `ID → índice denso 0..V-1` (vector ordenado + búsqueda
   binaria, O(V log V), o tabla hash),
2. guardar la lista de adyacencia indexada por índice denso, porque los IDs de
   OSM no son contiguos y no sirven como índice de arreglo,
3. traducir de vuelta a IDs originales en la salida.

La validación de referencias (calle → nodo existente) ya ocurre al cargar, así
que el mapeo no necesita manejar IDs desconocidos.

### Errores como valores

`Expected<T>` / `Status` (`errors.hpp`) en lugar de excepciones para errores
esperables. Cada error lleva código, mensaje en español, archivo y línea. Los
códigos de salida del proceso se derivan del `ErrorCode`, y QA puede automatizar
sobre ellos.

### Evidencia honesta

- Cada JSON y fila de `benchmarks.csv` incluye compilador, plataforma y tipo de
  compilación; el CLI avisa si el binario es Debug.
- `data/fixtures/` tiene un marcador `SYNTHETIC.md`. Toda corrida que lo use
  queda marcada `synthetic=true`.
- `timing.samples` guarda todas las muestras, no solo los agregados.

### Tope de memoria del proceso

Problema: sin tope, una corrida que crece de más (p. ej. una salida O(V²))
agota la RAM y el archivo de paginación de **todo el sistema**. La máquina se
congela y el sistema operativo termina el proceso sin que el CLI alcance a
reportar nada. Se observó en la revisión del PR #8: con 20 000 vértices, un
minuto sin responder y luego *segmentation fault*.

Decisión: `urban_os` se impone un tope al arrancar (`include/urban/core/memory_limit.hpp`):

| Aspecto | Decisión |
|---|---|
| Valor | `--max-memory-mb` > `URBAN_OS_MAX_MEMORY_MB` > 75 % de la RAM física; `0` = sin tope; de 64 MB a 1 PB |
| Windows | Job Object con `JOB_OBJECT_LIMIT_PROCESS_MEMORY` (memoria comprometida del proceso) |
| Linux | `setrlimit(RLIMIT_AS)` (espacio de direcciones virtual) |
| macOS | no soportado: el kernel no aplica `RLIMIT_AS`; se registra `source = unsupported` |
| Sanitizers | desactivado siempre (`URBAN_SANITIZERS_ENABLED`): ASan reserva terabytes de memoria virtual |
| Al rebasarlo | la asignación falla dentro del proceso → `std::bad_alloc` → `ErrorCode::OutOfMemory` → **"memoria insuficiente"** con el tope usado y **código de salida 7**. Aplica al algoritmo, a la carga de datos y a `main` |
| Evidencia | consola (`Tope memoria:`) y JSON (`memory_limit`: `active`, `limit_mb`, `physical_mb`, `source`) |
| Si el sistema lo rechaza | se continúa sin tope, con aviso en consola y `source = unavailable` |

El tope lo aplica solo el ejecutable (`run_app(..., apply_process_limits=true)`):
las pruebas unitarias corren sin tope. La prueba `cli.memory_guard.out_of_memory`
es un ejecutable aparte que sí aplica un tope real de 256 MB, lo rebasa a
propósito y verifica el código 7 y el registro en el `Result`.

La función que decide el tope (`plan_memory_limit`) es pura y se prueba en
unidad. La que lo aplica (`apply_memory_limit`) es la única que depende de la
plataforma.

### Portabilidad

- C++17 estricto (`CMAKE_CXX_EXTENSIONS OFF`), `-Wall -Wextra -Wpedantic` y
  `/W4 /permissive-` sin advertencias (el CI usa `-Werror` y `/WX`).
- MSVC con `/utf-8`: los fuentes en UTF-8 con comentarios en español compilan
  igual en todas las plataformas.
- Windows: la consola se pone en UTF-8 y los argumentos se leen en UTF-16 y se
  convierten, así que las rutas con acentos funcionan.
- MinGW: `libstdc++` se enlaza estática para que `urban_os.exe` no dependa de qué
  DLL aparezca primero en el `PATH`.
- Marcas de tiempo UTC calculadas sin `gmtime`, que no es reentrante y difiere
  entre plataformas.

## Escalar a datasets de OpenStreetMap

| Aspecto | Estado actual | Qué falta |
|---|---|---|
| IDs grandes | `int64_t` | — |
| Lectura | streaming, O(registro) | — |
| Validación | O(n log n) por ordenamiento para duplicados y referencias | — |
| Memoria de registros | O(n + m) | medir con datasets reales (QA) |
| Conversión OSM → CSV | — | script en `scripts/` (Data & QA, ver `data/raw/README.md`) |
| Algoritmos | 6 de 8 implementados (Módulos 2, 3 y 4: Dijkstra con min-heap, Kruskal con Union-Find...); Voronoi y ABB óptimo siguen como stubs | medir con datasets reales de OSM (QA) y terminar el Módulo 5 |
| Estimación de memoria | campo `estimated_bytes` por módulo | que cada módulo lo llene |

Límites conocidos de este diseño:

- `Dataset` mantiene en memoria todos los registros de las entradas declaradas.
  Para una ciudad completa es aceptable (decenas a cientos de MB), pero no lo es
  para un país entero.
- `knapsack_01` es pseudo-polinomial: la tabla de O(n·W) crece con el **valor**
  de W. Con W grande puede exceder la RAM; el módulo debe documentar su límite.
- `tsp_branch_and_bound` es exponencial en el peor caso; por eso el reto lo
  limita a 10–15 puntos.
