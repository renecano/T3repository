# data/ — fuentes, esquemas y limpieza

Índice de Data & QA (Alberto Guillen). La **fuente de verdad** del formato de cada
archivo es [`docs/data-contracts.md`](../docs/data-contracts.md); aquí se resume
de dónde sale cada dataset, cómo se reproduce y qué limpieza se le aplicó.

## Directorios

| Directorio | Contenido | ¿Evidencia? | ¿Versionado? |
|---|---|---|---|
| `sample/` | datos del profesor (`nodos.csv`, `calles.csv`), **sin modificar** | sí | sí |
| `fixtures/` | casos pequeños hechos a mano para pruebas | **no** (`SYNTHETIC.md`) | sí |
| `demo/` | estaciones de demo derivadas de `sample/nodos.csv` | sí (derivado) | sí — *rama `data/demo-stations`* |
| `raw/` | descargas crudas (OSM, DENUE) | — | no |
| `large/` | datasets convertidos grandes y sintéticos de estrés | según su `SOURCE.md` / `SYNTHETIC.md` | no |

Regla: ningún archivo se edita a mano. Todo dataset sale de un script de
`scripts/data/` y **todo script termina corriendo `urban_os validate`** sobre su
salida; si el contrato falla, el script termina con error.

## Esquemas (resumen)

| Archivo | Columnas | Usado por |
|---|---|---|
| `nodos.csv` | `ID`, `Latitud`, `Longitud`, `Nombre` | todos los de grafo |
| `calles.csv` | `Origen_ID`, `Destino_ID`, `Distancia_Metros`, `Es_Un_Sentido` | `dijkstra`, `kruskal` |
| `capacidades.csv` | `Origen_ID`, `Destino_ID`, `Capacidad` (veh/h, arco dirigido) | `max_flow_edmonds_karp` |
| `dag.csv` | `Origen_ID`, `Destino_ID`, `Peso` (días) | `dag_shortest_path` |
| `suministros.csv` | `ID`, `Nombre`, `Peso_Kg` (entero), `Valor` | `knapsack_01` |
| `matriz_tsp.csv` | `ID`, `P01`…`Pn` (matriz n×n, diagonal 0) | `tsp_branch_and_bound` |
| `estaciones.csv` | `ID`, `Nombre`, `Tipo`, `Latitud`, `Longitud` | `voronoi_locate` |
| `colonias.csv` | `Colonia`, `Frecuencia` | `optimal_bst` |

Validaciones (rangos, unicidad, referencias, lazos, distancias > 0, UTF-8):
ver el contrato de cada archivo en `docs/data-contracts.md`.

## Fuentes

### Sintéticos de estrés — `scripts/data/generate_synthetic.py`

Para medir tiempos a escala (10³ a 10⁶) cuando no hay datos reales de ese
tamaño. Determinista: misma semilla → mismos bytes.

```sh
python3 -I scripts/data/generate_synthetic.py --n 10000              # todos los archivos
python3 -I scripts/data/generate_synthetic.py --n 1000000 --kinds nodes,streets --seed 7
# salida: data/large/synthetic_n<n>_s<seed>/ + SYNTHETIC.md (comando, semilla, filas)
```

| Opción | Uso |
|---|---|
| `--n` | tamaño base (nodos, artículos, estaciones, colonias, vértices del DAG) |
| `--seed` | semilla (42 por defecto); cada archivo usa su propio generador `"<seed>:<archivo>"` |
| `--kinds` | subconjunto: `nodes,streets,capacities,dag,supplies,tsp_matrix,stations,colonies` |
| `--tsp-size` | puntos de la matriz TSP (12 por defecto; el reto pide 10–15) |
| `--urban-os` / `URBAN_OS` | ejecutable para validar (si no, busca en `build/*/bin/` y en el `PATH`) |
| `--no-validate` | omite la validación (no recomendado) |

El modelo de cada archivo (retícula de calles, DAG por ventana, rangos de pesos y
valores) está documentado en la cabecera del script. **Limpieza:** no aplica,
porque los datos se generan dentro del contrato; `urban_os validate` lo
comprueba. La prueba `qa.data.synthetic_passes_contract` de `ctest` genera
n = 1000 y lo valida en cada PR.

Medido en una MacBook (Apple Silicon, Python 3.15), n = 10⁶: 16 s para generar
~10.4 M filas (319 MB en disco), con un pico de ~160 MB de memoria en Python;
`urban_os validate` las acepta todas.

> Las corridas sobre estos datos salen con `synthetic=true` en
> `output/benchmarks.csv`. Sirven para medir **cómo escala** cada algoritmo, no
> para concluir nada sobre la ciudad.

### Profesor — `sample/`

Ver [`docs/data-findings.md`](../docs/data-findings.md) (hashes, CRLF, hallazgo 1↔7).
No se limpia ni se modifica.

### OpenStreetMap, INEGI DENUE, capacidades HCM

Pendientes en sus ramas (`data/osm-ingest`, `data/denue-ingest`,
`data/hcm-capacities`). Instrucciones de descarga y licencias:
[`raw/README.md`](raw/README.md).
