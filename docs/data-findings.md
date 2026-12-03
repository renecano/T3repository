# Hallazgos de los datos del profesor

- **Ubicación:** `data/sample/` (archivos originales, sin modificar).
- **Fecha de inspección:** 2026-11-16.
- **Reproducible con:** `python -I scripts/inspect_data.py` (solo lectura, streaming)
  y `urban_os validate --input data/sample` (cargadores del motor).

Integridad de los originales (SHA-256). Si cambian, este documento se vuelve a generar:

| Archivo | Bytes | SHA-256 |
|---|---:|---|
| `nodos.csv` | 586 | `56fa15f55f1b1bae8c2334f441c8e05858f44b73109d14e8708c2554849e570d` |
| `calles.csv` | 398 | `6a644a1e6315c1fa329644297f7d777e727be92cee62764be958503f5ceda419` |
| `traffic_logs.txt` | 1 000 000 | `1c555373c818d30cc45f9d3a0a3e546e7f89ba1c31d3a6db0c5a5c1a9d241649` |

Ningún archivo pesa más de 5 MB, así que **no hizo falta** generar una muestra
recortada.

---

## `nodos.csv`

| Propiedad | Valor |
|---|---|
| Codificación | UTF-8 válido, **sin BOM** |
| Fin de línea | **CRLF** (16 terminadores; la última línea también termina en CRLF) |
| Encabezado real | `ID,Latitud,Longitud,Nombre` |
| Filas de datos | **15** |
| Campos vacíos | ninguno |

| Columna | Tipo observado | Unidad | Rango / valores |
|---|---|---|---|
| `ID` | entero | — | 1…15, contiguos, sin duplicados |
| `Latitud` | real | grados decimales | 19.275 … 19.3 |
| `Longitud` | real | grados decimales | −99.665 … −99.64 |
| `Nombre` | texto | — | 15 nombres distintos; 2 con acentos: `Estación de Bomberos Sur` (ID 9), `Mercado Benito Juárez` (ID 11) |

Observaciones:

- No hay IDs, coordenadas ni nombres repetidos.
- El archivo no declara el datum. Las coordenadas corresponden al centro de
  Toluca, así que asumimos **WGS84**. Es una suposición.
- Varios nodos son servicios de emergencia: `Hospital General` (7),
  `Estación de Bomberos Sur` (9) y `Cruz Roja` (14). **Decisión del equipo:** se
  usan como estaciones de **demo y pruebas pequeñas** del Módulo 5, mediante un
  `estaciones.csv` derivado por script (`nodos.csv` no trae la columna `Tipo`).
  El dataset real de estaciones viene del DENUE (ver `docs/data-contracts.md`).

## `calles.csv`

| Propiedad | Valor |
|---|---|
| Codificación | ASCII (subconjunto de UTF-8), sin BOM |
| Fin de línea | **CRLF** (23 terminadores) |
| Encabezado real | `Origen_ID,Destino_ID,Distancia_Metros,Es_Un_Sentido` |
| Filas de datos | **22** |
| Campos vacíos | ninguno |

| Columna | Tipo observado | Unidad | Rango / valores |
|---|---|---|---|
| `Origen_ID` | entero | — | IDs de `nodos.csv` |
| `Destino_ID` | entero | — | IDs de `nodos.csv` |
| `Distancia_Metros` | entero (se acepta real) | metros | 250 … 2200; suma total 23 100 m |
| `Es_Un_Sentido` | booleano | — | **solo `True` (7 filas) y `False` (15 filas)**, con mayúscula inicial |

Nota: la columna de sentido se llama **`Es_Un_Sentido`**, no `Sentido`.

Verificaciones:

| Verificación | Resultado |
|---|---|
| Distancias nulas o negativas | ninguna |
| Lazos (origen = destino) | ninguno |
| Filas (origen, destino) repetidas exactas | ninguna |
| Referencias a nodos inexistentes | ninguna |
| Nodos aislados (sin ninguna calle) | ninguno |
| Componentes conexas (ignorando sentido) | **1** (los 15 nodos) |
| Arcos dirigidos (`True` = 1 arco, `False` = 2) | 37 |
| Fuertemente conexo con esa interpretación | **sí** |
| ¿Es un DAG? | **no**: tiene ciclos dirigidos |
| ¿El subgrafo de calles de un sentido es un DAG? | **no**: `1→7` y `7→1` forman un ciclo |

