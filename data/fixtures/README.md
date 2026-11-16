# data/fixtures — datos SINTÉTICOS para pruebas

> ⚠️ **Todo en esta carpeta es inventado.** Sirve para que las pruebas unitarias y
> de humo ejerciten los cargadores y los algoritmos. **No es evidencia de
> resultados** y no representa la ciudad real. El marcador `SYNTHETIC.md` hace
> que el CLI etiquete cualquier corrida que use estos archivos.

| Archivo | Módulo / algoritmo | Contenido | Cómo se generó |
|---|---|---|---|
| `suministros.csv` | M4 · `knapsack_01` | 8 artículos con peso (kg, entero) y valor | A mano |
| `matriz_tsp.csv` | M4 · `tsp_branch_and_bound` | Matriz simétrica 10×10 (`P01`…`P10`) | Distancia euclidiana redondeada entre 10 puntos planos inventados |
| `estaciones.csv` | M5 · `voronoi_locate` | 5 estaciones con coordenadas cerca de Toluca | A mano |
| `colonias.csv` | M5 · `optimal_bst` | 8 colonias (`Colonia Sintética A`…`H`) con frecuencias | A mano |
| `capacidades.csv` | M3 · `max_flow_edmonds_karp` | 37 arcos sobre la topología de `data/sample/calles.csv` | Capacidad base 1800 (doble sentido) o 1200 (un sentido) + 150·(fila mód 4) veh/h; doble sentido → dos arcos. **No** sigue el método OSM/HCM del contrato |
| `dag.csv` | M2 · `dag_shortest_path` | DAG genérico de 7 vértices y 10 arcos (no proviene de una tabla de obras) | A mano |

`capacidades.csv` y `dag.csv` no estaban en el alcance original de los fixtures
(M4 y M5). Se agregaron porque los datos del profesor no traen capacidades ni un
DAG (ver `docs/data-findings.md`), y sin ellos esos algoritmos no tendrían
ninguna entrada para pruebas. Por decisión del equipo se **conservan** como
fixtures de prueba aunque lleguen los datos reales. Esos datos van en otros
directorios (`data/large/`, `data/demo/`) y nunca sustituyen a estos archivos.

Los esquemas están en [`docs/data-contracts.md`](../../docs/data-contracts.md).
Para validarlos:

```sh
urban_os validate --input data/fixtures --file nodes=data/sample/nodos.csv
```
