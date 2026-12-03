# data/ — fuentes, esquemas y limpieza

Índice de Data & QA (Alberto Guillen). La **fuente de verdad** del formato de cada
archivo es [`docs/data-contracts.md`](../docs/data-contracts.md); aquí se resume
de dónde sale cada dataset, cómo se reproduce y qué limpieza se le aplicó.

## Directorios

| Directorio | Contenido | ¿Evidencia? | ¿Versionado? |
|---|---|---|---|
| `sample/` | datos del profesor (`nodos.csv`, `calles.csv`), **sin modificar** | sí | sí |
| `fixtures/` | casos pequeños hechos a mano para pruebas | **no** (`SYNTHETIC.md`) | sí |
| `demo/` | estaciones de demo derivadas de `sample/nodos.csv` | sí (derivado) | sí |
| `osm/` | red vial real de OpenStreetMap, tamaño de demo (ODbL) | sí (`SOURCE.md`) | sí |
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

### Estaciones de demo — `demo/estaciones.csv` · `scripts/data/make_demo_stations.py`

Estaciones del Módulo 5 para la demo y las pruebas pequeñas, derivadas de
`sample/nodos.csv` (que no se modifica). El script elige los nodos cuyo `Nombre`
contiene una palabra clave y les asigna `Tipo`: `bomberos` → `bomberos`,
`cruz roja` → `cruz_roja`, `hospital` → `hospital`, sin distinguir mayúsculas.
No hay ningún ID fijo en el código. Con los datos del profesor salen 7 (Hospital
General), 9 (Estación de Bomberos Sur) y 14 (Cruz Roja). `ID` es el ID del nodo y
las coordenadas se copian como texto, sin reformatear.

```sh
python3 -I scripts/data/make_demo_stations.py           # regenera y valida
python3 -I scripts/data/make_demo_stations.py --check   # lo que corre ctest
```

**Limpieza:** se descartan los 12 nodos que no son servicio de emergencia (el
script lo reporta). La prueba `qa.data.demo_stations_up_to_date` falla si el
archivo versionado deja de coincidir con lo que deriva el script, y
`qa.run.voronoi_locate_demo` corre `voronoi_locate` sobre estas estaciones;
mientras el algoritmo sea stub aparece como *Skipped*.

### OpenStreetMap — `scripts/data/osm_ingest.py`

