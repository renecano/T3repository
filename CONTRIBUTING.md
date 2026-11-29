# Cómo contribuir

Guía de trabajo del equipo T3. Objetivo: que cada algoritmo se integre sin
conflictos, con pruebas, con evidencia medida y defendible por quien lo escribió.

## Reglas del proyecto

1. **Cada quien implementa y defiende su algoritmo.** Las estructuras que pide el
   reto (min-heap, lista de adyacencia, Union-Find, tablas de DP...) se
   programan; no se toman de la STL ni de bibliotecas.
2. **Sin datos hardcodeados.** Grafos, arreglos y coordenadas se leen de archivos
   (`data/`) o llegan como parámetros (`--param`). Las pruebas pueden armar datos
   pequeños en memoria con los setters de `Dataset`.
3. **Sin bibliotecas de terceros en el motor.** La única dependencia externa es
   GoogleTest, solo en pruebas.
4. **C++17, sin advertencias** con `-Wall -Wextra -Wpedantic` y `/W4` (el CI
   compila con `-Werror` y `/WX`).
5. **Identificadores en inglés; comentarios y documentación en español.**
6. **Errores esperables se regresan, no se lanzan:** `core::make_error(ErrorCode::InvalidArgument, "...")`.
   El CLI nunca debe colapsar.
7. Los datos de `data/fixtures/` son **sintéticos**: nunca son evidencia.

## Responsables

| Área | Responsable |
|---|---|
| Núcleo, CLI, CI, revisión e integración | René Cano (Integration Architect) |
| Módulos 2 y 3, estructura de grafo (Core 1) | Vanessa Hermosillo |
| Módulos 4 y 5 (Core 2) | Yael |
| Datos, casos de prueba, estrés y reporte técnico | Alberto Guillen (Data & QA) |