### Hallazgo: el par 1 ↔ 7

| Línea | Fila | Lectura |
|---:|---|---|
| 9 | `1,7,900,True` | un sentido 1 → 7, 900 m |
| 23 | `7,1,950,True` | un sentido 7 → 1, 950 m |

No es un duplicado: son dos calles de un sentido opuestas con **distancias
distintas**. Efectos por algoritmo:

- **Dijkstra:** correcto tal cual (dos arcos dirigidos con su propio peso).
- **Kruskal:** el grafo no dirigido tiene dos aristas paralelas entre 1 y 7
  (900 m y 950 m). Kruskal se queda de forma natural con la de 900 m.
- **Validación del motor:** no genera advertencia, porque los arcos dirigidos
  1→7 y 7→1 son distintos.

### Interpretación de `Es_Un_Sentido` — SUPUESTO

**SUPUESTO pendiente de confirmar con el profesor:** `True` = solo
`Origen_ID → Destino_ID`; `False` = doble sentido con la misma distancia. Es la
lectura natural del nombre de la columna, pero el enunciado no lo especifica.
Los números de arriba (37 arcos dirigidos, fuertemente conexo) dependen de este
supuesto.

## `traffic_logs.txt`

| Propiedad | Valor |
|---|---|
| Tamaño | 1 000 000 bytes (0.954 MiB) |
| Estructura | una sola línea, **sin** fin de línea |
| Alfabeto y frecuencias | `V` 600 245 · `A` 199 728 · `R` 149 777 · `B` 50 248 · `C` **2** |

Las dos `C` están en los bytes 800 002 y 800 006, dentro del patrón
`…ABCBABCBA…`, un palíndromo. Casi seguro es un patrón plantado para el
Módulo 1 (cadenas).

**No se usa:** el equipo descartó el Módulo 1. Está en `.gitignore`
(`/data/sample/traffic_logs.txt`) y no se versiona.

---

## Implicaciones para el diseño

| Hallazgo | Consecuencia | Dónde se resolvió |
|---|---|---|
| CRLF en ambos CSV | El lector acepta CRLF, LF y CR; `.gitattributes` marca `data/**` como `-text` para no convertir los originales | `src/core/csv.cpp`, `.gitattributes` |
| Nombres con acentos (UTF-8) | El lector conserva UTF-8 y los cargadores rechazan texto que no sea UTF-8 válido (p. ej. Latin-1 del DENUE) | `src/core/loaders.cpp` |
| `Es_Un_Sentido` = `True`/`False` | Se aceptan `true/false/1/0` sin distinguir mayúsculas | `parse_bool` |
| `calles.csv` no es un DAG | `dag_shortest_path` usa `dag.csv`: dependencias de obras públicas convertidas a aristas | `docs/data-contracts.md` |
| `calles.csv` no trae capacidades | `max_flow_edmonds_karp` usa `capacidades.csv`, derivado de OSM (carriles × capacidad por carril, HCM) | `docs/data-contracts.md` |
| Nodos 7, 9 y 14 son servicios de emergencia | Estaciones de demo del M5 derivadas de `nodos.csv`; DENUE para el dataset real | `docs/data-contracts.md` |
| Datos de M4 y M5 inexistentes | Contratos definidos; solo hay fixtures **sintéticos** para pruebas | `data/fixtures/` |
| IDs pequeños y contiguos aquí, pero en OSM no | `NodeId` de 64 bits; cada algoritmo mapea a índices densos | `docs/architecture.md` |

## Validación con el motor

```
$ urban_os validate --input data/sample
Validando datos en 'data/sample' según docs/data-contracts.md
  [ok]    nodes: data/sample/nodos.csv (15 filas)
  [ok]    streets: data/sample/calles.csv (22 filas)
  [--]    capacities: capacidades.csv no encontrado
  [--]    dag: dag.csv no encontrado
  [--]    supplies: suministros.csv no encontrado
  [--]    tsp_matrix: matriz_tsp.csv no encontrado
  [--]    stations: estaciones.csv no encontrado
  [--]    colonies: colonias.csv no encontrado
  [ok]    referencias streets -> nodes
Resultado: datos válidos.
```

Las pruebas `LoadersSample.*` de `tests/core/loaders_test.cpp` fijan estos
hallazgos (15 nodos, 22 calles, 7 de un sentido, sin advertencias), así que
cualquier cambio en los originales rompe el CI.