Red vial real para autos (`nodos.csv`, `calles.csv`, `capacidades.csv`) de
Toluca y Metepec. **Licencia: © OpenStreetMap contributors, ODbL 1.0**
(<https://www.openstreetmap.org/copyright>): los CSV son una base de datos
derivada y se distribuyen bajo la misma ODbL, no bajo la licencia MIT del código.

```sh
python -I scripts/data/osm_ingest.py all --area toluca_metepec_demo     # descarga + grafo + validate
python -I scripts/data/osm_ingest.py all --area toluca_metepec_estres
python -I scripts/data/osm_ingest.py build --area toluca_metepec_estres # sin volver a descargar
python -I scripts/data/osm_ingest.py all --bbox S,O,N,E --name zona --out data/large/zona
```

Las áreas están en `scripts/data/osm_areas.json` (el rectángulo es un parámetro;
`--bbox` lo sustituye). La descarga cruda queda en `data/raw/osm/<área>/` con
`download.json` (consulta, rectángulo, fecha, `osm_base`, tamaño y SHA-256), y
cada dataset trae su `SOURCE.md` con la fuente, el comando y el conteo de cada
regla.

| Área | Rectángulo (S, O, N, E) | Nodos | Calles | Arcos de capacidad | Carpeta | ¿Versionado? |
|---|---|---:|---:|---:|---|---|
| `toluca_metepec_demo` | 19.245, −99.675, 19.305, −99.595 | 9 543 | 12 713 | 20 072 | `data/osm/toluca_metepec_demo/` (1.6 MB) | sí |
| `toluca_metepec_estres` | 19.0764, −99.7824, 19.4923, −99.5127 | 75 105 | 91 756 | 168 924 | `data/large/toluca_metepec_estres/` (12 MB) | no (se regenera) |

Instantáneas de OSM (`osm_base`): 2026-12-02T23:52:02Z (demo) y
2026-12-02T23:53:04Z (estrés); conteos tomados de sus `SOURCE.md`. El rectángulo
de estrés es la unión de los rectángulos envolventes de las relaciones OSM
5606541 (Toluca, `ref:INEGI` 15106) y 5606024 (Metepec, 15054), redondeada hacia
afuera: es un rectángulo, no el límite municipal, e incluye partes de municipios
vecinos.

**Reglas** (implementadas y probadas en el script):

| Regla | Detalle | Fuente |
|---|---|---|
| Vías | `highway` de la tabla de capacidades (`motorway` … `living_street` y sus `_link`) | `docs/data-contracts.md`, *capacities* |
| Vías descartadas | `area=yes`; `access`, `motor_vehicle` o `motorcar` = `no` o `private` | OSM Wiki [Tag:access=private](https://wiki.openstreetmap.org/wiki/Tag:access%3Dprivate) (oldid 2962768): “not to be used by the public. Access is only with permission on an individual basis”; [Key:access](https://wiki.openstreetmap.org/wiki/Key:access) (oldid 3121543) |
| Nodos del grafo | nodo OSM usado más de una vez (cruce) o extremo de una vía; los intermedios solo dan geometría | — |
| Distancia | suma de haversine a lo largo de la geometría del tramo (radio 6 371 008.8 m) | `scripts/data/common.py` |
| Sentido | `oneway=yes`/`true`/`1` → sentido de la vía; `-1` → inverso; `no`/`false`/`0` → ambos; sin etiqueta, un sentido implícito en `highway=motorway` y `junction=roundabout`; `reversible`, `alternating` y valores desconocidos → ambos (se cuentan) | OSM Wiki [Key:oneway](https://wiki.openstreetmap.org/wiki/Key:oneway) (oldid 3068909): “`junction=roundabout`, `highway=motorway` … imply `oneway=yes`” |
| Carriles | `lanes:forward`/`lanes:backward`; si no, `lanes` (completo en un sentido, `lanes / 2` con mínimo 1 en doble sentido); si no, el valor por defecto de la tabla | OSM Wiki [Key:lanes](https://wiki.openstreetmap.org/wiki/Key:lanes) (oldid 3119789); `docs/data-contracts.md` |
| Capacidad | carriles × capacidad por carril; `trunk` con algún nodo `highway=traffic_signals` en el tramo (extremos incluidos) usa la fila de `primary` | `docs/data-contracts.md`, *capacities* |
| Lazos y paralelos | un tramo que vuelve a su origen, o un segundo tramo entre los mismos nodos en el mismo sentido, se parte en su nodo intermedio central; un duplicado de dos nodos se descarta | contrato: sin lazos; arcos repetidos dan advertencia |
| Componente | se conserva la componente débilmente conexa más grande (`--keep-all` conserva todas) | — |

**Verificación.** `qa.data.osm_ingest_unit` (ctest) prueba cada regla con XML
escritos a mano y un extracto real de OSM del centro de Toluca
(`tests/modules/qa/fixtures/osm_centro_toluca/`, ODbL): la salida pasa
`urban_os validate`, es determinista, conserva la longitud total de las vías y
da las mismas distancias mínimas que el grafo crudo de OSM (cada nodo, sin
partir) entre todos los pares de nodos. `qa.data.osm_demo_valid` valida el
dataset versionado. En la revisión de integración (2 de diciembre de 2026) se
comparó además el `dijkstra` del motor contra Dijkstra sobre el grafo crudo:
30 de 30 pares al azar en el demo (diferencia máxima 0.043 m) y 20 de 20 en el
de estrés (0.084 m); la diferencia viene de redondear cada tramo al centímetro.

**Memoria y tiempo.** La lectura es por streaming (`iterparse`) y las
coordenadas van en arreglos compactos. Área de estrés (XML de 29.8 MiB): 5.7 s y
pico de 180 MB de memoria comprometida en una laptop con Windows 11 (medido con
`GetProcessMemoryInfo`).

**Limpieza y límites** (conteos en cada `SOURCE.md`):

- Se descartan las vías `access=private` (privadas y fraccionamientos cerrados):
  1 034 en el demo y 4 919 en el de estrés. Si el equipo decide modelar el acceso
  de emergencia a esas calles, hay que cambiar esta regla.
- La mayoría de las vías no trae `lanes`: en el de estrés, 147 523 de 168 924
  arcos usaron los carriles por defecto de la tabla.
- La regla de `trunk` con semáforo depende de que los semáforos estén mapeados:
  27 tramos `trunk` con semáforo y 678 sin él en el de estrés (20 y 342 en el
  demo). Ver `docs/data-findings.md`.
- Ningún valor de capacidad está medido en México (ver la tabla del contrato).
- OSM cambia: cada dataset es una instantánea (`osm_base`). Regenerarlo con otra
  fecha da otros conteos.

### INEGI DENUE

Pendiente en `data/denue-ingest`. Instrucciones de descarga y licencia:
[`raw/README.md`](raw/README.md).
