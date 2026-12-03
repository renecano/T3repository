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
3. **Capacidad por carril** según el tipo de `highway` (tabla abajo). Las vías
   principales usan valores del **Highway Capacity Manual (HCM)** tomados de una
   fuente secundaria (FHWA); los enlaces de autopista y `trunk` y las calles
   locales, que el HCM no cubre en esa fuente, usan **valores por defecto de
   modelación** (MATSim y Zilske et al., basados en FGSV 2009). Los valores del
   HCM están en vehículos ligeros equivalentes por hora por carril (pc/h/ln); el
   contrato los usa como veh/h con fHV = 1 (*supuesto del equipo*: sin corrección
   por vehículos pesados).
4. **`trunk` con semáforo** (*decisión del equipo*; regla completa abajo): el
   tramo usa la fila de arteria.
5. **Trazabilidad:** la tabla de valores, los valores por defecto y el número de
   arcos que usaron un valor por defecto se publican en el `SOURCE.md` del dataset
   (ver `data/large/README.md`).

Tabla de Data & QA. No se inventan valores: cada celda lleva su fuente (lista
abajo). Los mapeos de OSM a categorías del HCM (`motorway` → autopista,
`trunk` → carretera de varios carriles, `primary` y `secondary` → arteria
semaforizada, `tertiary` → colectora semaforizada) son *decisión del equipo*.

| `highway` | Capacidad por carril (veh/h) | Carriles por defecto por sentido | Fuente |
|---|---|---|---|
| `motorway` | **2 400** (FFS ≥ 70 mi/h). Si la vía trae `maxspeed`: `1 700 + 10·FFS`, con FFS = `maxspeed` en mi/h (km/h ÷ 1.609344) y tope 2 400 (*decisión del equipo*) | **2** | [FHWA N.1], ecuación (2): `BaseCap = 1,700 + 10·FFS` (FFS ≤ 70), `2,400` (FFS > 70); BFFS urbana = 70 mi/h; “based on information found in *HCM* Exhibit 23-3”. Carriles: [OSM lanes] (“2 or more” en un sentido) |
| `motorway_link` | **1 500** | **1** | Valor por defecto de modelación (fuente secundaria, basado en FGSV 2009), no medido en México. [MATSim]: 1 500 por carril, 1 carril por sentido. [Zilske 2011]: 1 500 veh/h, 1 carril. Coinciden |
| `trunk` | **2 200** (FFS > 60 mi/h). Si la vía trae `maxspeed`: `1 000 + 20·FFS`, FFS en mi/h, tope 2 200 (*decisión del equipo*). **Tramo con semáforo: 855** (regla abajo) | **2** | [FHWA N.2], ecuación (10): `BaseCap = 1,000 + 20·FFS` (FFS ≤ 60), `2,200` (FFS > 60); “based on information found in *HCM* Exhibit 21-3”. Tramo con semáforo: fila de `primary`. Carriles: [OSM lanes] (“2 or more” en un sentido) |
| `trunk_link` | **1 000** | **1** | Valor por defecto de modelación (fuente secundaria, basado en FGSV 2009), no medido en México. [Zilske 2011]: 1 000 veh/h, 1 carril. **Diferencia:** [MATSim] da 1 500 por carril; el equipo usa 1 000, el valor conservador |
| `primary`, `primary_link`, `secondary`, `secondary_link` | **855** = 1 900 × g/C 0.45 | **1** | [FHWA N.5]: flujo de saturación base 1 900 pcphpl, con “a slightly modified version of *HCM* Equation 16-4” (versión ligeramente modificada); capacidad del acceso por la *HCM* ecuación 16-6, `C_A = Σᵢ sᵢ · gᵢ/C`; g/C por defecto 0.45 para arterias (“*NCHRP 387*, Table 9-3”). El producto por carril (1 900 × g/C, sin factores de ajuste) es derivado: no está escrito en la fuente. Carriles: [OSM lanes] |
| `tertiary`, `tertiary_link` | **760** = 1 900 × g/C 0.40 | **1** | [FHWA N.5], igual que la fila anterior, con g/C por defecto 0.40 para colectoras (“*NCHRP 387*, Table 9-3”). Producto derivado. Carriles: [OSM lanes] |
| `unclassified` | **600** | **1** | Valor por defecto de modelación (fuente secundaria, basado en FGSV 2009), no medido en México. [MATSim]: 600 por carril, 1 carril por sentido. [Zilske 2011]: 600 veh/h, 1 carril. Coinciden |
| `residential` | **600** | **1** | Valor por defecto de modelación (fuente secundaria, basado en FGSV 2009), no medido en México. [MATSim]: 600 por carril, 1 carril por sentido. [Zilske 2011]: 600 veh/h, 1 carril. Coinciden |
| `living_street` | **300** | **1** | Valor por defecto de modelación (fuente secundaria, basado en FGSV 2009), no medido en México. [MATSim]: 300 por carril, 1 carril por sentido. [Zilske 2011]: 300 veh/h, 1 carril. Coinciden |

