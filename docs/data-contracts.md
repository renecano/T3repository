# Contratos de datos

Este documento es la **fuente de verdad** de los archivos que lee y escribe
`urban_os`. Los cargadores (`src/core/loaders.cpp`) implementan exactamente
estas reglas y las pruebas de `tests/core/loaders_test.cpp` las verifican. Si
cambias un contrato, cambia las tres cosas en el mismo PR.

Para validar cualquier directorio de datos sin correr algoritmos:

```sh
urban_os validate --input <dir> [--file <tipo>=<ruta>]...
```

## Reglas generales para todos los CSV

| Regla | Detalle |
|---|---|
| Codificación | **UTF-8**. El BOM inicial es opcional y se descarta. Si un campo de texto no es UTF-8 válido, es error (convertir Latin-1 antes). |
| Delimitador | coma `,` |
| Comillas | RFC 4180: un campo entre `"` puede contener comas y saltos de línea; `""` representa una comilla. Una comilla dentro de un campo sin comillas es error. |
| Fin de línea | CRLF, LF o CR, incluso mezclados. |
| Encabezado | Obligatorio en la primera línea. Los nombres son **exactos** (distinguen mayúsculas) y se recortan espacios en los extremos. No puede haber nombres vacíos ni repetidos. |
| Columnas | Se buscan por nombre: el **orden es libre** y las **columnas extra se ignoran**. Cada fila debe tener tantos campos como el encabezado. |
| Líneas vacías | Se omiten. |
| Números | Punto decimal (`19.29`), notación científica permitida (`1e3`), signo `+`/`-` opcional. **No** se aceptan coma decimal, separador de miles, `NaN` ni `inf`. Se recortan espacios. |
| Booleanos | `true`/`false`/`1`/`0`, sin distinguir mayúsculas (`True`, `FALSE`...). |
| Filas | Al menos una fila de datos; solo encabezado es error. |
| Tamaño de registro | Máximo 1 MiB por registro (protección ante archivos corruptos). |
| Errores | Se reportan como `archivo:línea: mensaje [código]` y detienen la carga. |
| Advertencias | No detienen la carga. Se reportan en consola y en el JSON (`dataset.warnings`). Máximo 20 detalladas por archivo. |

Cada tipo de entrada tiene una **clave** (para `--file clave=ruta`) y un **nombre
de archivo por defecto** que se busca dentro de `--input <dir>`.

---

## Entradas

### `nodes` → `nodos.csv` · fuente: profesor / OpenStreetMap

| Columna | Tipo | Unidad | Validación |
|---|---|---|---|
| `ID` | entero de 64 bits | — | obligatorio, **único** (los IDs de OSM superan 2³²) |
| `Latitud` | real | grados decimales WGS84 | en [−90, 90] |
| `Longitud` | real | grados decimales WGS84 | en [−180, 180] |
| `Nombre` | texto UTF-8 | — | puede estar vacío (intersecciones de OSM) |

Advertencias: coordenadas repetidas.

### `streets` → `calles.csv` · fuente: profesor / OpenStreetMap

| Columna | Tipo | Unidad | Validación |
|---|---|---|---|
| `Origen_ID` | entero de 64 bits | — | debe existir en `nodos.csv` |
| `Destino_ID` | entero de 64 bits | — | debe existir en `nodos.csv`; distinto de `Origen_ID` (sin lazos) |
| `Distancia_Metros` | real | metros | > 0 |
| `Es_Un_Sentido` | booleano | — | `True` = solo origen → destino; `False` = ambos sentidos con la misma distancia (**SUPUESTO**, ver abajo) |

Advertencias: un mismo arco dirigido definido más de una vez (aristas
paralelas) y nodos sin ninguna calle (aislados). Dos calles de un sentido en
direcciones opuestas (como 1→7 y 7→1 del profesor) **no** generan advertencia.

Usan este archivo: `dijkstra` (dirigido), `kruskal` (ignora el sentido).

> **SUPUESTO pendiente de confirmar con el profesor.** El enunciado no define
> `Es_Un_Sentido`. El equipo adopta `True` = solo `Origen_ID → Destino_ID` y
> `False` = doble sentido con la misma distancia, porque es la lectura natural
> del nombre. Si el profesor indica otra cosa, cambian `dijkstra`, la conversión
> de OSM y la advertencia de arcos repetidos del cargador.

### `capacities` → `capacidades.csv` · fuente: **OpenStreetMap (Data & QA)**