---

## Red vial de OpenStreetMap (`data/osm-ingest`)

Generada con `scripts/data/osm_ingest.py`. Los conteos salen de los `SOURCE.md`
de cada dataset (instantáneas `osm_base` 2026-12-02T23:52:02Z para el demo y
2026-12-02T23:53:04Z para el de estrés); el método está en `data/README.md`.

| Hallazgo | Demo (`data/osm/toluca_metepec_demo`) | Estrés (`data/large/toluca_metepec_estres`) |
|---|---:|---:|
| Tramos `trunk` con semáforo (fila de arteria, 855 veh/h por carril) | 20 | 27 |
| Tramos `trunk` sin semáforo (2 200 veh/h por carril o fórmula de `maxspeed`) | 342 | 678 |
| Vías descartadas por `access=private` | 1 034 | 4 919 |
| Arcos con carriles por defecto (sin `lanes` útil) | 14 308 de 20 072 | 147 523 de 168 924 |
| Componentes débilmente conexas antes de filtrar | 22 | 109 |
| Tramos fuera de la componente principal (descartados) | 85 | 262 |
| Tramos partidos por lazo o por ser paralelos | 4 | 138 |
| Tramos duplicados de dos nodos (descartados) | 0 | 19 |

Consecuencias:

- **Semáforos:** solo 27 de 705 tramos `trunk` del área de estrés tienen un
  semáforo mapeado. La regla de la tabla de capacidades depende de que OSM los
  tenga; un semáforo que falte deja el tramo con 2 200 veh/h por carril
  (límite documentado en `docs/data-contracts.md`).
- **Carriles:** el 87 % de los arcos del área de estrés usa los carriles por
  defecto del tipo de vía. La capacidad de esos arcos depende de la tabla, no de
  una medición de la calle.
- **Calles privadas:** las 4 919 vías `access=private` no están en el grafo. Una
  ruta de emergencia que entre a un fraccionamiento cerrado no aparece.

---

## DENUE de INEGI (`data/denue-ingest`)

Edición 11_2026 del Estado de México (`metadatos_denue.txt`: *Modified*
2026-11-25), dos archivos: `denue_15_1_csv.zip` y `denue_15_2_csv.zip`, con
821 567 establecimientos en total. Conteos de `data/denue/toluca_metepec/SOURCE.md`.

| Hallazgo | Evidencia | Consecuencia |
|---|---|---|
| El CSV no es UTF-8 | el byte `0xE9` (“é” en Latin-1) aparece en la primera línea con acento; ningún carácter en 0x80–0x9F, así que Latin-1 y Windows-1252 dan el mismo texto | el script lee Latin-1 y escribe UTF-8; cuenta los caracteres C1 por si una edición futura cambia |
| El diccionario dice SCIAN 2018, pero los códigos son SCIAN 2023 | `denue_diccionario_de_datos.csv`: “versión 2018”; el CSV trae 931411 (251 filas) y 931412 (1 042), que no existen en 2018 (eran 931410, ausente del CSV), y 811112 con su nombre de 2023 | los códigos se verificaron contra el SCIAN México 2023; los de salud no cambiaron entre ediciones (tabla comparativa de INEGI) |
| Bomberos sin clase propia | 931412 incluye cuerpos de bomberos, policía, tránsito y readaptación | en Toluca y Metepec hay 107 establecimientos 931412; 5 tienen “bomber” en el nombre y se usan, 102 se descartan |
| Tres negocios con “bomber” en el nombre son de otra clase | lencería, cerveza y acceso a computadoras | la regla exige clase **y** nombre, así que no entran |
| Sin hospitales psiquiátricos | 0 filas de 622211 y 622212 en los dos municipios | el tipo `hospital` solo trae generales y de otras especialidades |
| Coordenadas válidas y sobre la red | 70 de 70; a 32 m (mediana) y 191 m (máximo) del nodo más cercano de la red de OSM de estrés | se pueden usar con `voronoi_locate` y, más adelante, unir a la red vial |

---

## Matriz del TSP real (`data/tsp-matrix`)

Conteos de `data/tsp/hospitales_publicos_toluca/SOURCE.md`.