**Regla para `trunk` con semáforo** (*decisión del equipo*). Se decide **por
tramo del grafo** (entre dos intersecciones), no por vía completa: un tramo de
`trunk` que contiene al menos un nodo OSM con `highway=traffic_signals` usa la
fila de arteria (855 veh/h por carril, 1 900 × g/C 0.45); los tramos sin
semáforo conservan 2 200 (o la fórmula de `maxspeed`). Justificación: la
capacidad de un acceso semaforizado la define el flujo de saturación por la
fracción de verde efectivo (*HCM* ecuación 16-6 según [FHWA N.5]:
`C_A = Σᵢ sᵢ · gᵢ/C`), no la capacidad de flujo continuo. El script de
`data/osm-ingest` aplica la regla y reporta cuántos tramos `trunk` quedaron en
cada fila; el conteo va a `docs/data-findings.md`. **Límite:** la regla depende
de que los semáforos estén mapeados en OSM; un semáforo que falte en OSM deja el
tramo con 2 200.

**Límites de la tabla.** Ningún valor está medido en México. Los del HCM llegan
por una fuente secundaria (el equipo no consultó el HCM). Los valores por defecto
de modelación son alemanes (FGSV 2009) y solo se toman sus valores base: no se
aplican los ajustes de MATSim (por ejemplo, duplicar la capacidad de enlaces de
menos de 50 m).

**Fuentes** (consultadas el 2 de diciembre de 2026, salvo donde se indica):

- **[FHWA N.1], [FHWA N.2], [FHWA N.5]**: Federal Highway Administration,
  *HPMS Field Manual*, Apéndice N:
  [N.1, autopistas](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn1.cfm),
  [N.2, carreteras de varios carriles](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn2.cfm),
  [N.5, intersecciones semaforizadas](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn5.cfm)
  (las tres “Updated: 10/12/2022”). Obra del gobierno de EE. UU. Las páginas
  describen sus procedimientos como los del *HCM 2000*; las citas de cada valor
  dicen solo “*HCM*” y aquí se copian así.