Red de flujo para la evacuación (`max_flow_edmonds_karp`). `calles.csv` no trae
capacidades.

| Columna | Tipo | Unidad | Validación |
|---|---|---|---|
| `Origen_ID` | entero de 64 bits | — | debe existir en `nodos.csv` |
| `Destino_ID` | entero de 64 bits | — | debe existir en `nodos.csv`; sin lazos |
| `Capacidad` | real | vehículos por hora | > 0 |

Cada fila es un **arco dirigido**. Una calle de doble sentido se escribe como dos
filas. Advertencias: arcos repetidos. Los IDs son los de `nodos.csv` del **mismo**
dataset.

**Método decidido para generar el archivo** (lo implementa Data & QA en un
script de `scripts/`; el motor no contiene ninguno de estos valores):

```
Capacidad(arco) = carriles en ese sentido × capacidad por carril(tipo de highway)
```

1. **Sentido** (etiqueta `oneway`): `yes` → solo el sentido de la vía;
   `-1` → solo el sentido inverso; ausente o `no` → los dos sentidos (dos filas).
2. **Carriles por sentido**, en este orden de prioridad:
   - `lanes:forward` / `lanes:backward`, si existen;
   - si no, `lanes`: completo en vías de un sentido y `lanes / 2` (redondeo hacia
     abajo, mínimo 1) en vías de doble sentido;
   - si falta `lanes`, el **valor por defecto** del tipo de vía (tabla abajo).
3. **Capacidad por carril:** valor de referencia del **Highway Capacity Manual
   (HCM)** según el tipo de `highway`. Data & QA cita la edición y el capítulo de
   cada valor. El HCM expresa la capacidad en vehículos ligeros equivalentes por
   hora por carril (pc/h/ln); el contrato usa vehículos/hora, así que la
   conversión (o el supuesto de que son equivalentes) se documenta.
4. **Trazabilidad:** la tabla de valores, los valores por defecto y el número de
   arcos que usaron un valor por defecto se publican en el `SOURCE.md` del dataset
   (ver `data/large/README.md`).

Tabla a completar por Data & QA (no se inventan valores; cada celda lleva su
referencia):