| Hallazgo | Evidencia | Consecuencia |
|---|---|---|
| La red de demo no es fuertemente conexa | 9 360 de 9 543 nodos en la componente fuertemente conexa más grande; desde los otros 183 no se puede ir y volver a todo el resto respetando los sentidos (no se revisó la causa de cada uno) | los puntos se ajustan solo a nodos de esa componente, así toda pareja tiene ruta |
| La matriz es asimétrica en todos los pares | 91 de 91 pares con ida distinta de la vuelta | `urban_os validate` lo advierte (válido por contrato); la cota del TSP no supone simetría y se verificó contra enumeración completa (13! rutas) |
| El establecimiento puede quedar lejos de la calle | ajuste máximo 191.3 m (CLINICA DE CONSULTA EXTERNA LAZARO CARDENAS), mediana 27.1 m | la distancia de ajuste se reporta en `puntos.csv` y no se suma a la matriz |

---

## Colonias del DENUE (`data/colonias`)

Conteos de `data/colonias/toluca_metepec/SOURCE.md` (DENUE 11_2026, Toluca y Metepec).

| Hallazgo | Evidencia | Consecuencia |
|---|---|---|
| Mismo asentamiento escrito con y sin acentos | 26 grupos dentro del mismo municipio, p. ej. `SAN JERONIMO CHICAHUALCO` (1 203 establecimientos) y `SAN JERÓNIMO CHICAHUALCO` (3) en Metepec; `CUAUHTÉMOC` (332) y `CUAUHTEMOC` (7) en Toluca | se fusionan en la grafía con más establecimientos (decisión del equipo); la lista completa de los 26 grupos está en `SOURCE.md` |
| Nombres de relleno | `NINGUNO`: 28 establecimientos en Toluca y 4 en Metepec; `2` (tipo `SECCION`): 4 en Toluca | se excluyen y se cuentan |
| Nombres repetidos entre municipios | 26 nombres normalizados aparecen en Toluca y en Metepec (p. ej. `CENTRO`, `SAN SEBASTIAN`) | clave `Colonia (Municipio)` |
| Un asentamiento con varios tipos | 244 nombres normalizados aparecen con más de un `TIPO_ASENT` (p. ej. `SANTIAGO MILTEPEC`: COLONIA, EJIDO, FRACCIONAMIENTO, MANZANA, PUEBLO) | se agrupan por nombre; los tipos quedan en `colonias_fuente.csv` |
| Frecuencias muy desiguales | de 1 a 2 261 establecimientos (mediana 5) | el ABB óptimo se aleja del balanceado: en la demo, 5.03 comparaciones esperadas contra 7.85 |

---

## Proyectos de DSLIB (`data/dag-dslib`)

Revisión de integración del 2 de diciembre de 2026 sobre los Excel de DSLIB v3.4
(no versionados; ver `data/README.md`).

| Hallazgo | Evidencia | Consecuencia |
|---|---|---|
| Las filas de resumen pueden traer duración | en C2019-22 la fila `Project` dice 1 203 días; en C2025-27 las de resumen van vacías | se detectan por la WBS (una fila con hijas es resumen), no por la duración vacía; 52 y 214 filas excluidas, y quedan 127 y 1 419 tareas, las mismas que reporta la hoja de análisis de DSLIB |
| 1 día = 8 horas | en C2019-22, las 1 554 filas con duración en días tienen en la hoja *Risk Analysis* exactamente 8 h por día | `h` se convierte a `1/8` de día (13 duraciones del tipo `5d 4h`) |
| 1 semana = 5 días laborables | en las fechas del baseline de C2019-22, una relación FS con desfase `2w`, `3w`, `2w 1d` o `4w 1d` deja 11, 16, 12 y 22 días laborables entre el fin de la predecesora y el inicio de la sucesora (desfase + 1), cuando esa relación es la que manda | `w` = 5 días |
| El camino crítico es menor que la duración del baseline | C2025-27: 77 contra 90 días; C2019-22: 443 contra 1 203 | el baseline de DSLIB incluye recursos y restricciones de fecha que no están en las precedencias. En C2025-27 el baseline cumple todas las relaciones y ninguna tarea empieza antes que en el CPM. En C2019-22, 24 relaciones aparecen incumplidas por 1 día al contar días hábiles de lunes a viernes sin feriados (calendario no modelado). Se documenta como límite |
| Sin desfases negativos en los proyectos elegidos | 0 en C2025-27 y en C2019-22 (C2025-02 *Urban Road* sí tiene 5) | no hace falta cambiar el contrato; el script se detiene si encuentra uno |
