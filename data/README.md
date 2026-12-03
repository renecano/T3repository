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
| `denue/` | estaciones de emergencia reales del DENUE de INEGI | sí (`SOURCE.md`) | sí |
| `tsp/` | matriz del TSP con distancias reales por calle entre puntos del DENUE (ODbL) | sí (`SOURCE.md`) | sí |
| `colonias/` | colonias de Toluca y Metepec del DENUE; frecuencia = establecimientos (proxy) | sí (`SOURCE.md`) | sí |
| `suministros/` | artículos del catálogo de emergencia de IFRC/ICRC; valor = personas cubiertas por unidad | sí (`SOURCE.md`) | sí |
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

### INEGI DENUE — `scripts/data/denue_ingest.py`

Estaciones de emergencia reales (`estaciones.csv`) de Toluca y Metepec para
`voronoi_locate`. **Fuente: INEGI, Directorio Estadístico Nacional de Unidades
Económicas (DENUE) 11_2026** (actualización 2026-11-25), bajo los [Términos de
Libre Uso de la Información del INEGI](https://www.inegi.org.mx/inegi/terminos.html).
El archivo es una transformación del equipo, no un producto de INEGI.

```sh
python -I scripts/data/denue_ingest.py      # lee data/raw/denue/*_csv.zip (descarga: raw/README.md)
```

Salida en `data/denue/toluca_metepec/` (versionada): `estaciones.csv`,
`estaciones_fuente.csv` (clase SCIAN y municipio de cada estación, para
rastrearla) y `SOURCE.md` (archivos de entrada con SHA-256, selección, comando y
conteos). La selección está en `scripts/data/denue_stations.json`.

**Selección** (`CVE_ENT` 15; `CVE_MUN` 106 Toluca y 054 Metepec, las mismas
claves `ref:INEGI` de las relaciones de OSM):

| `Tipo` | Clases SCIAN (códigos SCIAN México 2023) | Regla adicional | Estaciones |
|---|---|---|---:|
| `hospital` | 622111, 622112 (generales, privado y público); 622211, 622212 (psiquiátricos y para el tratamiento por adicción); 622311, 622312 (otras especialidades) | — | 62 (Toluca 47, Metepec 15) |
| `ambulancia` | 621910 (Servicios de ambulancias) | — | 3 (Toluca 2, Metepec 1) |
| `bomberos` | 931412 (Mantenimiento de la seguridad y el orden público) | el nombre contiene “bomber” | 5 (Toluca 3, Metepec 2) |

Fuentes de los códigos (consultadas el 2 de diciembre de 2026; texto extraído de
los PDF de INEGI):

- INEGI, *Estructura del SCIAN México 2023*
  ([estructura2023.pdf](https://www.inegi.org.mx/contenidos/app/scian/estructura2023.pdf)),
  pp. 54–55: códigos y nombres de 621910, 622111 … 622312 y 931412.
- INEGI, *Sistema de Clasificación Industrial de América del Norte, México SCIAN
  2023* ([PDF](https://www.inegi.org.mx/contenidos/productos/prod_serv/contenidos/espanol/bvinegi/productos/nueva_estruc/889463909675.pdf)),
  p. 587: la clase 931412 “Incluye también: … unidades económicas (cuerpos de
  bomberos) dedicadas principalmente al combate y extinción de incendios y al
  rescate de lesionados en emergencias”. No hay una clase solo para bomberos: la
  misma incluye policía, tránsito y centros de readaptación, por eso se filtra
  además por nombre.
- INEGI, *Tablas comparativas SCIAN México 2023 – SCIAN México 2018*
  ([tablaxv.pdf](https://inegi.org.mx/contenidos/app/scian/tablaxv.pdf)): solo
  lista las clases que cambiaron (“El resto de las categorías no se modificó”).
  621910 y 6221–6223 no aparecen; 931412 sí: en 2018 era parte de 931410.

**Verificación.** `qa.data.denue_ingest_unit` (ctest) corre el script sobre un
extracto real de 21 filas (`tests/modules/qa/fixtures/denue_extracto/`) que cubre
cada regla, y sobre casos escritos a mano (coordenadas inválidas, ID repetido,
columnas faltantes, caracteres C1). `qa.data.denue_stations_valid` valida el
dataset versionado y `qa.run.voronoi_locate_denue` corre `voronoi_locate` sobre
él. En la revisión de integración (2 de diciembre de 2026) se contaron las clases
con un recorrido independiente del CSV (mismos 62, 3 y 5) y se midió la distancia
de cada estación al nodo más cercano de la red de OSM de estrés: mediana 32 m,
máximo 191 m.

**Memoria y tiempo.** Lectura por streaming dentro del zip: 821 567 filas en
10 s, pico de 17 MB de memoria comprometida (laptop con Windows 11).

**Limpieza y límites** (conteos en `SOURCE.md`):

- Se descartan 102 establecimientos de la clase 931412 sin “bomber” en el nombre
  (ministerios públicos, policía, protección civil sin bomberos, etc.). Una
  estación de bomberos registrada con otro nombre no entra.
- No hay hospitales psiquiátricos (6222) en Toluca ni en Metepec en esta edición.
- El DENUE registra el nombre comercial: algunos hospitales aparecen con el
  nombre genérico de la actividad (p. ej. “HOSPITALES GENERALES DEL SECTOR
  PRIVADO SIN NOMBRE”).
- Ver los hallazgos de la edición en `docs/data-findings.md` (codificación y
  edición del SCIAN).

### Matriz del TSP — `scripts/data/tsp_matrix.py`

Recorrido de abasto real para `tsp_branch_and_bound`: sale de la Coordinación
Municipal de Protección Civil y Bomberos de Toluca (DENUE 2498804) y visita los
**13 hospitales públicos** (SCIAN 622112 y 622312) que caen dentro del área de la
red de demo de OSM. La regla de selección está en `scripts/data/tsp_points.json`;
no se eligió ningún punto a mano.

```sh
python -I scripts/data/tsp_matrix.py   # lee data/osm y data/denue; necesita el motor compilado (urban_os)
```

Salida en `data/tsp/hospitales_publicos_toluca/` (versionada, **ODbL 1.0** por
derivar de OSM; los puntos son del DENUE de INEGI): `matriz_tsp.csv` (14 × 14,
metros), `puntos.csv` (etiqueta → nombre, clase, coordenadas, nodo de OSM y
distancia de ajuste) y `SOURCE.md`.

**Método.** Cada punto se ajusta al nodo más cercano de la componente
fuertemente conexa más grande de la red dirigida (9 360 de 9 543 nodos), para
que toda pareja tenga ruta; el ajuste máximo es 191.3 m y no se suma a la
distancia. Después, cada distancia la calcula el motor: `urban_os run dijkstra` (el
Dijkstra en C++ del Módulo 2) entre cada pareja de nodos, respetando los sentidos
(182 corridas). El script no tiene un Dijkstra propio.

**Verificación** (2 de diciembre de 2026):

- Las distancias salen del motor, así que no hace falta compararlas con él. La
  matriz regenerada así el 3 de diciembre es idéntica, byte a byte, a la que se
  calculó antes con un Dijkstra en Python y se comparó par a par con el motor.
- La matriz es asimétrica en los 91 pares (calles de un sentido). La cota del
  TSP solo usa arcos de salida, sin suponer simetría, y se comprobó contra
  enumeración completa: las 6 227 020 800 rutas con el origen fijo (programa
  C++ aparte, 74 s) dan 32 587.19 m y la misma ruta que `tsp_branch_and_bound`
  (5 259 194 nodos explorados, 4 281 875 ramas podadas); con un recorte de 10
  puntos, las 362 880 rutas también coinciden (29 882.63 m).
- `qa.data.tsp_matrix_unit` (ctest) repite en cada corrida: red sintética con
  valores calculados a mano, regeneración idéntica de los archivos versionados,
  los 182 pares contra el motor, el óptimo de 14 puntos contra Held–Karp y el
  de 10 contra fuerza bruta.

**Límites.** Es distancia por calle, no tiempo: no considera velocidad,
semáforos ni tráfico. Solo entran los hospitales públicos del rectángulo de la
demo (no todo el municipio), y el ajuste al nodo deja fuera los últimos metros
(hasta 191.3 m) entre el establecimiento y la calle.

### Colonias — `scripts/data/colonias.py`

Claves y frecuencias reales para `optimal_bst`, de la columna `NOMB_ASENT`
(nombre del asentamiento) del **DENUE 11_2026 de INEGI**, en Toluca y Metepec.
Lee los mismos zip que `denue_ingest.py` (ver `raw/README.md`).

> **`Frecuencia` = número de establecimientos del DENUE en la colonia.** Es un
> **proxy de demanda**, no incidentes ni búsquedas reales. No encontramos una
> fuente pública con incidentes o consultas por colonia para Toluca.

```sh
python -I scripts/data/colonias.py      # escribe los dos conjuntos de colonias.json
```

| Conjunto | Carpeta | Colonias | Frecuencia mín. / mediana / máx. |
|---|---|---:|---|
| Demo | `colonias/demo/` | 352 | 1 / 6 / 2 028 |
| Completo (estrés) | `colonias/toluca_metepec/` | 937 (Toluca 672, Metepec 265) | 1 / 5 / 2 261 |

Cada carpeta trae `colonias.csv`, `colonias_fuente.csv` (municipio, variantes
del DENUE fusionadas, tipos de asentamiento y mediana de coordenadas de cada
clave) y `SOURCE.md`. Las reglas (normalización, relleno excluido, fusión de
acentos dentro del municipio, clave `Colonia (Municipio)` y orden por bytes UTF-8)
y el criterio de orden con ejemplos están en
[`docs/data-contracts.md`](../docs/data-contracts.md) (sección `colonies`).

**Conteos** (todo Toluca y Metepec): 71 657 establecimientos; se excluyen 36 con
nombre de relleno (`NINGUNO`: 28 en Toluca y 4 en Metepec; `2`: 4 en Toluca);
966 nombres normalizados, de los que 26 grupos solo difieren en acentos y se
fusionan (lista en `SOURCE.md`), para 937 colonias que suman 71 621
establecimientos.

**Verificación** (2 de diciembre de 2026): `qa.data.colonias_unit` (ctest)
prueba cada regla con casos escritos a mano, corre el extracto real del DENUE de
extremo a extremo y compara `optimal_bst` sobre la demo real (352 colonias)
contra una programación dinámica O(n³) independiente: mismo costo óptimo y mismo
costo balanceado. En la laptop de desarrollo, el script lee las 821 567 filas
en 10 s con un pico de 25 MB; `optimal_bst` tarda 14 ms con la demo y 304 ms con
las 937 colonias (Release, una corrida, sin calentamiento; no es la campaña de
estrés).

**Límites.** La frecuencia es un proxy. El DENUE escribe el mismo asentamiento
con distintos tipos (`COLONIA`, `PUEBLO`, `LOCALIDAD`…): se agrupan por nombre y
los tipos quedan en `colonias_fuente.csv`. Solo se fusionan variantes de acento;
nombres parecidos con otras diferencias (p. ej. `NIÑOS HEROES` y `NIÑOS HÉROES
(PENSIONES)`) quedan separados. Los asentamientos sin establecimientos en el
DENUE no aparecen.

### DSLIB (camino crítico de obras) — `scripts/data/dslib_dag.py`

`dag.csv` real para `dag_shortest_path` (`mode=critical`): proyectos de obra de
la base empírica **DSLIB/PSLIB**. Cita: Batselier, J. y Vanhoucke, M. (2015),
*Construction and evaluation framework for a real-life project database*,
International Journal of Project Management 33(3), 697–710,
[doi:10.1016/j.ijproman.2014.09.004](https://doi.org/10.1016/j.ijproman.2014.09.004).

**No se versiona.** El repositorio de DSLIB no declara licencia: los Excel van a
`data/raw/dslib/` y los derivados a `data/large/dslib/`, ambos ignorados por
git. Se versionan el script, `dslib_projects.json`, las pruebas y esta cita.

```sh
python -I scripts/data/dslib_dag.py all     # descarga (~0.8 MB por rangos HTTP) y convierte
```

| Proyecto | Uso | Tareas | Filas de resumen | Aristas | Camino crítico |
|---|---|---:|---:|---:|---:|
| C2025-27 *Creación del pavimentado* | demo | 127 | 52 | 284 | 77 días laborables |
| C2019-22 *BAM deelproject 1* | estrés | 1 419 | 214 | 3 489 | 443 días laborables |

Cada carpeta trae `dag.csv`, `actividades.csv` (tarea → IDs de inicio y fin,
nombre, WBS y duración) y `SOURCE.md`. Las reglas de conversión (FS, SS, FF, SF,
desfases, filas de resumen, `INICIO` y `FIN`) están en
[`docs/data-contracts.md`](../docs/data-contracts.md) (sección `dag`).

**Demo.** `scripts/demo.py` usa C2025-27 si existe
`data/large/dslib/C2025-27/dag.csv` y el fixture sintético si no, y dice cuál usó
(en CI no se descarga DSLIB, así que la demo usa el fixture).

**Verificación** (2 de diciembre de 2026):

- El motor (`dag_shortest_path`, `mode=critical`) da 77 y 443 días, igual que el
  camino más largo que calcula el script por su cuenta.
- Revisión de integración contra el baseline de DSLIB, que traen los mismos
  Excel: en C2025-27 el baseline cumple todas las relaciones y ninguna tarea
  empieza antes de su inicio más temprano del CPM. El baseline dura 90 días y el
  CPM 77; los 13 días de diferencia no vienen de las precedencias (DSLIB marca
  este proyecto como *Resource Feasible*: su baseline respeta recursos).
- `qa.data.dslib_dag_unit` (ctest): Excel sintéticos con las cuatro relaciones,
  desfases en `w`, `d` y `h`, relaciones repetidas y cada error; el motor contra
  un camino crítico calculado a mano (14.5 días), y, si DSLIB está descargado,
  los dos proyectos reales contra las cifras de esta tabla.

**Límites.** Proyectos de Bélgica y Latinoamérica, no de Toluca. El CPM no
incluye recursos, calendarios ni restricciones de fecha. La descarga depende de
que el release `DSLIB_v3.4` siga publicado.

### Suministros — `scripts/data/suministros.py`

`suministros.csv` real para `knapsack_01`, del **Emergency Items Catalogue de
IFRC/ICRC** (<https://itemscatalogue.redcross.int/>), una ficha por artículo,
consultadas el 3 de diciembre de 2026. Licencia del sitio
([legal.aspx](https://itemscatalogue.redcross.int/legal.aspx)): el contenido del
catálogo, “including item specifications and item codes”, “may be copied and
distributed freely”, sin modificarlo. Códigos y descripciones se copian tal cual;
el peso redondeado es una columna derivada y el original queda junto a él.

```sh
python -I scripts/data/suministros.py                  # regenera data/suministros/ y valida
python -I scripts/data/suministros.py --verify-online  # vuelve a bajar cada ficha y busca peso y cita (lento)
```

La tabla de fichas está en `scripts/data/suministros.json`: código, URL, fecha de
la ficha, peso de envío, personas y la **cita literal** de la ficha que da las
personas. Salida en `data/suministros/` (versionada): `suministros.csv`,
`suministros_fuente.csv` (peso original, cita y URL de cada artículo) y
`SOURCE.md` (tablas de artículos, excluidos y vehículos).

| Columna | Regla |
|---|---|
| `ID`, `Nombre` | código y descripción del catálogo, sin cambios |
| `Peso_Kg` | peso de envío de la ficha (“Ship. weight”) **redondeado hacia arriba** al kg siguiente: el contrato pide enteros y así la carga nunca rebasa la capacidad real |
| `Valor` | **personas que cubre una unidad**, solo si la ficha lo dice explícitamente; “familia” cuenta como personas solo si la ficha da el tamaño |

**Selección.** Se revisaron las 374 fichas de las categorías de socorro, agua y
saneamiento y preparación (585 artículos, 341 con peso mayor que 0). Entran **15**:
los que dan una cifra explícita de personas, se entregan a personas, familias o a
quien las atiende (clínicas, puntos de agua) y pesan entre 0 y 1 000 kg. Se
excluyen 40 que mencionan personas (lista y motivo en `SOURCE.md`): kits de
registro y distribución (“for 50000 persons”), equipo administrativo del
personal, unidades de más de 1 000 kg (no caben en la pick-up de la demo), fichas
con dos cifras o un rango (“5 severely injured people … or 10 slightly
wounded”), otra unidad (tratamientos, cuerpos), “familia” sin tamaño, o 0 kg.

**Capacidad del vehículo.** `capacity` es un parámetro, no parte del CSV. Los
valores de la demo y de las pruebas también salen del catálogo: pick-up Toyota
Land Cruiser HZJ79, 1 000 kg (“Payload: recommended max. 1000kg”); camión 4x4,
8 000 kg; camión 6x4, 16 000 kg. La demo usa 1 000 kg: 14 artículos, 945 kg,
14 690 personas (queda fuera la tienda con armazón, 78 kg). Los 15 artículos
pesan 1 023 kg, así que con los camiones caben todos: esas capacidades solo
sirven para medir tiempos.

**Verificación** (3 de diciembre de 2026): `--verify-online` volvió a bajar las
fichas de los artículos y vehículos y encontró en cada una su peso y su cita.
`qa.data.suministros_unit` (ctest) prueba las reglas con tablas escritas a mano
(incluido el tope de 1 000 kg), que `data/suministros/` coincida byte a byte con lo que genera el script, y
`knapsack_01` sobre el catálogo real con las tres capacidades contra una
programación dinámica independiente.

**Límites.** Las personas cubiertas no tienen la misma duración (3 días, 1 mes,
3 meses) y algunas cifras son máximos (“up to”): `Valor` suma personas, no
personas-día. Los juegos médicos y los grifos colectivos cubren de 50 a 10 000
personas por unidad y los artículos para familias, 5: la mochila prefiere los
primeros. El sitio dice “NO LONGER UPDATED / New edition in preparation”; cada
ficha trae su fecha. Son datos de un catálogo internacional, no inventarios de
Toluca.
