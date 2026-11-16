# tests/modules — pruebas por algoritmo

Esta carpeta está vacía a propósito: cada ingeniero agrega aquí las pruebas de
**su** algoritmo, en la carpeta de **su** módulo. No hace falta tocar ningún
CMakeLists compartido: `tests/CMakeLists.txt` agrega en automático toda
subcarpeta que tenga su propio `CMakeLists.txt`.

## Pasos

1. Crea la carpeta del módulo si no existe: `routing`, `infrastructure`, `logistics` o `sectorization`.
2. Crea `tests/modules/<modulo>/CMakeLists.txt` (una sola vez por módulo):

   ```cmake
   # Un ejecutable por módulo; agrega aquí los archivos de prueba nuevos.
   urban_add_test(urban_routing_tests
       dijkstra_test.cpp
   )
   ```

   `urban_add_test` enlaza el núcleo, los módulos y GoogleTest, y define
   `URBAN_SOURCE_DIR` para leer `data/`.
3. Escribe `tests/modules/<modulo>/<algoritmo>_test.cpp`. Usa el nombre del
   algoritmo como prefijo de la suite (`TEST(Dijkstra, ...)`) para que los
   nombres en `ctest` no choquen entre módulos.

## Plantilla

```cpp
#include <gtest/gtest.h>

#include "support/test_support.hpp"      // sample_dir(), fixtures_dir(), TempDir
#include "urban/core/loaders.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/routing.hpp"

namespace {

using namespace urban::core;

// Datos mínimos en memoria: el caso se ve completo dentro de la prueba.
Dataset tiny_graph() {
    Dataset data;
    data.set_nodes({{1, 19.0, -99.0, "A", 0}, {2, 19.0, -99.1, "B", 0}, {3, 19.1, -99.0, "C", 0}});
    data.set_streets({{1, 2, 100.0, false, 0}, {2, 3, 50.0, true, 0}, {1, 3, 400.0, false, 0}});
    return data;
}

TEST(Dijkstra, PrefersShorterTwoHopPath) {
    const Dataset data = tiny_graph();
    ParamMap params;
    params.set("origin", "1");
    params.set("destination", "3");
    auto output = urban::modules::routing::run_dijkstra(RunContext{data, params});
    ASSERT_TRUE(output) << format_error(output.error());
    EXPECT_DOUBLE_EQ(output->solution.find("distance_m")->as_real(), 150.0);
}

// Con los datos del profesor (archivos reales, mismo camino que el CLI):
TEST(Dijkstra, RunsOnProfessorSample) {
    auto data = load_dataset({urban::test::sample_dir(), {}}, {InputKind::Nodes, InputKind::Streets});
    ASSERT_TRUE(data);
    ParamMap params;
    params.set("origin", "1");
    params.set("destination", "5");
    auto output = urban::modules::routing::run_dijkstra(RunContext{*data, params});
    ASSERT_TRUE(output);
}

}  // namespace
```

## Qué debe cubrir cada algoritmo

- Casos normales con resultado conocido, calculado a mano o con otra fuente.
- Casos borde: entrada mínima, destino inalcanzable, empates, grafo desconectado...
- Errores: parámetros fuera de rango (p. ej. `capacity <= 0`, TSP con n fuera de
  10–15) que deben regresar `ErrorCode::InvalidArgument` o `AlgorithmError`, no
  colapsar.
- Que `AlgorithmOutput` traiga `input_size`, `estimated_bytes`, `solution`,
  `summary` y las métricas obligatorias (p. ej. `pruned_branches` en TSP).

Los datos de `data/fixtures/` son **sintéticos**: sirven para pruebas, nunca
como evidencia de resultados.

Al implementar un stub, la prueba de humo `cli.run.<algoritmo>` de ctest pasa de
*Skipped* a *Passed* sola: no hay que editarla.
