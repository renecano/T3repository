# Urban OS — Algorithmic Engine for a Smart City

A C++17 console application that brings together algorithms for emergency routing,
infrastructure and evacuation, logistics and sectorization over data from an urban
road network. Project by team T3 for the challenge **"Urban OS – Motor Algorítmico
para una Smart City"** (algorithmic engine for a smart city) of the course
**TC2038** (Tecnológico de Monterrey).

> **Status:** the 8 algorithms of modules 2, 3, 4 and 5 are implemented,
> integrated into the CLI and run in the demo with real data: 8 of 8 (OpenStreetMap,
> INEGI DENUE, IFRC/ICRC catalog and DSLIB; DSLIB is not versioned, see [Demo](#demo)).
> 313 `ctest` tests, all passing.
> The [team checklist](#pending-items-for-the-team) shows what is missing.

> **Repository migration (December 1, 2026).** The project moved from
> [`retotc20382026/T3repository`](https://github.com/retotc20382026/T3repository) (private, in an organization on the
> free plan) to [`renecano/T3repository`](https://github.com/renecano/T3repository) (public).
> Reason: collaborator access. In the public repo GitHub does enforce the protection
> of `main` with the required checks. The commit history was copied in full
> (`git push --mirror`): same commits, SHAs and authors. PRs #1 to #16, with their
> reviews and CI runs, remain in the previous repo. The PR numbers cited by this
> README and the technical report refer to that repo; in the new repo the
> numbering starts again at #1.

## Contents

1. [Problem and source of the challenge](#problem-and-source-of-the-challenge)
2. [Chosen modules](#chosen-modules)
3. [Rationale for the modules](#rationale-for-the-modules)
4. [Build and run](#build-and-run)
5. [Using the CLI](#using-the-cli)
6. [Demo](#demo)
7. [Repository map](#repository-map)
8. [Data and sources](#data-and-sources)
9. [Measured results](#measured-results)
10. [Limits](#limits)
11. [Team and roles](#team-and-roles)
12. [Pending items for the team](#pending-items-for-the-team)
13. [License and attribution](#license-and-attribution)

## Problem and source of the challenge

The challenge asks for an "urban operating system": an engine that, from city data
(nodes and streets of the road network), solves operational problems with classic
algorithms and measures their performance. The statement and the sample data
(`nodos.csv`, `calles.csv`, `traffic_logs.txt`) were provided by the professor of
the TC2038 course. The sample data corresponds to downtown Toluca (see
[`docs/data-findings.md`](docs/data-findings.md)).

The team chose **Option A: a console application in C++**.

## Chosen modules

| Module | Algorithms (name in the CLI) | Owner | Status | Real data in the demo |
|---|---|---|---|---|
| 2 – Emergency routing | `dijkstra`, `dag_shortest_path` | Vanessa Hermosillo (Core 1) | complete | OSM road network; DSLIB construction project |
| 3 – Infrastructure and evacuation | `kruskal`, `max_flow_edmonds_karp` | Vanessa Hermosillo (Core 1) | complete | OSM road network; OSM + HCM/MATSim capacities |
| 4 – Operational logistics | `knapsack_01`, `tsp_branch_and_bound` | Yael (Core 2) | complete | IFRC/ICRC catalog; OSM + DENUE street-distance matrix |
| 5 – Sectorization | `voronoi_locate`, `optimal_bst` | Yael (Core 2) | complete | DENUE stations; DENUE neighborhoods |

**Module 1 (string processing) is not implemented**; that is why
`traffic_logs.txt` is neither used nor versioned.

## Rationale for the modules

We chose modules 2, 3, 4 and 5 because they operate directly on a city's critical
decisions (ambulance routing, infrastructure and evacuation, resource loading and
station jurisdiction) and because together they cover the course's spectrum of
complexity: polynomial on graphs (Dijkstra with a min-heap O((V+E) log V), DAG
O(V+E), Kruskal O(E log E), Edmonds-Karp O(V·E²)), pseudo-polynomial (0/1 knapsack
O(n·W)), exponential controlled with pruning (TSP with branch and bound), and
geometry and structural DP (Voronoi by nearest neighbor and Gilbert and Moore's
optimal BST O(n³)).

We discarded Module 1 (strings) for three reasons: (1) its algorithms (Trie O(L)
per query, KMP O(n + m), Manacher O(n)) are linear or nearly linear and do not
contribute a complexity class the other modules do not cover; (2) its impact is
analytical (historical records and autocomplete), while the other four make
operational decisions during an emergency; (3) it required a data source of its
own, while M2, M3, M4 and M5 share the OpenStreetMap road network and the DENUE
with a single ingestion.

## Build and run

Requirements: **CMake ≥ 3.20**, a **C++17** compiler and an internet connection the
first time (CMake downloads GoogleTest for the tests). The engine has no other
dependencies.

### Windows

**Option 1 — MSVC (Visual Studio 2022 with "Desktop development with C++")**

```powershell
cmake --preset msvc
cmake --build --preset msvc-release
ctest --preset msvc-release
.\build\msvc\bin\Release\urban_os.exe list
```

**Option 2 — MinGW-w64 (MSYS2 UCRT64) + Ninja**

```powershell
pip install ninja clang-format==18.1.8
# pip installs into %APPDATA%\Python\Python3xx\Scripts: add that folder to PATH.
cmake --preset release -DCMAKE_CXX_COMPILER=g++
cmake --build --preset release
ctest --preset release
.\build\release\bin\urban_os.exe list
```

The MinGW executable is linked statically, so it runs without the MSYS2 DLLs.

### Linux

```sh
sudo apt install build-essential cmake ninja-build   # Debian/Ubuntu
cmake --preset release
cmake --build --preset release
ctest --preset release
./build/release/bin/urban_os list
```

With sanitizers (like CI): `cmake --preset asan && cmake --build --preset asan && ctest --preset asan`.

### Available presets

| Preset | Use |
|---|---|
| `release` | **measuring times**; warnings as errors |
| `debug` | debugging (Debug times are not evidence) |
| `asan` | Debug + AddressSanitizer + UndefinedBehaviorSanitizer (Linux/macOS) |
| `msvc` | Visual Studio, multi-configuration |

Run `urban_os` **from the repository root**: the default data directory is
`data/sample`.

## Using the CLI

### Interactive

```sh
urban_os
```

Menu by module → algorithm → data directory (Enter = `data/sample`) →
parameters (validated as you type them) → repetitions → result → export.

### Non-interactive (QA and CI)

```sh
urban_os list                                  # algorithms, inputs, parameters and complexities
urban_os list --module 2                       # filters by module number or key
urban_os validate --input data/sample          # validates data against docs/data-contracts.md
urban_os run dijkstra --input data/sample \
    --param origin=1 --param destination=5 \
    --repeat 10 --warmup 2 --out output
urban_os run knapsack_01 --input data/fixtures --param capacity=50 --no-export
urban_os run max_flow_edmonds_karp --input data/sample \
    --file capacities=data/fixtures/capacidades.csv --param source=1 --param sink=9
urban_os help
```

| Option | Description |
|---|---|
| `--input <dir>` | data directory (default `data/sample`) |
| `--file <type>=<path>` | another file for an input type (`nodes`, `streets`, `capacities`, `dag`, `supplies`, `tsp_matrix`, `stations`, `colonies`) |
| `--param <key>=<value>` | algorithm parameter (see `list`) |
| `--repeat N` | measured runs (default 5) |
| `--warmup N` | unmeasured warm-up runs (default 0) |
| `--out <dir>` | output directory (default `output`) |
| `--no-export` | does not write JSON or `benchmarks.csv` |
| `--max-memory-mb <MB>` | **global option** (any command, also the menu): memory cap for the process. `0` = no cap |

**Memory cap.** So that an algorithm that grows too much does not freeze the
machine (the team's reference laptop has 8 GB), `urban_os` sets itself a memory
cap at startup. If an algorithm or the data loading exceeds it, the run ends with
**"memoria insuficiente"** (out of memory), the cap used and **exit code 7**,
without crashing.

| Source of the cap | Priority |
|---|---|
| `--max-memory-mb <MB>` | 1 (wins) |
| environment variable `URBAN_OS_MAX_MEMORY_MB` | 2 |
| 75 % of physical RAM | 3 (default) |

Valid values: `0` (no cap) or from 64 MB to 1 PB. An invalid value, even in the
environment variable, is a usage error (code 2): it is never silently ignored.
It works on Windows (Job Object) and Linux (`setrlimit`). On macOS and in builds
with sanitizers it is disabled. The console shows the cap in the `Tope memoria:`
line and the JSON records it in `memory_limit`.

Each exported run generates `output/<algorithm>_<timestamp>.json` and adds a row
to `output/benchmarks.csv`. Schemas in
[`docs/data-contracts.md`](docs/data-contracts.md#salidas).

**Exit codes:** 0 ok · 1 internal error · 2 incorrect usage · 3 data (missing or
invalid) · 4 not implemented · 5 the algorithm could not solve the input · 6 export
error · 7 out of memory. The program never crashes: every error is reported with a
clear message and the file/line when applicable.

## Demo

`scripts/demo.py` runs the real `urban_os` binary with the scenarios in
[`scripts/demo_scenarios.json`](scripts/demo_scenarios.json) and shows the integrated system end to end:

```sh
cmake --build --preset release                 # Release binary
python scripts/demo.py                         # full demo
python scripts/demo.py --check                 # verification (run by ctest and CI)
python scripts/demo.py --bin <path/urban_os>   # another binary (default build/<preset>/bin)
```

What it demonstrates:

1. **The algorithms, in order by module:** key result, median in ms and status.
   - **OK:** exits with 0 and matches the expected value in the JSON.
   - **PENDIENTE** (pending): stub, code 4.
   - **ERROR:** anything else.

   It also states whether the data is **REAL** (OSM, DENUE, IFRC/ICRC, DSLIB),
   **DEMO** (derived) or **SYNTHETIC** (fixtures), and checks that the mark matches
   the `synthetic` field of the output JSON. All 8 use real data:

   | Module | Algorithm | Data | Scenario | Expected result |
   |---|---|---|---|---|
   | 2 | `dijkstra` | REAL: OSM | From the Toluca fire station (DENUE 2498804) to the nearest public hospital by street (DENUE 2415880), snapped to nodes as in `tsp_matrix.py` | 927.53 m |
   | 2 | `dag_shortest_path` | REAL: DSLIB C2025-27 (if downloaded) | Critical path of the construction project | 77 days |
   | 3 | `kruskal` | REAL: OSM | Full demo network (9,543 intersections); it is connected, so the result is a tree | 533,765.15 m, 9,542 streets, 1 component |
   | 3 | `max_flow_edmonds_karp` | REAL: OSM + HCM/MATSim table | From downtown Toluca to the exit toward the México–Toluca highway (see below) | 4,275 veh/h; minimum cut of 4,275 veh/h, 2 arcs |
   | 4 | `knapsack_01` | REAL: IFRC/ICRC catalog | 15 items, 1,000 kg pickup truck | 14,690 people, 945 kg |
   | 4 | `tsp_branch_and_bound` | REAL: OSM + DENUE | Toluca fire station and 13 public hospitals, distances by street | 32,587.19 m |
   | 5 | `voronoi_locate` | REAL: DENUE | The 70 real stations; emergency at the Plaza de los Mártires | station 8631634, 701.6 m away |
   | 5 | `optimal_bst` | REAL: DENUE | 352 neighborhoods of Toluca and Metepec | 5.03 expected comparisons (balanced: 7.85) |

   **Demo points**, from citable coordinates and not chosen by hand (`scripts/demo_points.py`;
   ctest checks that the JSON's parameters follow the rule with `demo.points_rule`):

   - **Downtown Toluca:** centroid of the Plaza de los Mártires (OSM relation 4851677), 19.292534,
     −99.6564747. The flow's source is its nearest node, 5815900671 (Lerdo de Tejada and Primo de
     Verdad, 62 m away). Voronoi uses the same coordinate.
   - **Exit toward the México–Toluca highway:** the easternmost point, within the demo area, of
     Paseo Tollocan with `ref` MEX 15 (way 96160125), 19.2874515, −99.5944524. Its nearest node
     (1114328474) is on the carriageway entering Toluca and **is not reachable** from the source in the
     directed graph; the sink is the nearest reachable one, 680438355, also on Paseo Tollocan, 38.3 m away.
   - **Minimum cut:** these are the two streets leaving the source (Lerdo de Tejada, 3,420 veh/h, and Primo
     de Verdad, 855 veh/h). The bottleneck is at the origin, not on Paseo Tollocan.

   **DAG:** DSLIB declares no license, so it is not versioned (`data/README.md`). With
   `python -I scripts/data/dslib_dag.py all` the demo uses the real project C2025-27; without downloading it, as
   in CI and in a fresh clone, it uses `data/fixtures/dag.csv` and marks it SYNTHETIC.

   The professor's data (`data/sample`) is still in the unit tests and in the invalid robustness
   cases; no longer in the algorithms part of the demo.
2. **Robustness:** invalid cases with their message and exit code.

   | Case | Code |
   |---|---:|
   | nonexistent node | 2 |
   | missing parameter | 2 |
   | DAG with a cycle | 5 |
   | nonexistent file | 3 |
   | CSV without the required columns | 3 |
   | unknown algorithm | 2 |
   | `source = sink` in maximum flow | 2 |
   | TSP outside 10 to 15 nodes | 2 |
   | low memory cap (`--max-memory-mb 64`) | 7 |

   The invalid files are generated in a temporary folder and deleted at the end.
3. **The outputs:** the run's JSON files and `benchmarks.csv` are left in `output/demo/`.

The script has no data of its own: the data and parameters are changed only in
`scripts/demo_scenarios.json`. The 8 scenarios take less than 0.1 s each. The
`demo.integration_check` test in `ctest` runs `--check` against the freshly built
binary in the Linux (GCC and Clang), Windows (MSVC) and sanitizer jobs. With
sanitizers, the memory case is left as OMITIDO (skipped) because the cap is
disabled there by design.

## Repository map

```
.
├── CMakeLists.txt, CMakePresets.json, cmake/   build (urban_core, urban_modules, urban_cli, urban_os)
├── include/urban/core/        core API: csv, json_writer, timer, result, errors,
│                              records, loaders, registry, text, platform
├── include/urban/modules/     API of each module: routing, infrastructure, logistics, sectorization
├── src/core/                  core implementation
├── src/modules/<module>/      one .cpp per algorithm + module registration + its own CMakeLists
├── src/cli/                   main, interactive menu, argument parsing, runner
├── tests/core/, tests/cli/    core and CLI tests (GoogleTest)
├── tests/modules/             tests per algorithm (see its README)
├── data/sample/               the professor's data (original, unmodified)
├── data/fixtures/             SYNTHETIC data for tests only
├── data/raw/, data/large/     downloads and large datasets (ignored by git)
├── scripts/                   data inspection, formatting, QA benchmarks
├── docs/                      architecture, data contracts, findings, EPS diagrams
└── .github/                   CI, PR template, CODEOWNERS
```

Documentation (in Spanish):

- [`docs/architecture.md`](docs/architecture.md): layers, registry, decisions and how it scales to OSM.
- [`docs/data-contracts.md`](docs/data-contracts.md): schema of each input file and of the outputs.
- [`docs/data-findings.md`](docs/data-findings.md): inspection of the professor's data.
- [`docs/eps.md`](docs/eps.md): Input–Process–Output (EPS) diagrams, general and per algorithm.
- [`docs/reporte-tecnico.md`](docs/reporte-tecnico.md): the project's technical report (living draft): architecture, asymptotic analysis, execution, quality and stress tests.
- [`CONTRIBUTING.md`](CONTRIBUTING.md): branches, commits, PRs, how to register an algorithm and its tests.

## Data and sources

| Directory | Contents | Source | Versioned |
|---|---|---|---|
| `data/sample/` | `nodos.csv` (15 nodes), `calles.csv` (22 streets) | course professor | yes (unmodified); unit tests |
| `data/sample/traffic_logs.txt` | Module 1 traffic log | course professor | **no** (discarded module) |
| `data/osm/toluca_metepec_demo/` | road network: 9,543 nodes, 12,713 streets, 20,072 capacity arcs | © OpenStreetMap (ODbL), `scripts/data/osm_ingest.py`; HCM/MATSim capacities | yes |
| `data/denue/toluca_metepec/` | 70 emergency stations | INEGI DENUE, `scripts/data/denue_ingest.py` | yes |
| `data/tsp/hospitales_publicos_toluca/` | 14 × 14 matrix by street (Toluca fire station + 13 public hospitals) | OSM + DENUE, `scripts/data/tsp_matrix.py` (distances from `urban_os run dijkstra`) | yes |
| `data/colonias/` | 352 neighborhoods (demo) and 937 (Toluca and Metepec) with frequency | INEGI DENUE, `scripts/data/colonias.py` | yes |
| `data/suministros/` | 15 items with weight and people covered | IFRC/ICRC catalog, `scripts/data/suministros.py` | yes |
| `data/large/dslib/` | construction projects C2025-27 and C2019-22 as DAGs | DSLIB (Batselier and Vanhoucke 2015), `scripts/data/dslib_dag.py` | **no** (DSLIB declares no license) |
| `data/large/toluca_metepec_estres/` | stress road network (75,105 nodes) | OSM, `scripts/data/osm_ingest.py` | no (size) |
| `data/fixtures/` | supplies, TSP matrix, stations, neighborhoods, capacities, DAG | **synthetic**, made by the team | yes; **they are not evidence** |
| `data/demo/` | demo stations derived from `nodos.csv` (nodes 7, 9, 14) | `scripts/data/make_demo_stations.py` (Data & QA) | yes |
| `data/raw/` | raw downloads | OpenStreetMap (ODbL), INEGI DENUE, DSLIB | no |

Supplies have no raw download: `scripts/data/suministros.json` stores, for each
IFRC/ICRC catalog sheet, the URL, the weight, the people and the verbatim quote, and
`scripts/data/suministros.py` generates `data/suministros/`. Sources, licenses and
methods for each dataset: [`data/README.md`](data/README.md) and the `SOURCE.md` in
each folder.

## Measured results

The results with real data (OSM road network in two sizes, DSLIB, DENUE, TSP matrix
and IFRC/ICRC catalog) are in
[section 9.3 of the technical report](docs/reporte-tecnico.md#93-datos-reales) and in
[`docs/stress-tests.md`](docs/stress-tests.md#campaña-con-datos-reales), with their
hardware, compiler and command. The measurements with **synthetic** data (section 9.2)
only show the scaling: they are not evidence about the city.

## Limits

What it does **not** do, or is not verified, **today**:

- `calles.csv` has no capacities and is not a DAG. The method and the model are
  already decided (capacities from OSM with HCM values; DAG of public works
  dependencies), but the real data does not exist yet: today there are only
  synthetic fixtures.
- `Es_Un_Sentido` (one-way, confirmed with the professor): `True` = only from Origin
  to Destination, `False` = two-way. The WGS84 datum of the coordinates is still an
  assumption.
- `voronoi_locate` uses a local equirectangular projection in meters. Distances are
  approximate at city scale.
- `timing` measures the full call to the algorithm (building structures + algorithm +
  output). Ingestion is reported separately in `load_ms`.
- `estimated_bytes` is estimated by each module; it is not a measurement of the
  process's real memory use.
- All input records are kept in memory (O(n + m)): fine for a city, not for a country.
- The memory cap does not exist on macOS (the kernel does not enforce `RLIMIT_AS`) or in
  builds with sanitizers. There, a run that exhausts the whole system's memory may end
  without a message. On Linux the cap limits the virtual address space, which is
  somewhat larger than the memory actually used.
- Build and tests: in CI with GCC and Clang (Linux) and MSVC (Windows), plus
  ASan/UBSan; locally with GCC 16.1 (MinGW-w64 UCRT64) on Windows.

## Team and roles

| Member | Role | Responsibility |
|---|---|---|
| René Cano | Integration Architect | repository, PR review and merging, integration, architecture and EPS diagrams, CI |
| Vanessa Hermosillo | Lead Algorithm Engineer, Core 1 | Module 2 (Emergency routing) and Module 3 (Infrastructure and evacuation); graph structure |
| Yael | Lead Algorithm Engineer, Core 2 | Module 4 (Operational logistics) and Module 5 (Sectorization) |
| Alberto Guillen | Data & QA Engineer | OSM/DENUE datasets, test cases, stress tests and technical report |

Owner of each algorithm: header comment of its file in `src/modules/` and table in
[`docs/architecture.md`](docs/architecture.md#responsables-por-algoritmo).

## Pending items for the team

Living checklist of the project. **Each PR ticks its box when completed:** the PR
that finishes an item changes `- [ ]` to `- [x]` in this README, within the same PR,
and the Integration Architect verifies it when merging. Format of each item:
task — owner · branch. "No branch" indicates work outside the repository (GitHub
configuration, agreements with the team or the professor). "Branch to be defined"
indicates repository work that has no assigned branch yet. Branch names follow the
convention in [`CONTRIBUTING.md`](CONTRIBUTING.md#ramas): `feature/<algorithm>`,
`feature/graph` for the shared structure and `data/<topic>` for data and QA.

### Deliverables

**Intermediate delivery (week 3)**

- [ ] Reviewed EPS diagrams — René Cano · branch to be defined
- [x] At least 2 working modules (Modules 2 and 3) — Vanessa Hermosillo and Yael · their algorithms' branches
- [x] Dynamic reading of datasets without hardcoding — whole team · all branches
- [x] Semantic commits from all roles — whole team · all branches

**Final delivery (week 5)**

- [x] The 4 modules integrated into the CLI — René Cano · each algorithm's branch
- [x] Stress tests with massive datasets — Alberto Guillen · `data/stress-tests`
- [x] Technical report in Markdown/Marp — René Cano and Alberto Guillen · `docs/reporte-final`
- [ ] Individual Big O defense — each member · no branch

### Integration — René Cano

- [x] Base structure, CMake, CLI, data contracts and CI — René Cano · `chore/project-setup`
- [x] Protection of main with required checks (public repo `renecano/T3repository`) — René Cano · `chore/migrate-repo`
- [x] Validate the rationale for the modules with the team — René Cano · no branch
- [x] Confirm the meaning of `Es_Un_Sentido` with the professor — René Cano · no branch
- [x] Final integration of the 8 algorithms — René Cano · `fix/demo-datos-reales`
- [x] Technical report (with Data & QA) — René Cano and Alberto Guillen · `docs/reporte-final`

### Core 1 — Vanessa Hermosillo

- [x] Graph structure (merged before the M2 and M3 algorithms) — Vanessa Hermosillo · `feature/graph`
- [x] Own min-heap + Dijkstra (the min-heap goes in the same branch) — Vanessa Hermosillo · `feature/dijkstra`
- [x] Critical path in a DAG with cycle detection — Vanessa Hermosillo · `feature/dag_shortest_path`
- [x] Union-Find + Kruskal — Vanessa Hermosillo · `feature/kruskal`
- [x] Edmonds-Karp — Vanessa Hermosillo · `feature/max_flow_edmonds_karp`

### Core 2 — Yael

- [x] 0/1 knapsack with solution reconstruction — Yael · `feature/knapsack_01`
- [x] TSP with branch and bound and a count of pruned branches — Yael · `feature/tsp_branch_and_bound`
- [x] Voronoi with projection to meters — Yael · `feature/voronoi_locate`
- [x] Gilbert and Moore's optimal BST and comparison against a balanced BST — Yael · `feature/optimal_bst`

### Data & QA — Alberto Guillen

- [x] Script that generates `data/demo/estaciones.csv` from `nodos.csv` — Alberto Guillen · `data/demo-stations`
- [x] Synthetic generator from 10³ to 10⁶ validated against the contract (for the stress tests) — Alberto Guillen · `data/datasets`
- [x] Per-lane capacity table with an HCM citation — Alberto Guillen · `data/hcm-capacities`
- [x] Download and conversion of OSM to the streets contract — Alberto Guillen · `data/osm-ingest`
- [x] Download and conversion of the DENUE to the stations contract — Alberto Guillen · `data/denue-ingest`
- [x] Sourced datasets for public works, supplies, TSP matrix and neighborhoods with frequency — Alberto Guillen · `data/datasets`
- [x] Cross-checks of `dijkstra` against Bellman-Ford (200 random graphs) — Alberto Guillen · `data/qa-tests`
- [x] Stress tests with time captures — Alberto Guillen · `data/stress-tests`

## License and attribution

Code under the [MIT](LICENSE) license © 2026 Equipo T3 – TC2038.

- Sample data (`data/sample/`): provided by the professor of the TC2038 course for the
  challenge; redistributed unmodified for academic purposes only.
- OpenStreetMap: © OpenStreetMap contributors, ODbL 1.0 license. The CSV files in
  `data/osm/` (versioned) and those in `data/raw/`/`data/large/` are databases derived
  from OpenStreetMap and are distributed under the **ODbL 1.0**, not under the code's
  MIT license. The test extract `tests/modules/qa/fixtures/osm_centro_toluca/` is also
  ODbL.
- INEGI DENUE: Source: INEGI, Directorio Estadístico Nacional de Unidades Económicas
  (DENUE, Mexico's national directory of economic units) 11_2026, under INEGI's Terms
  of Free Use of Information. `data/denue/` and the extract
  `tests/modules/qa/fixtures/denue_extracto/` are transformations by the team, not
  INEGI products.
- [GoogleTest](https://github.com/google/googletest) (BSD-3-Clause): for tests only; it
  is downloaded at build time and not distributed with the engine.