| `highway` | Capacidad por carril (veh/h) | Carriles por defecto por sentido | Referencia (HCM, edición y capítulo) |
|---|---|---|---|
| `motorway` / `motorway_link` | `motorway`: **2 400** pc/h/ln, usado como veh/h con fHV = 1 (*supuesto del equipo*: sin corrección por vehículos pesados); valor ideal con FFS ≥ 70 mi/h. Si la vía trae `maxspeed`: `1 700 + 10·FFS` con FFS = `maxspeed` en mi/h (km/h ÷ 1.609344), tope 2 400 (*decisión del equipo*). `motorway_link`: igual que `motorway` (*supuesto del equipo, sin fuente*) | `motorway`: **2** (“2 or more” en un sentido). `motorway_link`: **1** (*supuesto del equipo, sin fuente*) | `motorway` → autopista, segmento básico (*decisión del equipo*). **Fuente secundaria:** FHWA, *HPMS Field Manual*, Apéndice N, [ecuación (2)](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn1.cfm): `BaseCap = 1,700 + 10·FFS` (FFS ≤ 70), `2,400` (FFS > 70); BFFS urbana = 70 mi/h. Cita **HCM 2000, Exhibit 23-3**. Carriles: OSM Wiki [Key:lanes](https://wiki.openstreetmap.org/wiki/Key:lanes), sección *Assumptions* (rev. 3119789, 21-11-2026). |
| `trunk` / `trunk_link` | `trunk`: **2 200** pc/h/ln, usado como veh/h con fHV = 1 (*supuesto del equipo*: sin corrección por vehículos pesados); valor ideal con FFS > 60 mi/h. Si la vía trae `maxspeed`: `1 000 + 20·FFS` con FFS = `maxspeed` en mi/h (km/h ÷ 1.609344), tope 2 200 (*decisión del equipo*). `trunk_link`: igual que `trunk` (*supuesto del equipo, sin fuente*) | `trunk`: **2** (“2 or more” en un sentido). `trunk_link`: **1** (*supuesto del equipo, sin fuente*) | `trunk` → carretera de varios carriles, flujo continuo (*decisión del equipo*). **Fuente secundaria:** FHWA, *HPMS Field Manual*, Apéndice N, [ecuación (10)](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn2.cfm): `BaseCap = 1,000 + 20·FFS` (FFS ≤ 60), `2,200` (FFS > 60). Cita **HCM 2000, Exhibit 21-3**. Carriles: OSM Wiki [Key:lanes](https://wiki.openstreetmap.org/wiki/Key:lanes), sección *Assumptions* (rev. 3119789, 21-11-2026). |
| `primary` / `primary_link` | **855** = 1 900 × g/C 0.45 pc/h/ln, usado como veh/h con fHV = 1 (*supuesto del equipo*: sin corrección por vehículos pesados) | **1** (dos sentidos: 2 en total; un sentido: 1) | `primary` → arteria urbana con semáforo (*decisión del equipo*). **Fuente secundaria:** FHWA, *HPMS Field Manual*, Apéndice N, [sección de intersecciones semaforizadas](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn5.cfm): flujo de saturación base 1,900 pcphpl (cita **HCM 2000, ecuación 16-4**) y g/C por defecto 0.45 para arterias (cita **NCHRP Report 387, Tabla 9-3**). El producto es derivado, no está escrito en la fuente. Carriles: OSM Wiki [Key:lanes](https://wiki.openstreetmap.org/wiki/Key:lanes), sección *Assumptions* (rev. 3119789, 21-11-2026). |
| `secondary` / `secondary_link` | **855** = 1 900 × g/C 0.45 pc/h/ln, usado como veh/h con fHV = 1 (*supuesto del equipo*: sin corrección por vehículos pesados) | **1** (dos sentidos: 2 en total; un sentido: 1) | `secondary` → arteria urbana con semáforo (*decisión del equipo*). Fuente igual que `primary` (FHWA, *HPMS Field Manual*, Apéndice N, [semaforizadas](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn5.cfm); **HCM 2000, ec. 16-4**; **NCHRP 387, Tabla 9-3**). Carriles: OSM Wiki [Key:lanes](https://wiki.openstreetmap.org/wiki/Key:lanes), sección *Assumptions* (rev. 3119789, 21-11-2026). |
| `tertiary` / `tertiary_link` | **760** = 1 900 × g/C 0.40 pc/h/ln, usado como veh/h con fHV = 1 (*supuesto del equipo*: sin corrección por vehículos pesados) | **1** (dos sentidos: 2 en total; un sentido: 1) | `tertiary` → colectora urbana con semáforo (*decisión del equipo*). **Fuente secundaria:** FHWA, *HPMS Field Manual*, Apéndice N, [semaforizadas](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn5.cfm): 1,900 pcphpl (**HCM 2000, ec. 16-4**) y g/C por defecto 0.40 para colectoras (**NCHRP 387, Tabla 9-3**). Producto derivado. Carriles: OSM Wiki [Key:lanes](https://wiki.openstreetmap.org/wiki/Key:lanes), sección *Assumptions* (rev. 3119789, 21-11-2026). |
| `unclassified`, `residential`, `living_street` | **760** = 1 900 × g/C 0.40, el valor de `tertiary`, usado como cota superior (*supuesto del equipo, sin fuente*; probablemente sobrestima la capacidad de una calle local) | `residential`: **1**; `unclassified`: **1** (1 en total; `lanes / 2` con mínimo 1); `living_street`: **1** (*supuesto del equipo, sin fuente*) | Capacidad: **ninguna fuente**. El Apéndice N de la FHWA no cubre calles locales; no se atribuye al HCM ni a la FHWA. `living_street` no está en la tabla de OSM. Carriles: OSM Wiki [Key:lanes](https://wiki.openstreetmap.org/wiki/Key:lanes), sección *Assumptions* (rev. 3119789, 21-11-2026) (`residential`, `unclassified`). |

El fixture `data/fixtures/capacidades.csv` es **sintético** y **no** sigue este
método: solo existe para pruebas.

### `dag` → `dag.csv` · fuente: **dependencias de obras públicas (Data & QA)**

Grafo dirigido acíclico ponderado para `dag_shortest_path`. `calles.csv` tiene
ciclos, así que no sirve (ver `docs/data-findings.md`).

**Modelo de dominio:** dependencias entre obras públicas (tarea, duración,
predecesoras) para calcular el **camino crítico**: `mode=critical` da la
duración mínima del proyecto y las tareas que no pueden retrasarse.
`mode=shortest` (camino mínimo) se conserva para otros usos del mismo formato.

**Formato:** lista de aristas, modelo *actividad en la arista*. El cargador ya
implementa este formato.

| Columna | Tipo | Unidad | Validación |
|---|---|---|---|
| `Origen_ID` | entero de 64 bits | — | IDs propios de este archivo (eventos o hitos) |
| `Destino_ID` | entero de 64 bits | — | distinto de `Origen_ID` |
| `Peso` | real | **días** (duración) | finito. Para obras debe ser ≥ 0: el cargador acepta negativos (válidos en `mode=shortest`), pero en `mode=critical` el algoritmo los rechaza con `invalid_argument` |

**Conversión desde la tabla de obras** (la hace Data & QA con un script; la tabla
original queda en `data/raw/`):

| Tabla de obras | Aristas en `dag.csv` |
|---|---|
| tarea `T` con duración `d(T)` | `inicio(T) → fin(T)` con `Peso = d(T)` |
| `P` es predecesora de `T` | `fin(P) → inicio(T)` con `Peso = 0` |
| tarea sin predecesoras | `INICIO → inicio(T)` con `Peso = 0` |
| tarea sin sucesoras | `fin(T) → FIN` con `Peso = 0` |

IDs sugeridos (tareas numeradas desde 1): `inicio(T) = 2·T`, `fin(T) = 2·T + 1`,
`INICIO = 0`, `FIN = 1`. El camino crítico se obtiene con
`--param source=0 --param target=1 --param mode=critical`.

**Detección de ciclos (obligatoria):** el cargador **no** verifica la
aciclicidad. El algoritmo debe detectarla al calcular el orden topológico y, si
hay un ciclo (dependencias circulares entre obras), responder
`algorithm_error` (código de salida **5**) con un mensaje claro: cuántos
vértices quedaron sin orden topológico y al menos uno de ellos, por ejemplo
`dag.csv contiene un ciclo: 3 vértices sin orden topológico (incluye 12)`. Nunca
devuelve un resultado parcial. El stub (`src/modules/routing/dag_shortest_path.cpp`)
documenta este requisito, y las pruebas del algoritmo deben incluir un caso con ciclo.

El fixture `data/fixtures/dag.csv` es **sintético** y genérico (7 vértices); no
proviene de una tabla de obras.

### `supplies` → `suministros.csv` · fuente: **pendiente (Data & QA)**

| Columna | Tipo | Unidad | Validación |
|---|---|---|---|
| `ID` | texto | — | no vacío, **único** |
| `Nombre` | texto UTF-8 | — | puede estar vacío |
| `Peso_Kg` | **entero** | kilogramos | > 0 (la programación dinámica indexa por peso) |
| `Valor` | real | utilidad o prioridad (sin unidad) | ≥ 0 |

Parámetro asociado: `capacity` (entero, kg). Fixture sintético:
`data/fixtures/suministros.csv`.

### `tsp_matrix` → `matriz_tsp.csv` · fuente: **pendiente (Data & QA)**

Matriz cuadrada de distancias. Primera columna = etiqueta de la fila; el
encabezado repite las etiquetas en el mismo orden:

```
ID,P01,P02,P03
P01,0,1237,2532
P02,1237,0,1476
P03,2532,1476,0
```

| Regla | Validación |
|---|---|
| Forma | n × n con n ≥ 2. La fila *i* debe llamarse igual que la columna *i*. |
| Valores | reales ≥ 0 (metros u otra unidad, consistente en todo el archivo) |
| Diagonal | exactamente 0 |
| Simetría | no se exige (calles de un sentido); si no es simétrica, se emite una advertencia informativa |

El reto pide **10 a 15 puntos**. Ese rango lo valida el algoritmo, no el
cargador, para que la estructura sirva con otros tamaños en pruebas. El
recorrido inicia en la primera etiqueta. Fixture sintético:
`data/fixtures/matriz_tsp.csv` (10 × 10).

### `stations` → `estaciones.csv` · fuente: **nodos.csv (demo) / INEGI DENUE (real)**

| Columna | Tipo | Unidad | Validación |
|---|---|---|---|
| `ID` | texto | — | no vacío, **único** (p. ej. el `id` del DENUE o el `ID` del nodo) |
| `Nombre` | texto UTF-8 | — | puede estar vacío |
| `Tipo` | texto UTF-8 | — | **columna obligatoria**; categoría libre (`bomberos`, `hospital`, `policia`...); el valor puede estar vacío |
| `Latitud` | real | grados decimales WGS84 | en [−90, 90] |
| `Longitud` | real | grados decimales WGS84 | en [−180, 180] |

Advertencias: dos estaciones en la misma coordenada (celda de Voronoi
degenerada). Parámetros asociados: `lat`, `lon` del punto de emergencia.

**Dos fuentes:**

| Uso | Fuente | Cómo se obtiene |
|---|---|---|
| Demo y pruebas pequeñas | `data/sample/nodos.csv` | Data & QA genera con un script un `estaciones.csv` derivado (p. ej. en `data/demo/`) con los nodos de servicios de emergencia: 7 `Hospital General`, 9 `Estación de Bomberos Sur` y 14 `Cruz Roja`. `ID` = ID del nodo y `Tipo` asignado por el script. `data/sample/` no se modifica. |
| Dataset real | INEGI DENUE | `id` → `ID`, `nom_estab` → `Nombre`, `latitud`/`longitud` → `Latitud`/`Longitud`; `Tipo` según la clase SCIAN. Convertir a UTF-8 antes. |

`nodos.csv` **no** puede usarse directo como estaciones
(`--file stations=data/sample/nodos.csv` falla): le falta la columna `Tipo` y
tiene otro orden de columnas. Por eso el archivo de demo es derivado.

**Proyección a metros (obligatoria):** antes de calcular cualquier distancia
euclidiana, el algoritmo proyecta a coordenadas planas **en metros** la latitud y
longitud de las estaciones y del punto de emergencia, todas con la misma
proyección. Nunca se calcula una distancia euclidiana sobre grados: a la latitud
de Toluca (≈19.3° N) un grado de longitud mide ≈0.94 de un grado de latitud, así
que el resultado se deforma. Opciones aceptadas (se elige y justifica en el PR):

- **Equirectangular local** alrededor de una latitud de referencia φ₀ (p. ej. el
  centroide de las estaciones), con ángulos en radianes:
  `x = R · (λ − λ₀) · cos φ₀`, `y = R · (φ − φ₀)`, con `R = 6 371 008.8 m` (radio
  medio terrestre). El error es pequeño a escala de ciudad.
- **UTM zona 14N** (Toluca está entre −102° y −96°), implementando la proyección
  transversa de Mercator.

Fixture sintético: `data/fixtures/estaciones.csv`.

### `colonies` → `colonias.csv` · fuente: **pendiente (Data & QA)**

| Columna | Tipo | Unidad | Validación |
|---|---|---|---|
| `Colonia` | texto UTF-8 | — | no vacío, **único** (clave del árbol de búsqueda) |
| `Frecuencia` | real | consultas o incidentes por periodo | ≥ 0 |

Orden de claves: comparación de bytes UTF-8 (`std::string::operator<`).
Advertencia si todas las frecuencias son 0. Fixture sintético:
`data/fixtures/colonias.csv`.

---

## Datos que debe conseguir Data & QA

| Archivo | Algoritmo | Fuente propuesta | Estado |
|---|---|---|---|
| `nodos.csv`, `calles.csv` grandes | M2, M3 | OpenStreetMap (Overpass) → script de conversión | pendiente |
| `capacidades.csv` | `max_flow_edmonds_karp` | OSM: carriles × capacidad por carril por tipo de vía (valores de referencia del HCM) | método decidido; datos pendientes |
| `dag.csv` | `dag_shortest_path` | tabla de obras públicas (tarea, duración, predecesoras) → aristas | modelo decidido; datos pendientes |
| `estaciones.csv` (demo) | `voronoi_locate` | derivado de `data/sample/nodos.csv` (nodos 7, 9, 14) | pendiente (script) |
| `estaciones.csv` (real) | `voronoi_locate` | INEGI DENUE | pendiente |
| `suministros.csv` | `knapsack_01` | catálogo citable de insumos de emergencia | pendiente |
| `matriz_tsp.csv` | `tsp_branch_and_bound` | distancias reales (p. ej. Dijkstra sobre OSM entre 10–15 puntos) | pendiente |
| `colonias.csv` | `optimal_bst` | catálogo de colonias + frecuencias citables | pendiente |

Responsable de todos estos datos: Alberto Guillen (Data & QA Engineer).
Fuentes y licencias: [`data/raw/README.md`](../data/raw/README.md).

---

## Salidas

### `output/<algoritmo>_<timestamp>.json` (una corrida)

`<timestamp>` = UTC compacto `AAAAMMDDTHHMMSSmmmZ`. Si el nombre ya existe se
agrega `_2`, `_3`... (nunca se sobrescribe). La escritura es atómica (archivo
temporal + renombrado).

```json
{
  "schema_version": 2,
  "algorithm": "dijkstra",
  "module": "routing",
  "module_title": "Módulo 2 – Ruteo de emergencias",
  "timestamp_utc": "2026-11-16T20:53:07.123Z",
  "dataset": {
    "root": "data/sample",
    "synthetic": false,
    "files": [
      { "kind": "nodes", "path": "data/sample/nodos.csv", "rows": 15, "synthetic": false },
      { "kind": "streets", "path": "data/sample/calles.csv", "rows": 22, "synthetic": false }
    ],
    "warnings": []
  },
  "params": { "origin": "1", "destination": "5" },
  "input_size": { "n": 15, "m": 22 },
  "timing": {
    "unit": "ms",
    "repetitions": 10,
    "warmup": 2,
    "median": 0.0123,
    "min": 0.0110,
    "max": 0.0201,
    "samples": [0.0123, "…"]
  },
  "load_ms": 0.42,
  "estimated_bytes": 2048,
  "metrics": { "…": "métricas propias del algoritmo" },
  "solution": { "…": "estructura propia del algoritmo" },
  "summary": ["líneas legibles"],
  "memory_limit": {
    "active": true,
    "limit_mb": 6015,
    "physical_mb": 8020,
    "source": "default"
  },
  "environment": {
    "urban_os_version": "0.1.0",
    "build_type": "Release",
    "compiler": "GCC 13.2.0",
    "platform": "linux"
  }
}
```

Los valores numéricos de este ejemplo son ilustrativos, no medidos.

| Campo | Significado |
|---|---|
| `dataset.synthetic` | `true` si algún archivo viene de un directorio con `SYNTHETIC.md`. **No es evidencia.** |
| `params` | Parámetros efectivos (incluye valores por defecto), como texto. |
| `input_size` | `n` y `m` según el algoritmo (nodos/aristas, artículos/capacidad...). Lo reporta el módulo. |
| `timing` | Tiempo de cada llamada completa a `run` (construcción de estructuras + algoritmo + armado de la salida), con reloj monótono. `samples` en orden de ejecución. |
| `load_ms` | Ingesta y validación de los CSV, medida una sola vez y fuera de `timing`. |
| `estimated_bytes` | Memoria de las estructuras propias del algoritmo, estimada por el módulo. |
| `metrics` | Métricas extra (p. ej. `pruned_branches` en TSP). |
| `memory_limit` | Tope de memoria vigente en la corrida (desde v2). `source`: `default` (75 % de la RAM), `flag` (`--max-memory-mb`), `env` (`URBAN_OS_MAX_MEMORY_MB`), `disabled` (0), `sanitizers`, `unsupported` (macOS), `unavailable` (el sistema lo rechazó). `limit_mb` es `null` si no hay tope. |
| `environment.build_type` | Si dice `Debug`, los tiempos no son evidencia. |

Historial del esquema: **v1** versión inicial; **v2** agrega `memory_limit`. Las
columnas de `benchmarks.csv` no cambiaron.

### `output/benchmarks.csv` (acumulativo)

Una fila por corrida exportada. Mismo formato CSV que las entradas. Si el
archivo existe con otro encabezado (otra versión del esquema), `urban_os` se
niega a escribir en lugar de mezclar esquemas.

| Columna | Contenido |
|---|---|
| `timestamp_utc` | ISO 8601 UTC |
| `algorithm`, `module` | identificadores |
| `dataset` | `--input` usado |
| `synthetic` | `true`/`false` |
| `n`, `m` | tamaño de entrada |
| `repetitions`, `warmup` | corridas medidas y de calentamiento |
| `median_ms`, `min_ms`, `max_ms` | estadísticas de `timing` |
| `load_ms` | ingesta |
| `estimated_bytes` | memoria estimada |
| `build_type`, `compiler`, `platform` | entorno |
| `json_file` | nombre del JSON de esa corrida |

### Códigos de salida del proceso

| Código | Significado |
|---:|---|
| 0 | éxito |
| 1 | error interno (excepción no esperada atrapada) |
| 2 | uso incorrecto (argumentos, parámetros, algoritmo desconocido) |
| 3 | datos: archivo faltante, CSV mal formado o fuera de contrato |
| 4 | algoritmo no implementado (stub) |
| 5 | el algoritmo no pudo resolver la entrada (p. ej. ciclo en un DAG) |
| 6 | error al exportar resultados |
| 7 | memoria insuficiente: se rebasó el tope de memoria (o la memoria del sistema); el mensaje incluye el tope usado |