Detalle por algoritmo: [`docs/architecture.md`](docs/architecture.md#responsables-por-algoritmo).

## Ramas

| Prefijo | Uso | Ejemplo |
|---|---|---|
| `feature/<algoritmo>` | un algoritmo, nombre igual al registrado; sus estructuras propias van en la misma rama (p. ej. el min-heap en `feature/dijkstra`) | `feature/dijkstra`, `feature/max_flow_edmonds_karp` |
| `feature/<estructura>` | **excepción:** estructura compartida por varios algoritmos | `feature/graph` |
| `data/<tema>` | **excepción:** datos y QA (scripts de descarga y conversión, datasets, pruebas de estrés) | `data/osm-ingest` |
| `fix/<tema>` | corrección | `fix/csv-bom` |
| `docs/<tema>` | solo documentación | `docs/eps-kruskal` |
| `chore/<tema>` | mantenimiento, build, configuración | `chore/project-setup` |
| `ci/<tema>` | cambios al CI | `ci/cache-gtest` |

Siempre se parte de `main` actualizado. `main` está protegida: nadie hace push
directo.

Excepciones a `feature/<algoritmo>`:

- **Estructuras compartidas — `feature/<estructura>`.** Por ahora solo existe
  `feature/graph` (estructura de grafo, Vanessa Hermosillo, Core 1). **Se fusiona
  antes que los algoritmos de M2 y M3** (`dijkstra`, `dag_shortest_path`,
  `kruskal`, `max_flow_edmonds_karp`). Esas ramas se actualizan con `main` en
  cuanto `feature/graph` se fusione, y sus PRs no se aprueban antes. Para agregar
  otra estructura compartida hay que acordarlo antes con el Integration Architect.
- **Datos y QA — `data/<tema>`.** Ramas de Alberto Guillen (Data & QA):
  `data/demo-stations`, `data/hcm-capacities`, `data/osm-ingest`,
  `data/denue-ingest`, `data/datasets` y `data/stress-tests`. Siguen el mismo
  flujo de PR y los mismos commits semánticos: `feat(data): ...`,
  `test(data): ...`, `docs(data): ...`.

## Commits semánticos

Formato: `<tipo>(<alcance opcional>): <resumen en imperativo>`

| Tipo | Cuándo |
|---|---|
| `feat` | funcionalidad nueva (un algoritmo, una opción del CLI) |
| `fix` | corrección de un error |
| `test` | pruebas nuevas o corregidas |
| `docs` | documentación |
| `chore` | mantenimiento sin cambio funcional |
| `ci` | flujo de integración continua |
| `perf` | mejora de desempeño medida (incluye la evidencia) |
| `refactor` | reestructura sin cambiar comportamiento |

Ejemplos:

```
feat(routing): implementa dijkstra con min-heap propio
test(routing): agrega casos de ruta inalcanzable para dijkstra
perf(logistics): reduce memoria de knapsack_01 de O(nW) a O(W) para el valor
```

## Flujo de un PR

1. Rama `feature/<algoritmo>` desde `main`.
2. Implementa, prueba y mide localmente (ver *Antes de abrir el PR*).
3. Abre el PR hacia `main` llenando **toda** la plantilla: complejidad con
   justificación, cómo se probó y evidencia de tiempos en Release.
4. El CI debe quedar en verde en los 5 jobs: `build-test (linux-gcc)`,
   `build-test (linux-clang)`, `build-test (windows-msvc)`, `sanitizers (asan-ubsan)`
   y `format (clang-format)`.
5. **Solo el Integration Architect (René Cano, `@renecano`, dueño en
   `CODEOWNERS`) aprueba y fusiona.** Si pide cambios, se corrigen en la misma rama.
6. Tras fusionar, se borra la rama.

## Cómo registrar un algoritmo

Ejemplo: implementar `dijkstra` (Módulo 2, carpeta `routing`). El stub ya está
registrado; para un algoritmo **nuevo** los pasos son los mismos.

1. **Implementación** en `src/modules/routing/dijkstra.cpp`. Reemplaza el cuerpo
   del stub y conserva el comentario de complejidad, ya actualizado:

   ```cpp
   core::Expected<core::AlgorithmOutput> run_dijkstra(const core::RunContext& ctx) {
       const auto& nodes = ctx.data.nodes();      // registros ya validados
       const auto& streets = ctx.data.streets();
       const core::NodeId origin = ctx.params.integer("origin");
       // ... construir estructuras propias y resolver ...
       core::AlgorithmOutput out;
       out.input_size = {nodes.size(), streets.size()};
       out.estimated_bytes = /* adyacencia + distancias + heap */;
       out.solution = core::json::object({{"distance_m", distance}, {"path", path_json}});
       out.metrics = {{"relaxations", relaxations}};
       out.summary = {"Distancia: ... m", "Ruta: 1 -> 3 -> 4 -> 5"};
       return out;
   }
   ```

2. **Declaración** en `include/urban/modules/routing.hpp` (ya existe para los stubs).
3. **Compilación:** agrega el `.cpp` a `src/modules/routing/CMakeLists.txt` (solo si es nuevo).
4. **Registro** en `src/modules/routing/routing_module.cpp`: un `AlgorithmInfo` con
   `name`, `module`, `description`, `time_complexity`, `space_complexity`,
   `inputs` (tipos de archivo que necesita) y `params` (con tipo, descripción,
   requerido o default, y `choices` si aplica).
5. **Nunca** se toca `main.cpp`, `src/cli/` ni el código de otro módulo. Si
   necesitas algo del núcleo (un tipo de entrada nuevo, por ejemplo), abre un PR
   aparte hacia el Integration Architect.

El menú interactivo, `urban_os list`, la validación de parámetros, la carga de
datos, la medición y la exportación salen solos del registro.

## Cómo agregar sus pruebas

Ver [`tests/modules/README.md`](tests/modules/README.md). En resumen:

1. `tests/modules/<modulo>/CMakeLists.txt` con `urban_add_test(urban_<modulo>_tests <archivos>)`.
2. `tests/modules/<modulo>/<algoritmo>_test.cpp` con suites `TEST(<Algoritmo>, ...)`.
3. Cubre casos normales con resultado conocido, casos borde y errores.

La prueba de humo `cli.run.<algoritmo>` de `ctest` pasa sola de *Skipped* a
*Passed* cuando el stub deja de responder "no implementado".

## Antes de abrir el PR

```sh
cmake --preset release && cmake --build --preset release   # sin advertencias
ctest --preset release                                      # todo en verde
python scripts/format.py --check                            # clang-format 18.1.8
./build/release/bin/urban_os run <algoritmo> --input <dir> --param ... --repeat 10 --warmup 2
```

En Linux, además: `cmake --preset asan && cmake --build --preset asan && ctest --preset asan`.

Para formatear: `python scripts/format.py` (requiere `pip install clang-format==18.1.8`,
la misma versión del CI; otra versión puede formatear distinto).
