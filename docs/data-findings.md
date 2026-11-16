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
