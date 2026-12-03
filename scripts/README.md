# scripts/

Herramientas auxiliares. Ninguna forma parte del motor: `urban_os` no depende de
Python. Solo usan la biblioteca estándar de Python 3.

| Script | Para qué |
|---|---|
| `inspect_data.py` | Inspección reproducible (solo lectura) de los datos del profesor. Genera los números de `docs/data-findings.md`. `python -I scripts/inspect_data.py` |
| `format.py` | Aplica (`python scripts/format.py`) o verifica (`--check`, lo que corre el CI) clang-format **18.1.8** sobre `include/`, `src/` y `tests/`. |
| `demo.py` | Demo de integración: corre `urban_os` con los escenarios de `demo_scenarios.json` (algoritmos + casos inválidos). `--check` es la prueba `demo.integration_check` de `ctest`. Ver la sección *Demo* del README. |
| `demo_points.py` | Puntos de la demo con datos reales: de coordenadas citables (Plaza de los Mártires, salida de Paseo Tollocan MEX 15) a nodos de la red de OSM, y el hospital público más cercano a los bomberos. `--check` es la prueba `demo.points_rule` de `ctest`. |
| `demo_capturas.py` | Capturas de la sección 8.7 del reporte: corre la demo y convierte su salida en imágenes (`docs/img/demo_*.png`) con el `render_capture` de `bench.py`; `--ci-run <id>` agrega las líneas de la demo de cada job del CI. Requiere matplotlib. |
| `data/osm_ingest.py` | Red vial de OpenStreetMap: descarga de Overpass un rectángulo (`osm_areas.json` o `--bbox`), construye el grafo de intersecciones y escribe `nodos.csv`, `calles.csv`, `capacidades.csv` (tabla `osm_capacity_table.json`) y `SOURCE.md`; termina con `urban_os validate`. Ver `data/README.md`. |
| `data/denue_ingest.py` | Estaciones de emergencia del DENUE de INEGI: lee los zip de la descarga masiva (Latin-1) por streaming, elige hospitales, ambulancias y bomberos de Toluca y Metepec (`denue_stations.json`) y escribe `estaciones.csv` en UTF-8 con su `SOURCE.md`; termina con `urban_os validate`. Ver `data/README.md`. |
| `data/tsp_matrix.py` | Matriz del TSP real: puntos del DENUE (`tsp_points.json`) ajustados a la componente fuertemente conexa de la red de OSM y cada distancia con `urban_os run dijkstra` (el motor en C++; el script no tiene un Dijkstra propio). Necesita el motor compilado o `--urban-os <ruta>`. Ver `data/README.md`. |
| `data/colonias.py` | Colonias de Toluca y Metepec del DENUE (`NOMB_ASENT`) con frecuencia = establecimientos (proxy de demanda): normaliza, excluye relleno, fusiona acentos dentro del municipio y ordena por bytes UTF-8 (`colonias.json`). Ver `data/README.md`. |
| `data/dslib_dag.py` | Proyectos reales de DSLIB (Batselier y Vanhoucke 2015) → `dag.csv`: descarga por rangos HTTP solo los Excel de `dslib_projects.json` y convierte FS/SS/FF/SF y desfases al modelo de eventos. No se versiona (DSLIB sin licencia). Ver `data/README.md`. |
| `data/suministros.py` | Suministros reales del catálogo de emergencia de IFRC/ICRC: lee `suministros.json` (por ficha: URL, peso, personas y cita literal) y escribe `suministros.csv` con peso redondeado hacia arriba y valor = personas cubiertas; `--check` compara con lo versionado y `--verify-online` vuelve a bajar cada ficha. Ver `data/README.md`. |
| `data/xlsx_reader.py` | Lector mínimo de `.xlsx` con la biblioteca estándar (lo usa `dslib_dag.py`). |
| `bench.py` | Pruebas de estrés (Data & QA): compila en Release, genera datos sintéticos, mide cada algoritmo y grafica. Con `--real`, campaña aparte con los datasets reales (OSM, DENUE, DSLIB, IFRC/ICRC), 10 repeticiones + 2 de calentamiento, capturas y tablas generadas en `docs/stress-tests.md` y la sección 9.3 del reporte. Resultados en `docs/stress-tests.md`. **Única excepción a la biblioteca estándar:** usa matplotlib solo para las gráficas. `--no-plots` (lo que corre la prueba `qa.bench.smoke`) no lo necesita. |

## Benchmarks (Data & QA)

`bench.py` corre la campaña completa: `.venv/bin/python scripts/bench.py` (ver `docs/stress-tests.md`). matplotlib se usa solo para las gráficas (`--no-plots` no lo requiere) y se instala desde `requirements-qa.txt`, que es solo para QA: `urban_os` y los demás scripts no lo necesitan.

Este es el lugar para los scripts de benchmark. Convenciones:

- Compilar y medir **solo en Release** (`cmake --preset release`). El JSON trae
  `environment.build_type`; una corrida Debug no es evidencia.
- Invocar el CLI no interactivo, por ejemplo:
  `urban_os run <algoritmo> --input <dir> --param ... --repeat 10 --warmup 2 --out output/<campaña>`.
- Leer los resultados de `output/<campaña>/benchmarks.csv` (columnas en
  `docs/data-contracts.md`, sección *Salidas*) en lugar de analizar la consola.
- Descartar filas con `synthetic=true` en cualquier tabla o gráfica de resultados.
- Registrar la máquina (CPU, RAM, sistema operativo) y el commit medido junto
  con cada campaña.
- Generar datasets grandes o muestras recortadas con scripts **deterministas**
  (semilla fija y documentada) que escriban en `data/large/`.

Nota: ningún archivo del profesor pesa más de 5 MB (`traffic_logs.txt` pesa
0.95 MiB y además no se usa), así que no hizo falta un script de muestreo
recortado. Ver `docs/data-findings.md`.