- **[MATSim]**: MATSim, `contribs/osm`,
  [`LinkProperties.java`](https://github.com/matsim-org/matsim-libs/blob/067ec396bf5a0c357206f79e9176c3a9e0b15f1d/contribs/osm/src/main/java/org/matsim/contrib/osm/networkReader/LinkProperties.java),
  commit `067ec39` (15-07-2025); rama principal:
  [`main`](https://github.com/matsim-org/matsim-libs/blob/main/contribs/osm/src/main/java/org/matsim/contrib/osm/networkReader/LinkProperties.java).
  Constructor `LinkProperties(hierarchyLevel, lanesPerDirection, freespeed,
  laneCapacity, oneway)`. El archivo no declara la unidad de `laneCapacity` ni
  cita la fuente de los valores.
- **[Zilske 2011]**: Zilske, M., Neumann, A. y Nagel, K. (2011). *OpenStreetMap
  for traffic simulation*. En *Proceedings of the 1st European State of the Map
  (SotM-EU 2011)*, Viena, pp. 126–134. Tabla 1, “Highway characteristics inside
  city boundaries” (p. 128).
  DOI [10.14279/depositonce-4679](https://doi.org/10.14279/depositonce-4679)
  (copia: [core.ac.uk](https://core.ac.uk/download/57709292.pdf)); licencia
  CC BY-NC 3.0 DE. Según el texto (p. 127), la capacidad por tipo de vía viene
  de FGSV (2009), *Handbuch für die Bemessung von Straßenverkehrsanlagen*. La
  tabla da “Capacity (veh/h)” y “Number of lanes” sin decir “por carril” ni “por
  sentido”; esa lectura sale de los campos `laneCapacity` y `lanesPerDirection`
  de MATSim, el software de los mismos autores.
- **[OSM lanes]**: OpenStreetMap Wiki,
  [Key:lanes](https://wiki.openstreetmap.org/wiki/Key:lanes), sección
  *Assumptions* (rev. 3119789, consultada el 21-11-2026).

El fixture `data/fixtures/capacidades.csv` es **sintético** y **no** sigue este
método: solo existe para pruebas.

### `dag` → `dag.csv` · fuente: **DSLIB, proyectos reales de obra** (`scripts/data/dslib_dag.py`; no se versiona)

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

**Dataset real: DSLIB.** Proyectos reales de la base empírica DSLIB/PSLIB:
Batselier, J. y Vanhoucke, M. (2015), *Construction and evaluation framework for
a real-life project database*, International Journal of Project Management
33(3), 697–710, [doi:10.1016/j.ijproman.2014.09.004](https://doi.org/10.1016/j.ijproman.2014.09.004).
El [repositorio](https://github.com/MarioVanhoucke/DSLIB-Dynamic-Scheduling-Empirical-Project-Library)
**no declara licencia**, así que **no se versionan** ni los Excel ni el
`dag.csv` derivado: `scripts/data/dslib_dag.py download` baja solo los Excel
necesarios a `data/raw/dslib/` y `build` escribe `data/large/dslib/<código>/`
(ambos ignorados por git). Se versionan el script, sus pruebas y esta cita.

| Proyecto | Uso | Tareas | Relaciones | Camino crítico |
|---|---|---:|---|---:|
| C2025-27 *Creación del pavimentado* (obra vial, en español) | demo | 127 | FS 109, SS 2 | 77 días |
| C2019-22 *BAM deelproject 1* (obra civil) | estrés | 1 419 | FS 1 369, SS 123, FF 37, SF 4; 143 con desfase | 443 días |

**Reglas de conversión de DSLIB** (decisión del equipo; generalizan la tabla
anterior a las cuatro relaciones de precedencia):

| DSLIB (hoja *Baseline Schedule*) | Aristas en `dag.csv` |
|---|---|
| tarea `T` (ID de DSLIB) con duración `d` | `2T → 2T+1` con `Peso = d` |
| `P` FS `T` (fin a inicio; `"5"` sin tipo es FS) | `fin(P) → inicio(T)` |
| `P` SS `T` (inicio a inicio) | `inicio(P) → inicio(T)` |
| `P` FF `T` (fin a fin) | `fin(P) → fin(T)` |
| `P` SF `T` (inicio a fin) | `inicio(P) → fin(T)` |
| desfase `+L` (p. ej. `12FS+1w 2d`) | `Peso = L` en la arista de la relación (sin desfase, 0) |
| dos relaciones entre los mismos eventos | una arista con el mayor peso (es la restricción que manda en el camino más largo) |
| inicio sin aristas de entrada / fin sin aristas de salida | `INICIO (0) → inicio(T)` / `fin(T) → FIN (1)`, peso 0 |
| fila de resumen (su WBS tiene hijas, p. ej. `1.2` si existe `1.2.1`) | no es tarea: se omite aunque traiga duración |

- **Unidades:** días laborables. DSLIB escribe `d`, `w` y `h`; el script usa
  `1w = 5d` y `1d = 8h`, verificados en los propios archivos (ver
  `docs/data-findings.md`).
- **Pesos cero y negativos:** el contrato ya admite ceros (hitos y relaciones
  sin desfase). Los desfases negativos darían pesos negativos, que `mode=critical`
  rechaza: el script se detiene con un error si encuentra uno. Los dos proyectos
  elegidos no tienen ninguno.
- **Límite:** son proyectos de Bélgica (C2019-22) y de Latinoamérica (C2025-27),
  no de Toluca. El camino crítico es de precedencias (CPM): no incluye recursos,
  calendarios ni restricciones de fecha, así que es una cota inferior de la
  duración del baseline de DSLIB (77 contra 90 días en C2025-27).

### `supplies` → `suministros.csv` · fuente: **catálogo de emergencia IFRC/ICRC** (`scripts/data/suministros.py`)

| Columna | Tipo | Unidad | Validación |
|---|---|---|---|
| `ID` | texto | — | no vacío, **único** |
| `Nombre` | texto UTF-8 | — | puede estar vacío |
| `Peso_Kg` | **entero** | kilogramos | > 0 (la programación dinámica indexa por peso) |
| `Valor` | real | utilidad o prioridad (sin unidad) | ≥ 0 |

Parámetro asociado: `capacity` (entero, kg). Fixture sintético:
`data/fixtures/suministros.csv`.

Datos reales en `data/suministros/` (15 artículos del Emergency Items Catalogue
de IFRC/ICRC, consultado el 2026-12-03): `ID` y `Nombre` son el código y la
descripción del catálogo; **`Peso_Kg` = peso de envío de la ficha redondeado
hacia arriba** al kg siguiente (el original queda en `suministros_fuente.csv`), y
**`Valor` = personas que cubre una unidad**, solo cuando la ficha lo dice
explícitamente, solo artículos que se entregan a personas, familias o a quien
las atiende y de 1 000 kg o menos. Las capacidades de la demo y de las pruebas (1 000, 8 000 y
16 000 kg) son las cargas de vehículos del mismo catálogo. Selección, excluidos,
citas y límites: `data/suministros/SOURCE.md` y `data/README.md`.

### `tsp_matrix` → `matriz_tsp.csv` · fuente: **OSM + INEGI DENUE** (`scripts/data/tsp_matrix.py`)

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

**Dataset real** (`data/tsp/hospitales_publicos_toluca/`, ODbL): recorrido de
abasto que sale de la Coordinación Municipal de Protección Civil y Bomberos de
Toluca (DENUE 2498804) y visita los 13 hospitales públicos (SCIAN 622112 y
622312) del área de la demo de OSM. Etiquetas = `ID` del DENUE; `puntos.csv`
trae nombre, clase, nodo de OSM y distancia de ajuste de cada una.

| Paso | Regla |
|---|---|
| Puntos | el origen (primera etiqueta) y las estaciones de `data/denue` de las clases elegidas dentro del rectángulo de la red; orden por `ID` (`scripts/data/tsp_points.json`) |
| Ajuste a la red | nodo más cercano (haversine) de la **componente fuertemente conexa** más grande de la red dirigida, para que toda pareja tenga ruta; la distancia de ajuste no se suma |
| Distancia | Dijkstra del nodo de `i` al de `j` sobre `calles.csv` respetando `Es_Un_Sentido`, en metros con 2 decimales |
| Simetría | no se fuerza: `d(i, j)` y `d(j, i)` difieren por las calles de un sentido (91 de 91 pares en el dataset real) |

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
| Dataset real | INEGI DENUE | `ID` → `ID`, `NOM_ESTAB` → `Nombre`, `LATITUD`/`LONGITUD` → `Latitud`/`Longitud`; `Tipo` según la clase SCIAN (`hospital`, `ambulancia`, `bomberos`). El script convierte de Latin-1 a UTF-8. Ver `data/README.md`. |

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

### `colonies` → `colonias.csv` · fuente: **INEGI DENUE** (`scripts/data/colonias.py`)

| Columna | Tipo | Unidad | Validación |
|---|---|---|---|
| `Colonia` | texto UTF-8 | — | no vacío, **único** (clave del árbol de búsqueda) |
| `Frecuencia` | real | consultas o incidentes por periodo | ≥ 0 |

Orden de claves: comparación de bytes UTF-8 (`std::string::operator<`).
Advertencia si todas las frecuencias son 0. Fixture sintético:
`data/fixtures/colonias.csv`.

**Dataset real** (`data/colonias/`): nombres de asentamiento (`NOMB_ASENT`) del
DENUE de Toluca y Metepec.

> **`Frecuencia` = número de establecimientos del DENUE en la colonia.** Es un
> **proxy de demanda** (dónde hay más actividad económica), **no** son
> incidentes ni búsquedas reales: no encontramos una fuente pública con
> incidentes o consultas por colonia para Toluca (los datos de incidencia
> que encontramos son por municipio).

| Paso | Regla |
|---|---|
| Nombre | espacios colapsados y mayúsculas; se conservan los acentos |
| Relleno | se excluyen `NINGUNO` y los nombres de solo dígitos; se cuentan en `SOURCE.md` |
| Acentos | dentro del **mismo municipio**, los nombres que solo difieren en acentos se fusionan en la grafía con más establecimientos (empate: la que tiene más letras acentuadas; luego la menor en bytes) y se suman |
| Clave | `Colonia (Municipio)`, porque hay nombres repetidos entre municipios (p. ej. `CENTRO (Metepec)` y `CENTRO (Toluca)`) |
| Orden de las filas | bytes UTF-8 de la clave, el mismo del ABB |

**Criterio de orden (acentos incluidos).** El orden por bytes UTF-8 es el orden
de los puntos de código Unicode, no el alfabético del español: una letra con
acento o la `Ñ` (bytes `0xC3 …`) va **después** de todas las letras sin acento
(`A`–`Z` son `0x41`–`0x5A`), y el espacio (`0x20`) y el paréntesis (`0x28`) van
antes que cualquier letra. Ejemplos reales del archivo:
`LUISA ISABEL CAMPOS DE JIMENEZ CANTU (Metepec)` < `LÁZARO CÁRDENAS (Toluca)`
(`U` < `Á`); `NIÑO PERDIDO (Toluca)` < `NIÑOS (Toluca)` (espacio < `S`);
`CENTRO (Toluca)` < `CENTRO COMERCIAL PATIO TOLUCA (Metepec)` (`(` < `C`). Se usa
ese orden porque es el que aplica `optimal_bst` al comparar claves.

| Conjunto | Carpeta | Colonias | Uso |
|---|---|---:|---|
| Demo | `data/colonias/demo/` | 352 | colonias cuya mediana de coordenadas de establecimientos cae en el área de la red de demo de OSM |
| Completo | `data/colonias/toluca_metepec/` | 937 | todas las de Toluca (672) y Metepec (265); estrés |

---

## Datos que debe conseguir Data & QA

| Archivo | Algoritmo | Fuente propuesta | Estado |
|---|---|---|---|
| `nodos.csv`, `calles.csv` | M2, M3 | OpenStreetMap (Overpass) → `scripts/data/osm_ingest.py` | **listo**: demo versionada en `data/osm/toluca_metepec_demo/`; estrés en `data/large/toluca_metepec_estres/` (se regenera) |
| `capacidades.csv` | `max_flow_edmonds_karp` | OSM: carriles × capacidad por carril por tipo de vía (HCM vía FHWA; valores por defecto de modelación de MATSim y Zilske et al. 2011) | **listo**: mismo script y mismas carpetas |
| `dag.csv` | `dag_shortest_path` | DSLIB (Batselier y Vanhoucke 2015): obra vial C2025-27 (demo) y BAM deelproject 1 (estrés) | **listo, sin versionar** (el repo de DSLIB no tiene licencia): `scripts/data/dslib_dag.py` → `data/large/dslib/` |
| `estaciones.csv` (demo) | `voronoi_locate` | derivado de `data/sample/nodos.csv` (nodos 7, 9, 14) | **listo**: `scripts/data/make_demo_stations.py` → `data/demo/` |
| `estaciones.csv` (real) | `voronoi_locate` | INEGI DENUE 11/2026 (hospitales, ambulancias y bomberos de Toluca y Metepec) | **listo**: `scripts/data/denue_ingest.py` → `data/denue/toluca_metepec/` (70 estaciones) |
| `suministros.csv` | `knapsack_01` | IFRC/ICRC Emergency Items Catalogue (fichas consultadas 2026-12-03); valor = personas cubiertas por unidad | **listo**: `scripts/data/suministros.py` → `data/suministros/` (15 artículos) |
| `matriz_tsp.csv` | `tsp_branch_and_bound` | Dijkstra sobre la red de OSM entre 14 puntos del DENUE (bomberos de Toluca + 13 hospitales públicos) | **listo**: `scripts/data/tsp_matrix.py` → `data/tsp/hospitales_publicos_toluca/` |
| `colonias.csv` | `optimal_bst` | DENUE: colonias (`NOMB_ASENT`) de Toluca y Metepec; frecuencia = establecimientos (proxy de demanda) | **listo**: `scripts/data/colonias.py` → `data/colonias/` (demo 352, completo 937) |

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
