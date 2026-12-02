# Urban OS — Motor Algorítmico para una Smart City

Aplicación de consola en C++17 que reúne algoritmos de ruteo de emergencias,
infraestructura y evacuación, logística y sectorización sobre datos de una red
vial urbana. Proyecto del equipo T3 para el reto **"Urban OS – Motor Algorítmico
para una Smart City"** del curso **TC2038** (Tecnológico de Monterrey).

> **Estado:** la infraestructura del repositorio está completa (ingesta, CLI,
> registro, mediciones, exportación, pruebas, CI). **Algoritmos implementados:
> 6 de 8** (`dijkstra`, `dag_shortest_path`, `kruskal`, `max_flow_edmonds_karp`,
> `knapsack_01`, `tsp_branch_and_bound`; Módulos 2, 3 y 4 completos). Los dos del
> Módulo 5 siguen como *stubs* que responden "no implementado". El
> [checklist del equipo](#pendientes-para-el-equipo) muestra el avance.

> **Migración del repositorio (1 de diciembre de 2026).** El proyecto se movió de
> [`retotc20382026/T3repository`](https://github.com/retotc20382026/T3repository) (privado, en una organización con plan
> gratuito) a [`renecano/T3repository`](https://github.com/renecano/T3repository) (público).
> Motivo: acceso de colaboradores. En el repo público GitHub sí aplica la protección
> de `main` con los checks requeridos. El historial de commits se copió íntegro
> (`git push --mirror`): mismos commits, SHA y autores. Los PRs #1 a #16, con sus
> revisiones y corridas de CI, quedan en el repo anterior. Los números de PR que
> citan este README y el reporte técnico se refieren a ese repo; en el repo nuevo la
> numeración empieza otra vez en #1.

## Contenido

1. [Problema y fuente del reto](#problema-y-fuente-del-reto)
2. [Módulos elegidos](#módulos-elegidos)
3. [Justificación de módulos](#justificación-de-módulos)
4. [Compilar y correr](#compilar-y-correr)
5. [Uso del CLI](#uso-del-cli)
6. [Demo](#demo)
7. [Mapa del repositorio](#mapa-del-repositorio)
8. [Datos y fuentes](#datos-y-fuentes)
9. [Resultados medidos](#resultados-medidos)
10. [Límites](#límites)
11. [Equipo y roles](#equipo-y-roles)
12. [Pendientes para el equipo](#pendientes-para-el-equipo)
13. [Licencia y atribución](#licencia-y-atribución)

## Problema y fuente del reto

El reto pide un "sistema operativo urbano": un motor que, a partir de datos de
la ciudad (nodos y calles de la red vial), resuelva problemas operativos con
algoritmos clásicos y mida su desempeño. El enunciado y los datos de ejemplo
(`nodos.csv`, `calles.csv`, `traffic_logs.txt`) los proporcionó el profesor del
curso TC2038. Los datos de ejemplo corresponden al centro de Toluca (ver
[`docs/data-findings.md`](docs/data-findings.md)).

El equipo eligió la **Opción A: aplicación de consola en C++**.

## Módulos elegidos

| Módulo | Algoritmos (nombre en el CLI) | Responsable | Estado |
|---|---|---|---|
| 2 – Ruteo de emergencias | `dijkstra`, `dag_shortest_path` | Vanessa Hermosillo (Core 1) | completo (`dijkstra`, `dag_shortest_path`) |
| 3 – Infraestructura y evacuación | `kruskal`, `max_flow_edmonds_karp` | Vanessa Hermosillo (Core 1) | completo (`kruskal`, `max_flow_edmonds_karp`) |
| 4 – Logística operativa | `knapsack_01`, `tsp_branch_and_bound` | Yael (Core 2) | completo (`knapsack_01`, `tsp_branch_and_bound`) |
| 5 – Sectorización | `voronoi_locate`, `optimal_bst` | Yael (Core 2) | stub ([ver avance](#core-2--yael)) |

El **Módulo 1 (procesamiento de cadenas) no se implementa**; por eso
`traffic_logs.txt` no se usa ni se versiona.

## Justificación de módulos

Elegimos los módulos 2, 3, 4 y 5 porque operan directamente sobre las decisiones
críticas de una ciudad (ruteo de ambulancias, infraestructura y evacuación, carga
de recursos y jurisdicción de estaciones) y porque juntos cubren el espectro de
complejidad del curso: polinomial en grafos (Dijkstra con min-heap
O((V+E) log V), DAG O(V+E), Kruskal O(E log E), Edmonds-Karp O(V·E²)),
pseudo-polinomial (mochila 0/1 O(n·W)), exponencial controlada con poda (TSP con
ramificación y poda) y geometría y DP estructural (Voronoi por vecino más cercano
y ABB óptimo de Gilbert y Moore O(n³)). Descartamos el Módulo 1 (cadenas) porque
[TODO: motivo del equipo].

## Compilar y correr

Requisitos: **CMake ≥ 3.20**, un compilador **C++17** y conexión a internet la
primera vez (CMake descarga GoogleTest para las pruebas). El motor no tiene
otras dependencias.

### Windows

**Opción 1 — MSVC (Visual Studio 2022 con "Desarrollo para escritorio con C++")**

```powershell
cmake --preset msvc
cmake --build --preset msvc-release
ctest --preset msvc-release
.\build\msvc\bin\Release\urban_os.exe list
```

**Opción 2 — MinGW-w64 (MSYS2 UCRT64) + Ninja**

```powershell
pip install ninja clang-format==18.1.8
# pip instala en %APPDATA%\Python\Python3xx\Scripts: agrega esa carpeta al PATH.
cmake --preset release -DCMAKE_CXX_COMPILER=g++
cmake --build --preset release
ctest --preset release
.\build\release\bin\urban_os.exe list
```

El ejecutable de MinGW se enlaza estático, así que corre sin las DLL de MSYS2.

### Linux

```sh
sudo apt install build-essential cmake ninja-build   # Debian/Ubuntu
cmake --preset release
cmake --build --preset release
ctest --preset release
./build/release/bin/urban_os list
```

Con sanitizadores (como el CI): `cmake --preset asan && cmake --build --preset asan && ctest --preset asan`.

### Presets disponibles

| Preset | Uso |
|---|---|
| `release` | **medir tiempos**; advertencias como errores |
| `debug` | depurar (los tiempos en Debug no son evidencia) |
| `asan` | Debug + AddressSanitizer + UndefinedBehaviorSanitizer (Linux/macOS) |
| `msvc` | Visual Studio, multi-configuración |

Ejecuta `urban_os` **desde la raíz del repositorio**: el directorio de datos por
defecto es `data/sample`.

## Uso del CLI

### Interactivo

```sh
urban_os
```

Menú por módulo → algoritmo → directorio de datos (Enter = `data/sample`) →
parámetros (validados al teclearlos) → repeticiones → resultado → exportar.

### No interactivo (QA y CI)

```sh
urban_os list                                  # algoritmos, entradas, parámetros y complejidades
urban_os list --module 2                       # filtra por número o clave de módulo
urban_os validate --input data/sample          # valida datos contra docs/data-contracts.md
urban_os run dijkstra --input data/sample \
    --param origin=1 --param destination=5 \
    --repeat 10 --warmup 2 --out output
urban_os run knapsack_01 --input data/fixtures --param capacity=50 --no-export
urban_os run max_flow_edmonds_karp --input data/sample \
    --file capacities=data/fixtures/capacidades.csv --param source=1 --param sink=9
urban_os help
```

| Opción | Descripción |
|---|---|
| `--input <dir>` | directorio de datos (por defecto `data/sample`) |
| `--file <tipo>=<ruta>` | otro archivo para un tipo de entrada (`nodes`, `streets`, `capacities`, `dag`, `supplies`, `tsp_matrix`, `stations`, `colonies`) |
| `--param <clave>=<valor>` | parámetro del algoritmo (ver `list`) |
| `--repeat N` | corridas medidas (por defecto 5) |
| `--warmup N` | corridas de calentamiento sin medir (por defecto 0) |
| `--out <dir>` | directorio de salida (por defecto `output`) |
| `--no-export` | no escribe JSON ni `benchmarks.csv` |
| `--max-memory-mb <MB>` | **opción global** (cualquier comando, también el menú): tope de memoria del proceso. `0` = sin tope |

**Tope de memoria.** Para que un algoritmo que crece de más no congele la
máquina (la laptop de referencia del equipo tiene 8 GB), `urban_os` se pone un
tope de memoria al arrancar. Si un algoritmo o la carga de datos lo rebasa, la
corrida termina con **"memoria insuficiente"**, el tope usado y el **código de
salida 7**, sin colapsar.

| Origen del tope | Prioridad |
|---|---|
| `--max-memory-mb <MB>` | 1 (gana) |
| variable de entorno `URBAN_OS_MAX_MEMORY_MB` | 2 |
| 75 % de la RAM física | 3 (por defecto) |

Valores válidos: `0` (sin tope) o de 64 MB a 1 PB. Un valor inválido, incluso en
la variable de entorno, es un error de uso (código 2): nunca se ignora en
silencio. Funciona en Windows (Job Object) y Linux (`setrlimit`). En macOS y en
las compilaciones con sanitizers queda desactivado. La consola muestra el tope en
la línea `Tope memoria:` y el JSON lo registra en `memory_limit`.

Cada corrida exportada genera `output/<algoritmo>_<timestamp>.json` y agrega
una fila a `output/benchmarks.csv`. Esquemas en
[`docs/data-contracts.md`](docs/data-contracts.md#salidas).

**Códigos de salida:** 0 ok · 1 error interno · 2 uso incorrecto · 3 datos
(faltantes o inválidos) · 4 no implementado · 5 el algoritmo no pudo resolver la
entrada · 6 error al exportar · 7 memoria insuficiente. El programa nunca colapsa: todo error se reporta
con mensaje claro y archivo/línea cuando aplica.

## Demo

`scripts/demo.py` corre el binario real `urban_os` con los escenarios de
[`scripts/demo_scenarios.json`](scripts/demo_scenarios.json) y muestra el sistema integrado de punta a punta:

```sh
cmake --build --preset release                 # binario Release
python scripts/demo.py                         # demo completa
python scripts/demo.py --check                 # verificación (la corre ctest y el CI)
python scripts/demo.py --bin <ruta/urban_os>   # otro binario (por defecto build/<preset>/bin)
```

Qué demuestra:

1. **Los algoritmos, en orden por módulo:** resultado clave, mediana en ms y estado.
   - **OK:** sale con 0 y coincide con el valor esperado del JSON.
   - **PENDIENTE:** stub, código 4.
   - **ERROR:** cualquier otra cosa.

   También indica si los datos son **REALES** (profesor), **DEMO** (derivados de los
   del profesor) o **SINTÉTICOS** (fixtures). Dijkstra usa 2 → 8 con los datos del
   profesor: 3300 m por 2 → 4 → 6 → 8.
2. **La robustez:** casos inválidos con su mensaje y su código de salida.

   | Caso | Código |
   |---|---:|
   | nodo inexistente | 2 |
   | parámetro faltante | 2 |
   | DAG con ciclo | 5 |
   | archivo inexistente | 3 |
   | CSV sin las columnas requeridas | 3 |
   | algoritmo desconocido | 2 |
   | `source = sink` en flujo máximo | 2 |
   | TSP fuera de 10 a 15 nodos | 2 |
   | tope de memoria bajo (`--max-memory-mb 64`) | 7 |

   Los archivos inválidos se generan en una carpeta temporal y se borran al terminar.
3. **Las salidas:** los JSON y `benchmarks.csv` de la corrida quedan en `output/demo/`.

El script no tiene datos propios. Cuando lleguen datasets reales (OSM, DENUE), o un
stub pase a implementado, solo se cambia `scripts/demo_scenarios.json`. La prueba
`demo.integration_check` de `ctest` corre `--check` contra el binario recién
compilado en los jobs de Linux (GCC y Clang), Windows (MSVC) y sanitizers. Con
sanitizers, el caso de memoria queda como OMITIDO porque ahí el tope está
desactivado por diseño.

## Mapa del repositorio

```
.
├── CMakeLists.txt, CMakePresets.json, cmake/   build (urban_core, urban_modules, urban_cli, urban_os)
├── include/urban/core/        API del núcleo: csv, json_writer, timer, result, errors,
│                              records, loaders, registry, text, platform
├── include/urban/modules/     API de cada módulo: routing, infrastructure, logistics, sectorization
├── src/core/                  implementación del núcleo
├── src/modules/<modulo>/      un .cpp por algoritmo + registro del módulo + CMakeLists propio
├── src/cli/                   main, menú interactivo, parseo de argumentos, runner
├── tests/core/, tests/cli/    pruebas (GoogleTest) del núcleo y del CLI
├── tests/modules/             pruebas por algoritmo (ver su README)
├── data/sample/               datos del profesor (originales, sin modificar)
├── data/fixtures/             datos SINTÉTICOS solo para pruebas
├── data/raw/, data/large/     descargas y datasets grandes (ignorados por git)
├── scripts/                   inspección de datos, formato, benchmarks de QA
├── docs/                      arquitectura, contratos de datos, hallazgos, diagramas EPS
└── .github/                   CI, plantilla de PR, CODEOWNERS
```

Documentación:

- [`docs/architecture.md`](docs/architecture.md): capas, registro, decisiones y cómo escala a OSM.
- [`docs/data-contracts.md`](docs/data-contracts.md): esquema de cada archivo de entrada y de las salidas.
- [`docs/data-findings.md`](docs/data-findings.md): inspección de los datos del profesor.
- [`docs/eps.md`](docs/eps.md): diagramas Entradas–Procesos–Salidas, general y por algoritmo.
- [`docs/reporte-tecnico.md`](docs/reporte-tecnico.md): reporte técnico del proyecto (borrador vivo): arquitectura, análisis asintótico, ejecución, calidad y pruebas de estrés.
- [`CONTRIBUTING.md`](CONTRIBUTING.md): ramas, commits, PRs, cómo registrar un algoritmo y sus pruebas.

## Datos y fuentes

| Directorio | Contenido | Fuente | Versionado |
|---|---|---|---|
| `data/sample/` | `nodos.csv` (15 nodos), `calles.csv` (22 calles) | profesor del curso | sí (sin modificar) |
| `data/sample/traffic_logs.txt` | log de tráfico del Módulo 1 | profesor del curso | **no** (módulo descartado) |
| `data/fixtures/` | suministros, matriz TSP, estaciones, colonias, capacidades, DAG | **sintéticos**, hechos por el equipo | sí; **no son evidencia** |
| `data/demo/` | estaciones de demo derivadas de `nodos.csv` (nodos 7, 9, 14) | `scripts/data/make_demo_stations.py` (Data & QA) | sí |
| `data/raw/` | descargas crudas | OpenStreetMap (ODbL), INEGI DENUE | no |
| `data/large/` | datasets convertidos grandes | derivados de `data/raw/` con scripts | no |

Pendiente de Data & QA (Alberto Guillen): red vial completa (OSM),
capacidades (OSM: carriles × capacidad por carril del HCM), DAG de dependencias
de obras públicas, estaciones (demo derivada de `nodos.csv` y DENUE),
suministros, matriz TSP y colonias con frecuencias. Ver
[`docs/data-contracts.md`](docs/data-contracts.md#datos-que-debe-conseguir-data--qa).

## Resultados medidos

_Pendiente con datos reales._ Las primeras mediciones de escalamiento (Dijkstra
sobre datos **sintéticos** de 10³ a 10⁵ nodos, en Release, con hardware y
compilador) están en la [sección 9.2 del reporte técnico](docs/reporte-tecnico.md#92-resultados).
No son evidencia sobre la ciudad. Cuando existan corridas con datasets reales
(OSM, DENUE), esta sección las resumirá desde `output/benchmarks.csv`, excluyendo
las sintéticas.

## Límites

Lo que **hoy** no hace o no está verificado:

- 2 de los 8 algoritmos siguen siendo stubs (código 4, "no implementado"): los del
  Módulo 5 (`voronoi_locate`, `optimal_bst`). Los Módulos 2, 3 y 4 están completos.
- `calles.csv` no trae capacidades ni es un DAG. El método y el modelo ya están
  decididos (capacidades desde OSM con valores del HCM; DAG de dependencias de
  obras públicas), pero los datos reales aún no existen: hoy solo hay fixtures
  sintéticos.
- **SUPUESTO pendiente de confirmar con el profesor:** `Es_Un_Sentido` `True` =
  solo origen → destino, `False` = doble sentido. También es suposición el datum
  WGS84 de las coordenadas.
- `voronoi_locate` debe proyectar lat/lon a metros antes de medir distancias
  euclidianas; la precisión depende de la proyección elegida (equirectangular
  local o UTM 14N).
- `timing` mide la llamada completa al algoritmo (construcción de estructuras +
  algoritmo + salida). La ingesta se reporta aparte en `load_ms`.
- `estimated_bytes` lo estima cada módulo; no es una medición del uso real de
  memoria del proceso.
- Todos los registros de las entradas se mantienen en memoria (O(n + m)): bien
  para una ciudad, no para un país.
- El tope de memoria no existe en macOS (el kernel no aplica `RLIMIT_AS`) ni en
  las compilaciones con sanitizers. Ahí, una corrida que agote la memoria de
  todo el sistema puede terminar sin mensaje. En Linux el tope limita el espacio
  de direcciones virtual, que es algo mayor que la memoria realmente usada.
- Compilación y pruebas: en el CI con GCC y Clang (Linux) y MSVC (Windows), más
  ASan/UBSan; localmente con GCC 16.1 (MinGW-w64 UCRT64) en Windows.

## Equipo y roles

| Integrante | Rol | Responsabilidad |
|---|---|---|
| René Cano | Integration Architect | repositorio, revisión y fusión de PRs, integración, arquitectura y diagramas EPS, CI |
| Vanessa Hermosillo | Lead Algorithm Engineer, Core 1 | Módulo 2 (Ruteo de emergencias) y Módulo 3 (Infraestructura y evacuación); estructura de grafo |
| Yael | Lead Algorithm Engineer, Core 2 | Módulo 4 (Logística operativa) y Módulo 5 (Sectorización) |
| Alberto Guillen | Data & QA Engineer | datasets OSM/DENUE, casos de prueba, pruebas de estrés y reporte técnico |

Responsable de cada algoritmo: comentario de cabecera de su archivo en
`src/modules/` y tabla en [`docs/architecture.md`](docs/architecture.md#responsables-por-algoritmo).

## Pendientes para el equipo

Checklist vivo del proyecto. **Cada PR marca su casilla al completarse:** el PR
que termina un punto cambia `- [ ]` por `- [x]` en este README, dentro del mismo
PR, y el Integration Architect lo verifica al fusionar. Formato de cada punto:
tarea — responsable · rama. "Sin rama" indica un trabajo fuera del repositorio
(configuración de GitHub, acuerdos con el equipo o el profesor). "Rama por
definir" indica un trabajo del repositorio que aún no tiene rama asignada. Los
nombres de rama siguen la convención de [`CONTRIBUTING.md`](CONTRIBUTING.md#ramas):
`feature/<algoritmo>`, `feature/graph` para la estructura compartida y
`data/<tema>` para datos y QA.

### Entregas

**Entrega intermedia (semana 3)**

- [ ] Diagramas EPS revisados — René Cano · rama por definir
- [x] Al menos 2 módulos funcionando (Módulos 2 y 3) — Vanessa Hermosillo y Yael · ramas de sus algoritmos
- [ ] Lectura dinámica de datasets sin hardcodear — todo el equipo · todas las ramas
- [ ] Commits semánticos de todos los roles — todo el equipo · todas las ramas

**Entrega final (semana 5)**

- [ ] Los 4 módulos integrados en el CLI — René Cano · ramas de cada algoritmo
- [ ] Pruebas de estrés con datasets masivos — Alberto Guillen · `data/stress-tests`
- [ ] Reporte técnico en Markdown/Marp — René Cano y Alberto Guillen · rama por definir
- [ ] Defensa individual de Big O — cada integrante · sin rama

### Integración — René Cano

- [x] Estructura base, CMake, CLI, contratos de datos y CI — René Cano · `chore/project-setup`
- [x] Protección de main con checks requeridos (repo público `renecano/T3repository`) — René Cano · `chore/migrate-repo`
- [ ] Validar con el equipo la justificación de módulos — René Cano · sin rama
- [ ] Confirmar con el profesor el significado de `Es_Un_Sentido` — René Cano · sin rama
- [ ] Integración final de los 8 algoritmos — René Cano · rama por definir
- [ ] Reporte técnico (con Data & QA) — René Cano y Alberto Guillen · rama por definir

### Core 1 — Vanessa Hermosillo

- [x] Estructura de grafo (se fusiona antes que los algoritmos de M2 y M3) — Vanessa Hermosillo · `feature/graph`
- [x] Min-heap propio + Dijkstra (el min-heap va en la misma rama) — Vanessa Hermosillo · `feature/dijkstra`
- [x] Camino crítico en DAG con detección de ciclos — Vanessa Hermosillo · `feature/dag_shortest_path`
- [x] Union-Find + Kruskal — Vanessa Hermosillo · `feature/kruskal`
- [x] Edmonds-Karp — Vanessa Hermosillo · `feature/max_flow_edmonds_karp`

### Core 2 — Yael

- [x] Mochila 0/1 con reconstrucción de la solución — Yael · `feature/knapsack_01`
- [x] TSP con ramificación y poda y conteo de ramas podadas — Yael · `feature/tsp_branch_and_bound`
- [ ] Voronoi con proyección a metros — Yael · `feature/voronoi_locate`
- [ ] ABB óptimo de Gilbert y Moore y comparación contra ABB balanceado — Yael · `feature/optimal_bst`

### Data & QA — Alberto Guillen

- [x] Script que genere `data/demo/estaciones.csv` desde `nodos.csv` — Alberto Guillen · `data/demo-stations`
- [x] Generador sintético de 10³ a 10⁶ validado contra el contrato (para las pruebas de estrés) — Alberto Guillen · `data/datasets`
- [ ] Tabla de capacidad por carril con cita del HCM — Alberto Guillen · `data/hcm-capacities`
- [ ] Descarga y conversión de OSM al contrato de calles — Alberto Guillen · `data/osm-ingest`
- [ ] Descarga y conversión del DENUE al contrato de estaciones — Alberto Guillen · `data/denue-ingest`
- [ ] Datasets con fuente para obras públicas, suministros, matriz TSP y colonias con frecuencia — Alberto Guillen · `data/datasets`
- [x] Pruebas cruzadas de `dijkstra` contra Bellman-Ford (200 grafos aleatorios) — Alberto Guillen · `data/qa-tests`
- [ ] Pruebas de estrés con capturas de tiempos — Alberto Guillen · `data/stress-tests`

## Licencia y atribución

Código bajo licencia [MIT](LICENSE) © 2026 Equipo T3 – TC2038.

- Datos de ejemplo (`data/sample/`): proporcionados por el profesor del curso
  TC2038 para el reto; se redistribuyen sin modificar solo con fines académicos.
- OpenStreetMap: © OpenStreetMap contributors, licencia ODbL 1.0 (al usar datos
  de `data/raw/`/`data/large/`).
- INEGI DENUE: fuente INEGI, Directorio Estadístico Nacional de Unidades
  Económicas, bajo los Términos de libre uso de la información del INEGI.
- [GoogleTest](https://github.com/google/googletest) (BSD-3-Clause): solo para
  pruebas, se descarga al compilar y no se distribuye con el motor.
