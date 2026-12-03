# Urban OS — Reporte técnico

**Motor algorítmico para una Smart City**
TC2038 Análisis y Diseño de Algoritmos Avanzados · Tecnológico de Monterrey, Campus Toluca · Equipo T3
Repositorio: [`renecano/T3repository`](https://github.com/renecano/T3repository) (público). Hasta el 1 de diciembre de 2026: [`retotc20382026/T3repository`](https://github.com/retotc20382026/T3repository) (privado); ver la sección 8.5.

> **Versión final, 3 de diciembre de 2026.** Los 8 algoritmos están implementados e integrados y la demo corre con datos reales. Los tiempos salen de `benchmarks.csv` (tablas generadas por `scripts/bench.py`), los resultados de la demo de `scripts/demo.py` y los conteos de pruebas de `ctest`; cualquier otro dato cita su fuente (`docs/data-findings.md`, `SOURCE.md` de cada dataset, PRs).

---

## Índice

1. [Resumen ejecutivo](#1-resumen-ejecutivo)
2. [Problema y alcance](#2-problema-y-alcance)
3. [Equipo y roles](#3-equipo-y-roles)
4. [Arquitectura del motor](#4-arquitectura-del-motor)
5. [Ingesta de datos](#5-ingesta-de-datos)
6. [Módulos y análisis asintótico](#6-módulos-y-análisis-asintótico)
7. [Instrucciones de ejecución](#7-instrucciones-de-ejecución)
8. [Calidad: pruebas, CI y flujo de Git](#8-calidad-pruebas-ci-y-flujo-de-git)
9. [Pruebas de estrés (QA)](#9-pruebas-de-estrés-qa)
10. [Supuestos, límites y riesgos](#10-supuestos-límites-y-riesgos)
11. [Siguientes pasos](#11-siguientes-pasos)
12. [Referencias](#12-referencias)

---

## 1. Resumen ejecutivo

Urban OS es el núcleo algorítmico de una ciudad inteligente, implementado como **aplicación de consola en C++17** (Opción A del reto). Lee datasets externos en CSV, ofrece un menú de texto y un modo no interactivo, ejecuta el algoritmo elegido y exporta la solución y los tiempos medidos a archivos de salida.

El equipo eligió los módulos **2 (Ruteo de emergencias), 3 (Infraestructura y evacuación), 4 (Logística operativa) y 5 (Sectorización)**. Todas las estructuras de datos y algoritmos se programan desde cero, sin librerías que resuelvan el problema.

**Estado al corte:**

| Indicador | Valor |
|---|---|
| Algoritmos implementados | 8 de 8 (Módulos 2, 3, 4 y 5 completos) + estructura de grafo compartida |
| Datos de la demo | 8 de 8 algoritmos con datos reales: OpenStreetMap, INEGI DENUE, catálogo IFRC/ICRC y DSLIB (sección 8.6) |
| Pruebas automatizadas | 313 / 313 pasan (`ctest`, Release) |
| Jobs de CI en cada PR | 5: `build-test (linux-gcc)`, `build-test (linux-clang)`, `build-test (windows-msvc)`, `sanitizers (asan-ubsan)`, `format (clang-format)` |
| PRs | 16 en el repo anterior (ninguno abierto al migrar) y 23 en el actual, del #1 al #23, con esta versión final (fuente: GitHub, `gh pr list`; sección 8.4) |
| Warnings de compilación | 0 (`-Wall -Wextra -Wpedantic`, `/W4`) |

---

## 2. Problema y alcance

### 2.1 Planteamiento

La ciudad necesita un motor central que procese grandes volúmenes de datos urbanos para apoyar decisiones operativas: rutas de ambulancias, tendido de fibra óptica, evacuaciones, carga de camiones de rescate, rutas de recolección y jurisdicción de estaciones de emergencia. Por restricciones de tiempo y presupuesto, se implementan exactamente 4 de los 5 módulos disponibles.

### 2.2 Módulos elegidos

| Módulo | Algoritmos | Problema urbano | Dataset real |
|---|---|---|---|
| M2 Ruteo de emergencias | Dijkstra con min-heap; camino crítico en DAG | Ruta más corta para ambulancias; calendario de obras públicas | Red vial de OSM (Toluca y Metepec); proyectos de obra de DSLIB |
| M3 Infraestructura y evacuación | Kruskal + Union-Find; Edmonds-Karp | Fibra óptica al menor costo; capacidad máxima de evacuación | Red vial de OSM; capacidades por carril HCM/MATSim sobre OSM |
| M4 Logística operativa | Mochila 0/1 (DP); TSP con ramificación y poda | Carga de camiones de rescate; ruta de recolección de valores | Catálogo IFRC/ICRC; matriz por calle (OSM) entre bomberos y hospitales públicos del DENUE |
| M5 Sectorización | Voronoi por vecino más cercano; ABB óptimo (Gilbert y Moore) | Estación responsable de una emergencia; búsqueda de colonias | Estaciones y colonias del INEGI DENUE |

### 2.3 Justificación

Los cuatro módulos operan sobre decisiones críticas de la ciudad y, juntos, cubren todo el espectro de complejidad del curso:

- **Polinomial en grafos:** Dijkstra O((V+E) log V), DAG O(V+E), Kruskal O(E log E), Edmonds-Karp O(V·E²).
- **Pseudo-polinomial:** mochila 0/1 O(n·W).
- **Exponencial controlada con poda:** TSP con ramificación y poda.
- **Geometría y DP estructural:** Voronoi por vecino más cercano y ABB óptimo O(n³).

Descartamos el Módulo 1 (cadenas) por tres razones: (1) sus algoritmos —Trie O(L) por consulta, KMP O(n + m), Manacher O(n)— son lineales o casi lineales y no aportan una clase de complejidad que los otros módulos no cubran; (2) su impacto es analítico (registros históricos y autocompletado), mientras que los otros cuatro toman decisiones operativas durante una emergencia; (3) requería una fuente de datos propia, mientras que M2, M3, M4 y M5 comparten la red vial de OpenStreetMap y el DENUE con una sola ingesta.

---

## 3. Equipo y roles

| Integrante | Rol | Responsabilidad |
|---|---|---|
| René Cano | Integration Architect | Repositorio, revisión y fusión de PRs, arquitectura EPS, núcleo de ingesta, CLI, CI, reporte técnico |
| Vanessa Hermosillo | Lead Algorithm Engineer — Core 1 | Estructura de grafo; M2 (Dijkstra, DAG) y M3 (Kruskal, Edmonds-Karp) |
| Yael `[apellido]` | Lead Algorithm Engineer — Core 2 | M4 (mochila, TSP) y M5 (Voronoi, ABB óptimo) |
| Alberto Guillen | Data & QA Engineer | Datasets (demo, sintéticos, OSM, DENUE), casos de prueba, pruebas de estrés |

---

## 4. Arquitectura del motor

### 4.1 Capas

El código se divide en tres librerías con dependencias en un solo sentido (de arriba hacia abajo):

| Capa | Contenido |
|---|---|
| `urban_cli` | Menú interactivo, comandos `list`, `run` y `validate`, parseo de argumentos |
| `urban_modules` | Un archivo por algoritmo, agrupados por módulo; cada módulo se inscribe con `register_<módulo>(Registry&)` |
| `urban_core` | Lector CSV por streaming, escritor JSON, cargadores con validación, timer, `Result` y su exportación (`result.cpp`: JSON por corrida y `benchmarks.csv`), registro de algoritmos, tope de memoria |

**Decisión clave — registro de algoritmos.** El menú se construye leyendo el registro, no a mano. Agregar un algoritmo implica tocar solo el archivo de su módulo y nunca `main.cpp`. Eso permite que los ingenieros trabajen en paralelo sin conflictos de merge, y que el CLI se actualice solo cuando entra un algoritmo nuevo.

### 4.2 Flujo EPS general

```mermaid
flowchart TD
    A["Archivos de entrada<br/>CSV: muestra, demo, OSM, DENUE"] --> B["Cargadores (urban_core)<br/>streaming + validación de contrato"]
    B --> C["Estructuras en RAM<br/>grafo, tablas, puntos"]
    C --> D["Algoritmo elegido (urban_modules)<br/>vía registro"]
    D --> E["Timer<br/>N repeticiones: mediana, mín, máx"]
    E --> F["Result"]
    F --> G["output/#lt;algoritmo#gt;_#lt;timestamp#gt;.json"]
    F --> H["output/benchmarks.csv (acumulativo)"]
```

Los diagramas EPS por algoritmo están en `docs/eps.md`.

### 4.3 Decisiones de diseño

| Decisión | Motivo |
|---|---|
| Sin dependencias externas en el motor | El reto exige programar desde cero; GoogleTest solo se usa en pruebas |
| Lectura por streaming | Un archivo de OSM no se carga completo a un string; memoria proporcional a una línea |
| Mapeo de IDs externos a índices | Los IDs de OSM son grandes y dispersos; internamente se usan índices `0..V-1` |
| Salidas atómicas | El JSON se escribe en archivo temporal y se renombra; una corrida interrumpida no deja archivos corruptos |
| Códigos de salida distintos por tipo de error | Permite que scripts de QA y el CI distingan "no implementado", "dato inválido", "error del algoritmo", etc. |

---

## 5. Ingesta de datos

### 5.1 Fuentes

| Dataset | Origen | Uso | Estado |
|---|---|---|---|
| `data/sample/nodos.csv`, `calles.csv` | Profesor (Canvas) | Pruebas y demo de M2/M3 | Integrado, sin modificar |
| `data/demo/estaciones.csv` | Derivado por script de `nodos.csv` (nodos 7, 9, 14) | Demo de M5 | Integrado (PR #6) |
| Generador sintético 10³–10⁶ | Script determinista | Medir escalamiento | Integrado (PR #5) |
| `data/fixtures/` | Sintéticos, marcados como tales | Solo pruebas unitarias | Integrado |
| Red vial real (`data/osm/`, estrés en `data/large/`) | OpenStreetMap / Overpass | Demo y estrés de M2/M3 | Integrado (PR #12 del repo actual) |
| Estaciones reales (`data/denue/`) | INEGI DENUE | Demo y estrés de M5 | Integrado (PR #13) |
| Capacidad por carril | HCM vía FHWA, MATSim | Capacidades de Edmonds-Karp | Integrado (PR #8) |
| Matriz del TSP (`data/tsp/`) | OSM + DENUE, distancias de `urban_os run dijkstra` | Demo de M4 | Integrado (PR #14 y #20) |
| Colonias (`data/colonias/`) | INEGI DENUE | Demo de M5 | Integrado (PR #15) |
| DAG de obras (`data/large/dslib/`) | DSLIB (Batselier y Vanhoucke 2015) | Demo de M2 | Integrado, sin versionar (PR #16) |
| Suministros (`data/suministros/`) | Catálogo IFRC/ICRC | Demo de M4 | Integrado (PR #17) |

Los datasets masivos quedan fuera de Git (`.gitignore`); se descargan con los scripts de `scripts/` y su procedencia se documenta en `data/raw/README.md`.

### 5.2 Hallazgos en los datos de muestra

- `nodos.csv`: 15 nodos, IDs 1–15, sin duplicados (fuente: `docs/data-findings.md`).
- `calles.csv`: 22 aristas; la columna se llama `Es_Un_Sentido` (no `Sentido`), con 7 `True` y 15 `False`. Sin distancias ≤ 0, sin referencias rotas ni nodos aislados; una sola componente conexa (fuente: `docs/data-findings.md`).
- El par 1↔7 son dos calles de un sentido opuestas con distancias distintas (900 m y 950 m), no un duplicado (fuente: `docs/data-findings.md`, líneas 9 y 23 de `calles.csv`).
- El grafo contiene ciclos (no sirve como DAG) y no trae capacidades (no sirve directo para flujo máximo) (fuente: `docs/data-findings.md`).

Detalle completo en `docs/data-findings.md`, generado con `scripts/inspect_data.py`; contratos de cada archivo en `docs/data-contracts.md`.

### 5.3 Regla de ingesta

Ningún grafo, arreglo o coordenada está escrito en el código fuente. Todo se lee de archivos externos y se valida contra su contrato antes de ejecutar un algoritmo (`urban_os validate` revisa un directorio completo sin correr nada).

---

## 6. Módulos y análisis asintótico

Notación: V = vértices, E = aristas, n = elementos, W = capacidad de la mochila, S = estaciones.

### 6.0 Estructura de grafo compartida — Vanessa Hermosillo · ✅ fusionada (PR #2)

- Lista de adyacencia con mapeo de IDs externos a índices internos.
- Soporta aristas dirigidas y no dirigidas según `Es_Un_Sentido`, pesos y capacidades.
- **Espacio:** O(V + E).
- **Construcción:** O(V + E) esperado. El mapeo de IDs usa `std::unordered_map`, cuyas búsquedas e inserciones son O(1) en promedio pero O(V) en el peor caso (todas las llaves en la misma cubeta). En el peor caso la construcción es O(V · (V + E)) (`include/urban/modules/graph.hpp:12`).
- En revisión se detectó y corrigió que IDs duplicados corrompían el mapeo, y que la versión inicial no soportaba DAG ni capacidades.

### 6.1 M2 — Dijkstra con min-heap · Vanessa Hermosillo · ✅ implementado (PR #3)

| | |
|---|---|
| Entrada | Grafo de calles (`nodos.csv`, `calles.csv`), `--param origin=<ID>`, `--param destination=<ID>` |
| Proceso | Min-heap propio; se extrae el vértice de menor distancia tentativa y se relajan sus aristas salientes |
| Salida | IDs del camino más corto en orden y costo total |
| Tiempo | O((V + E) log V) |
| Espacio | O(V + E): grafo O(V + E), distancias y predecesores O(V), heap **O(E)** (`src/modules/routing/dijkstra.cpp:29`) |

**Por qué el heap es O(E):** con inserción perezosa, cuando una distancia mejora se mete una entrada nueva en lugar de actualizar la existente (el heap no tiene *decrease-key*), y las entradas viejas se descartan al sacarlas. Hay a lo más una relajación exitosa por flecha, así que el heap llega a E + 1 entradas, no a V. El tiempo sigue siendo O((V + E) log V) porque, sin aristas paralelas, E ≤ V² y cada operación del heap cuesta O(log E) ≤ O(2 log V).

**Con datos reales** (fuente: la demo, sección 8.6, y las tablas generadas de la sección 9.3): en la demo, de los bomberos de Toluca (DENUE 2498804) al hospital público más cercano por calle (DENUE 2415880) son 927.53 m por 10 esquinas de la red de OSM. En la 9.3, la mediana por par es 1.711 ms en la red de demo (9 543 esquinas) y 13.447 ms en la de estrés (75 105). En el recorrido completo, el tiempo crece 8.90× de una red a otra contra 9.18× de (V + E) log V, y Dijkstra con heap es 28× (demo) y 188× (estrés) más rápido que el mínimo por búsqueda lineal, O(V²). Datos sintéticos de 10³ a 10⁵ nodos: sección 9.2.

### 6.2 M2 — Camino crítico en DAG · Vanessa Hermosillo · ✅ implementado (PR #8)

| | |
|---|---|
| Entrada | DAG de obras públicas en formato de aristas (`dag.csv`, peso = duración en días), `--param source=<ID>`, `--param target=<ID>` (opcional), `--param mode=shortest\|critical` |
| Proceso | Orden topológico (Kahn) + relajación de aristas en ese orden; detección de ciclos obligatoria (el error nombra un vértice del ciclo y el ciclo completo) |
| Salida | Con `target`: costo y camino. Sin `target`: costo y predecesor de cada vértice alcanzable |
| Tiempo | O(V + E) |
| Espacio | O(V + E) |

**Con datos reales** (fuente: la demo, sección 8.6, y las tablas generadas de la sección 9.3): en la demo, el camino crítico del proyecto de obra C2025-27 de DSLIB (*Creación del pavimentado*) dura 77 días laborables, con 79 eventos en el camino. En la 9.3 tarda 0.037 ms (256 vértices) y 0.276 ms en C2019-22 (2 840 vértices): crece 7.53× contra 11.72× de V + E. DSLIB no se versiona (sección 10.1): sin descargarlo, la demo usa el DAG sintético.

**Hallazgo en revisión:** sin nodo destino, la primera versión guardaba el camino completo de cada vértice, lo que hace crecer la memoria como O(V²). Con 20 000 vértices agotó la RAM de una laptop de 8 GB (fuente: revisión del PR #8). Se corrigió en el mismo PR: sin destino se reporta costo y predecesor por vértice, lo que regresa la salida a O(V) y el espacio total a O(V + E). Ver sección 10.3.

### 6.3 M3 — Kruskal + Union-Find · Vanessa Hermosillo · ✅ implementado (PR #13)

| | |
|---|---|
| Entrada | Grafo de calles (`nodos.csv`, `calles.csv`) tratado como no dirigido (ignora `Es_Un_Sentido`); sin parámetros |
| Proceso | Ordenar aristas por costo y agregarlas si no forman ciclo (Union-Find con compresión de caminos y unión por rango) |
| Salida | Aristas del MST y presupuesto total en metros; si la red no es conexa, el bosque de expansión mínima y sus componentes |
| Tiempo | O(E log E) por el ordenamiento (`std::stable_sort`); las operaciones de Union-Find son O(α(V)) amortizado |
| Espacio | O(V + E) |

Con los datos del profesor: presupuesto de 11 550 m con 14 calles y 8 descartadas, una componente (fuente: PR #13, confirmado con un Kruskal independiente sobre `calles.csv` en la revisión).

**Con datos reales** (fuente: la demo, sección 8.6, y las tablas generadas de la sección 9.3): la red de demo de OSM es conexa, así que el resultado es un árbol, no un bosque: 533 765.15 m con 9 542 calles y una componente. En la 9.3 tarda 2.985 ms en la red de demo y 25.559 ms en la de estrés (8.56× contra 8.73× de E log E), con un pico de 71.9 MB, el mayor de la campaña.

### 6.4 M3 — Flujo máximo (Edmonds-Karp) · Vanessa Hermosillo · ✅ implementado (PR #15)

| | |
|---|---|
| Entrada | Red de capacidades (`nodos.csv`, `capacidades.csv`: arcos dirigidos en vehículos/hora), `--param source=<ID>`, `--param sink=<ID>` |
| Proceso | BFS para encontrar caminos aumentantes en el grafo residual hasta agotarlos |
| Salida | Flujo máximo (vehículos/hora), flujo por arco y corte mínimo (su capacidad es igual al flujo máximo) |
| Tiempo | O(V · E²) en el peor caso: O(V · E) aumentos y cada BFS cuesta O(V + E) |
| Espacio | O(V + E) para la red residual (un arco inverso por arco) |

Con `data/sample` + `data/fixtures/capacidades.csv` (sintético), 1→9 = 2 100 veh/h; coincide con un Edmonds-Karp independiente en Python en cinco parejas (fuente: revisión del PR #15).

**Con datos reales** (fuente: la demo, sección 8.6, y las tablas generadas de la sección 9.3): en la demo, del centro de Toluca (Plaza de los Mártires) a la salida hacia la autopista México–Toluca (Paseo Tollocan, MEX 15), con capacidades de OSM y de la tabla HCM/MATSim: 4 275 veh/h, igual al corte mínimo, de 2 arcos. El corte son las dos calles que salen de la fuente, así que el cuello de botella está en el origen. En la 9.3 la mediana es 2.567 ms en la red de demo y 21.560 ms en la de estrés, con 1 a 5 caminos aumentantes por par: el tiempo lo domina armar la red residual, O(V + E), y no la cota O(V · E²).

### 6.5 M4 — Mochila 0/1 · Yael · ✅ implementado (PR #4)

| | |
|---|---|
| Entrada | Suministros (`suministros.csv`: peso entero > 0 en kg y valor ≥ 0) y `--param capacity=<kg>` |
| Proceso | Tabla de programación dinámica de (n + 1) × (W + 1): la fila i solo consulta la fila i − 1, así cada suministro se usa a lo más una vez. La reconstrucción recorre la tabla hacia atrás y, en empate, conserva la solución sin el artículo |
| Salida | Valor máximo, peso usado e IDs de los suministros elegidos |
| Tiempo | O(n · W): cada celda se calcula en O(1); la reconstrucción visita n filas (`src/modules/logistics/knapsack_01.cpp:7`) |
| Espacio | O(n · W): se guarda la tabla completa para reconstruir la selección (O(W) bastaría si solo se pidiera el valor) |

Es **pseudo-polinomial**: W es el valor numérico de la capacidad, no el tamaño de la entrada, así que la tabla crece con los kilogramos. Por eso la memoria se controla en dos niveles: una capacidad ≤ 0 termina con código 2; una tabla que no se puede representar termina con código 7 antes de reservar (`knapsack_01.cpp:33`); y una tabla representable pero mayor que el tope de memoria también termina con código 7. En la revisión, `capacity=100000000` y `capacity=2000000000` con `--max-memory-mb 512` terminaron con "memoria insuficiente" sin afectar al sistema (fuente: revisión del PR #4).

Con `data/fixtures/suministros.csv` (sintético) y capacidad 50: valor 225 con 49 kg y 6 suministros (S01, S02, S03, S05, S06, S08). Coincide con una enumeración de todos los subconjuntos en 120 instancias aleatorias de 1 a 14 suministros, con valores fraccionarios y empates (fuente: revisión del PR #4).

**Con datos reales** (fuente: la demo, sección 8.6, y las tablas generadas de la sección 9.3): en la demo, con los 15 artículos del catálogo IFRC/ICRC y la carga de la pick-up (1 000 kg), el valor máximo es 14 690 personas cubiertas con 945 kg. En la 9.3 tarda 0.0087 ms con 1 000 kg, 0.063 ms con 8 000 y 0.107 ms con 16 000: crece 7.18× y 1.72× contra 8.00× y 2.00× de n · W.

### 6.6 M4 — TSP con ramificación y poda · Yael · ✅ implementado (PR #3)

| | |
|---|---|
| Entrada | Matriz de distancias de 10 a 15 puntos (`matriz_tsp.csv`, distancias ≥ 0; acepta matrices asimétricas y arcos de costo 0). Sin parámetros: el recorrido sale de la primera etiqueta y regresa a ella |
| Proceso | Vecino más cercano da la primera solución completa. Después, búsqueda en profundidad que prueba los destinos de más cercano a más lejano y poda cuando la cota inferior no puede mejorar la mejor solución |
| Salida | Recorrido óptimo, su costo, estados evaluados (`explored_nodes`) y subárboles podados (`pruned_branches`) |
| Tiempo | O(n!) en el peor caso: con origen fijo, los prefijos posibles suman ≈ e · (n − 1)! y cada uno cuesta O(n) (cota y recorrido de destinos); ordenar los destinos cuesta O(n² log n) (`src/modules/logistics/tsp_branch_and_bound.cpp:7`) |
| Espacio | O(n²) por la matriz y el orden de destinos; la ruta y la recursión ocupan O(n) |

**Cota inferior** (`tsp_branch_and_bound.cpp:84-110`): costo parcial + el arco más barato del punto actual a un pendiente + la salida más barata de cada punto pendiente (cada uno debe salir exactamente una vez, incluido el que regresa al origen). Es válida porque las distancias son ≥ 0; el cargador rechaza las negativas con código 3 (`src/core/loaders.cpp:539`). Una segunda comprobación suma el arco mínimo en el mismo orden que una ruta real, de modo que el redondeo en punto flotante no puede descartar un recorrido estrictamente mejor.

Con `data/fixtures/matriz_tsp.csv` (sintético, 10 puntos): costo 16 119, 878 estados evaluados y 690 subárboles podados. Coincide con la enumeración de todas las permutaciones en 24 matrices de 10 puntos (enteras dirigidas, valores de 0 a 3 con muchos empates, reales y simétricas). Con 15 puntos, el máximo del reto, una matriz dirigida aleatoria evaluó 518 016 estados y una euclidiana 4 588 136; la corrida completa tardó menos de 0.4 s en la máquina de la sección 9.2 (fuente: revisión del PR #3; tiempo de pared con `--repeat 1`, no es una medición de benchmark).

**Con datos reales** (fuente: la demo, sección 8.6, y las tablas generadas de la sección 9.3): en la demo, el recorrido de los bomberos de Toluca por los 13 hospitales públicos, con distancias por calle (matriz asimétrica), cuesta 32 587.19 m. En la 9.3, con recortes de 10 a 14 puntos de esa matriz, tarda de 1.254 ms a 183.003 ms; el tiempo crece de 2.74× a 4.25× por punto, mucho menos que (n − 1)!, porque la poda descarta casi todo el árbol: con 14 puntos explora 5 259 194 nodos contra 16 926 797 486 de la fuerza bruta (99.97 % menos).

### 6.7 M5 — Voronoi (vecino más cercano) · Yael · ✅ implementado (PR #9 del repo actual)

| | |
|---|---|
| Entrada | Coordenadas de las estaciones y de la emergencia |
| Proceso | Proyección de latitud/longitud a metros y cálculo de la estación más cercana por distancia euclidiana |
| Salida | ID de la estación responsable |
| Tiempo esperado | O(S) por consulta con búsqueda lineal |
| Espacio esperado | O(S) |

**Con datos reales** (fuente: la demo, sección 8.6, y las tablas generadas de la sección 9.3): en la demo, con las 70 estaciones del DENUE y la emergencia en la Plaza de los Mártires, la estación responsable es la 8631634, a 701.61 m. En la 9.3, la mediana de 100 consultas al azar es 0.92 µs por consulta: ya es la alternativa simple (recorrido lineal). Además se comparó contra la distancia de gran círculo en 20 000 puntos: la proyección puede elegir otra estación cerca de una frontera, nunca más de 0.1 % más lejos (PR #19).

### 6.8 M5 — ABB óptimo (Gilbert y Moore) · Yael · ✅ implementado (PR #10 del repo actual)

| | |
|---|---|
| Entrada | Colonias (clave `Colonia (Municipio)`, orden por bytes UTF-8) con su frecuencia. En el dataset real (DENUE de Toluca y Metepec) la frecuencia es el número de establecimientos de la colonia: un **proxy de demanda**, no incidentes ni búsquedas reales |
| Proceso | Programación dinámica sobre intervalos para minimizar el costo esperado de búsqueda |
| Salida | Árbol (niveles por nodo), costo esperado y comparación contra un ABB balanceado |
| Tiempo esperado | O(n³) |
| Espacio esperado | O(n²) para las tablas de costo y raíz |

**Con datos reales** (fuente: la demo, sección 8.6, y las tablas generadas de la sección 9.3): en la demo, con las 352 colonias de Toluca y Metepec del DENUE, el ABB óptimo espera 5.03 comparaciones por búsqueda contra 7.85 del ABB balanceado (35.9 % menos). En la 9.3 tarda 7.438 ms con 352 colonias y 188.343 ms con 937: crece 25.32× contra 18.86× de n³; con solo dos tamaños reales no se puede atribuir la diferencia.

---

## 7. Instrucciones de ejecución

### 7.1 Requisitos

- CMake ≥ 3.20 y un compilador C++17: MinGW-w64, Visual Studio 2022, GCC o Clang.
- Ninja (presets `release`, `debug` y `asan`).
- clang-format **18.1.8**, la misma versión que usa el CI (`pip install clang-format==18.1.8`).
- Python 3, solo para los scripts de `scripts/` (formato y datos).

### 7.2 Compilar y probar

Presets de `CMakePresets.json`:

| Configuración | Compilación | Pruebas | Uso |
|---|---|---|---|
| `release` | `release` | `release` | Ninja, Release, advertencias como errores. **Para medir tiempos** |
| `debug` | `debug` | `debug` | Ninja, Debug. Los tiempos en Debug no son evidencia |
| `asan` | `asan` | `asan` | Debug + AddressSanitizer + UBSan (solo Linux/macOS) |
| `msvc` | `msvc-release` | `msvc-release` | Visual Studio 2022, multi-configuración |

```bash
cmake --preset release            # con varios compiladores en el PATH: -DCMAKE_CXX_COMPILER=g++
cmake --build --preset release
ctest --preset release
python scripts/format.py --check  # formato, igual que el CI
```

Probados en Windows 11 con MinGW-w64 GCC 16.1.0 (`release` y `debug`) y en macOS con Apple Clang (`release`, sección 9.3). Los presets `msvc` y `asan` no se corrieron en una máquina local: el CI compila y prueba esas plataformas (MSVC en Windows y ASan/UBSan en Linux) con comandos equivalentes, no con el preset.

### 7.3 Usar el CLI

El ejecutable queda en `build/release/bin/urban_os` (en Windows, `build\release\bin\urban_os.exe`). Se ejecuta desde la raíz del repositorio: el directorio de datos por defecto es `data/sample`.

```bash
# Menú interactivo
./build/release/bin/urban_os

# Listar algoritmos registrados, con sus entradas, parámetros y complejidad
./build/release/bin/urban_os list

# Validar un directorio de datos contra los contratos
./build/release/bin/urban_os validate --input data/sample

# Ejecutar un algoritmo sin menú (QA / scripts)
./build/release/bin/urban_os run dijkstra --input data/sample --param origin=1 --param destination=15 --repeat 5 --out output
```

Opciones de `run`: `--input <dir>`, `--file <tipo>=<ruta>`, `--param <clave>=<valor>`, `--repeat N` (5 por defecto), `--warmup N` (0), `--out <dir>` (`output`), `--no-export`. Opción global para cualquier comando: `--max-memory-mb <MB>` (también `URBAN_OS_MAX_MEMORY_MB`; `0` = sin tope).

Parámetros de cada algoritmo, tal como los reporta `urban_os list`, con un comando probado por algoritmo:

| Algoritmo | Parámetros | Comando probado | Estado |
|---|---|---|---|
| `dijkstra` | `origin` (entero), `destination` (entero) | `run dijkstra --input data/sample --param origin=1 --param destination=15` | implementado |
| `dag_shortest_path` | `source` (entero), `target` (entero, opcional), `mode` (`shortest` por defecto \| `critical`) | `run dag_shortest_path --input data/fixtures --param source=1 --param target=7 --param mode=critical` | implementado |
| `kruskal` | ninguno | `run kruskal --input data/sample` | implementado |
| `max_flow_edmonds_karp` | `source` (entero), `sink` (entero) | `run max_flow_edmonds_karp --input data/sample --file capacities=data/fixtures/capacidades.csv --param source=1 --param sink=9` | implementado |
| `knapsack_01` | `capacity` (entero, kg) | `run knapsack_01 --input data/fixtures --param capacity=50` | implementado |
| `tsp_branch_and_bound` | ninguno | `run tsp_branch_and_bound --input data/fixtures` | implementado |
| `voronoi_locate` | `lat` (real), `lon` (real) | `run voronoi_locate --input data/demo --param lat=19.29 --param lon=-99.655` | stub (código 4) |
| `optimal_bst` | ninguno | `run optimal_bst --input data/fixtures` | stub (código 4) |

`data/fixtures` es sintético: sirve para probar que cada comando corre, no como evidencia.

### 7.4 Salidas

- `output/<algoritmo>_<timestamp>.json` (esquema v2): solución, tamaño de la entrada (n, m), tiempos (mediana, mínimo, máximo y cada muestra), métricas extra (por ejemplo, ramas podadas), memoria estimada, tope de memoria aplicado (`memory_limit`) y entorno de compilación.
- `output/benchmarks.csv`: una fila por corrida, acumulativo; es la fuente de las tablas de la sección 9.
- Código de salida: 0 ok · 1 error interno · 2 uso incorrecto · 3 datos · 4 no implementado · 5 el algoritmo no pudo resolver la entrada · 6 error al exportar · 7 memoria insuficiente.

---

## 8. Calidad: pruebas, CI y flujo de Git

### 8.1 Pruebas

GoogleTest + `ctest`. **313 pruebas, todas pasan** en Release (`ctest --preset release`). Ya no hay stubs: ninguna queda en *Skipped*.

- **Núcleo:** casos borde del lector CSV (comillas, CRLF/LF/CR, BOM, campos vacíos, errores con número de línea), escape del JSON, cargadores con datos válidos e inválidos, timer y registro.
- **CLI:** parseo de argumentos y corridas reales del ejecutable.
- **Humo por algoritmo:** una prueba por algoritmo que queda en *Skipped* mientras es stub y pasa a *Passed* cuando se implementa.
- **Por algoritmo:** cada PR trae sus propias pruebas con casos borde (entrada vacía, nodo inexistente, inalcanzable, ciclos, empates).
- **QA:** Dijkstra contra Bellman-Ford sobre 200 grafos aleatorios con semilla fija (PR #10); los scripts de datos pasan `urban_os validate` en cada corrida.
- **Tope de memoria:** un ejecutable de prueba aplica un tope real de 256 MB, lo rebasa a propósito y verifica el código 7 y el registro en el resultado (PR #9).
- **Demo de integración:** `demo.integration_check` corre `scripts/demo.py --check` contra el binario (sección 8.6).

### 8.2 Integración continua (bonus)

En cada PR hacia `main` corren 5 jobs en GitHub Actions:

| Job | Qué valida |
|---|---|
| `build-test (linux-gcc)` | Compila y prueba en Ubuntu con GCC |
| `build-test (windows-msvc)` | Compila y prueba en Windows con MSVC `/W4` |
| `build-test (linux-clang)` | Compila y prueba en Ubuntu con Clang en C++17 estricto (agregado tras un bug de portabilidad, PR #7) |
| `sanitizers (asan-ubsan)` | Detecta errores de memoria y comportamiento indefinido |
| `format (clang-format)` | Verifica el formato con clang-format 18.1.8 |

### 8.3 Flujo de Git

- Ramas: `feature/<algoritmo>`, `feature/graph` para la estructura compartida, `data/<tema>` para datos y QA, `fix/` y `chore/` para infraestructura.
- Commits semánticos (`feat`, `fix`, `test`, `docs`, `ci`, `chore`, `perf`, `refactor`).
- Todo cambio entra por PR con plantilla (complejidad, cómo se probó, tiempos). CODEOWNERS asigna la revisión al Integration Architect, único que aprueba y fusiona.
- Fusión con *merge commit* para conservar el historial de cada autor.

### 8.4 Historial de PRs

Números de PR del repo anterior, `retotc20382026/T3repository` (ver 8.5).

| PR | Rama | Autor | Resultado |
|---|---|---|---|
| #1 | `chore/project-setup` | René | Base del proyecto, CLI, contratos y CI |
| #2 | `feature/graph` | Vanessa | Cambios solicitados (DAG, capacidades, IDs duplicados); corregido y fusionado |
| #3 | `feature/dijkstra` | Vanessa | Fusionado tras corregir una prueba del menú (#4) |
| #4 | `fix/menu-tests` | René | Pruebas del menú independientes del avance de cada algoritmo |
| #5 | `data/datasets` | Alberto | Generador sintético determinista 10³–10⁶ |
| #6 | `data/demo-stations` | Alberto | Estaciones de demo para M5 |
| #7 | `fix/clang-cpp17` | René | Bug de C++17 en el registro (reportado por QA) + job de Clang |
| #8 | `feature/dag_shortest_path` | Vanessa | Cambios solicitados (memoria O(V²) sin destino; el error de ciclo podía nombrar un vértice fuera del ciclo); corregido y fusionado |
| #9 | `fix/memory-guard` | René | Tope de memoria del proceso, código de salida 7 y `memory_limit` en el JSON |
| #10 | `data/qa-tests` | Alberto | Pruebas cruzadas de Dijkstra contra Bellman-Ford |
| #11 | `fix/probe-utf8` | René | Prueba del tope de memoria con rutas con acentos; README al día |
| #12 | `docs/reporte-tecnico` | René | Este reporte técnico |
| #13 | `feature/kruskal` | Vanessa | Kruskal + Union-Find; aprobado sin cambios, con notas menores |
| #14 | `docs/estado-kruskal` | René | README y reporte al día tras Kruskal |
| #15 | `feature/max_flow_edmonds_karp` | Vanessa | Edmonds-Karp con red residual y corte mínimo; aprobado, con nota menor (tolerancia con capacidades decimales) |
| #16 | `docs/estado-edmonds-karp` | René | README y reporte al día tras Edmonds-Karp |

En el repo actual, `renecano/T3repository`, la numeración empieza otra vez en #1:

| PR | Rama | Autor | Resultado |
|---|---|---|---|
| #1 | `chore/migrate-repo` | René | Notas de la migración (sección 8.5) |
| #2 | `chore/demo` | René | Demo de integración y prueba `demo.integration_check` (sección 8.6) |
| #3 | `feature/tsp_branch_and_bound` | Yael | TSP con ramificación y poda; aprobado sin cambios, con nota menor (guion en el README) |
| #4 | `feature/knapsack_01` | Yael | Mochila 0/1 con reconstrucción; aprobado sin cambios. El conflicto del README con el #3 se resolvió en la rama conservando ambas casillas |
| #5 | `docs/estado-modulo-4` | René | README y reporte al día tras mochila y TSP (6 de 8) |
| #6 | `data/qa-cross-checks` | Alberto | Pruebas cruzadas de Dijkstra, mochila y TSP contra fuerza bruta |
| #7 | `data/stress-tests` | Alberto | Pruebas de estrés y benchmarks con datos sintéticos (sección 9.2) |
| #8 | `data/hcm-capacities` | Alberto | Capacidades por carril con fuentes (HCM vía FHWA, MATSim y Zilske et al.) |
| #9 | `feature/voronoi_locate` | Yael | Voronoi: estación más cercana |
| #10 | `feature/optimal_bst` | Yael | ABB óptimo comparado con el balanceado |
| #11 | `fix/runner-peak-memory` | René | El runner libera la salida anterior antes de cada repetición |
| #12 | `data/osm-ingest` | René | Red vial real de OpenStreetMap (Toluca y Metepec) |
| #13 | `data/denue-ingest` | René | Estaciones de emergencia reales del DENUE |
| #14 | `data/tsp-matrix` | René | Matriz del TSP real (bomberos de Toluca + 13 hospitales públicos) |
| #15 | `data/colonias` | René | Colonias reales del DENUE para el ABB óptimo |
| #16 | `data/dag-dslib` | René | DAG real de obras desde DSLIB (sin versionar datos) |
| #17 | `data/suministros` | Alberto | `suministros.csv` real del catálogo IFRC/ICRC |
| #18 | `data/stress-real` | Alberto | Pruebas de estrés con datos reales (sección 9.3) |
| #19 | `data/qa-modulo5` | Alberto | Módulo 5 contra fuerza bruta, gran círculo y ABB balanceado |
| #20 | `fix/tsp-matrix-engine` | René | La matriz del TSP usa solo el Dijkstra del motor |
| #21 | `fix/demo-datos-reales` | René | Los 8 algoritmos de la demo con datos reales |
| #22 | `docs/cierre` | René | Cierre: `Es_Un_Sentido` confirmado, justificación de módulos y estado final |
| #23 | `docs/reporte-final` | René | Versión final de este reporte, capturas de la demo y referencias completas |

### 8.5 Migración del repositorio

- **Fecha:** 1 de diciembre de 2026.
- **De:** [`retotc20382026/T3repository`](https://github.com/retotc20382026/T3repository), privado, en una organización con plan gratuito.
- **A:** [`renecano/T3repository`](https://github.com/renecano/T3repository), público.
- **Motivo:** acceso de colaboradores. Además, en un repo público GitHub sí aplica la protección de `main` (sección 10.2).
- **Historial:** se copió íntegro con `git clone --bare` + `git push --mirror`. Se verificó que coinciden el número de ramas, los 65 commits de `main`, el SHA del último commit (`0a06581`) y los autores.
- **PRs:** los PRs #1 a #16, con sus revisiones y corridas de CI, quedan en el [repo anterior](https://github.com/retotc20382026/T3repository/pulls?q=is%3Apr). No había PRs abiertos al migrar. En el repo nuevo la numeración de PRs empieza otra vez en #1.

### 8.6 Demo de integración

`scripts/demo.py` ejecuta el binario real `urban_os` con los escenarios de `scripts/demo_scenarios.json`. Solo usa la biblioteca estándar de Python y funciona igual en Windows y Linux.

```bash
cmake --build --preset release
python scripts/demo.py            # demo completa: tablas para la presentación
python scripts/demo.py --check    # verificación: código != 0 si algo no coincide
```

**Qué demuestra:**

- **Integración de punta a punta:** cada algoritmo se ejecuta como lo haría un usuario (ingesta CSV → validación → algoritmo → `Result` → JSON y `benchmarks.csv` en `output/demo/`), en orden por módulo.
  - Muestra el resultado clave, la mediana y el estado. OK significa código 0 y valor esperado; PENDIENTE significa stub con código 4.
  - Marca qué datos son reales, de demo (derivados) o sintéticos (`data/fixtures`), y comprueba que la marca coincida con el `synthetic` del JSON. Los 8 algoritmos corren con datos reales:

| Módulo | Algoritmo | Datos | Escenario | Resultado |
|---|---|---|---|---|
| 2 | `dijkstra` | OSM | Bomberos de Toluca (DENUE 2498804) → hospital público más cercano por calle (DENUE 2415880), ajuste a nodos como en `tsp_matrix.py` | 927.53 m |
| 2 | `dag_shortest_path` | DSLIB C2025-27 (si está descargado; ver abajo) | Camino crítico del proyecto de obra | 77 días |
| 3 | `kruskal` | OSM | Red de demo completa; es conexa, así que el resultado es un árbol | 533 765.15 m, 9 542 calles, 1 componente |
| 3 | `max_flow_edmonds_karp` | OSM + tabla HCM/MATSim | Centro de Toluca → salida hacia la autopista México–Toluca | 4 275 veh/h; corte mínimo de 4 275 veh/h, 2 arcos |
| 4 | `knapsack_01` | IFRC/ICRC | 15 artículos, pick-up de 1 000 kg | 14 690 personas, 945 kg |
| 4 | `tsp_branch_and_bound` | OSM + DENUE | Bomberos de Toluca y 13 hospitales públicos | 32 587.19 m |
| 5 | `voronoi_locate` | DENUE | 70 estaciones reales; emergencia en la Plaza de los Mártires | estación 8631634, a 701.6 m |
| 5 | `optimal_bst` | DENUE | 352 colonias de Toluca y Metepec | 5.03 comparaciones esperadas (balanceado: 7.85) |

  - **Puntos, de coordenadas citables** (`scripts/demo_points.py`; la prueba `demo.points_rule` comprueba que los parámetros del JSON sigan la regla):
    - fuente del flujo = nodo más cercano al centroide de la Plaza de los Mártires (relación 4851677 de OSM; 19.292534, −99.6564747): 5815900671, a 62 m;
    - sumidero = nodo más cercano a la salida de Paseo Tollocan (`ref` MEX 15) del área de la demo (way 96160125; 19.2874515, −99.5944524). El más cercano, 1114328474, está en el cuerpo que entra a Toluca y no es alcanzable en el grafo dirigido; se usa el alcanzable más cercano, 680438355, a 38.3 m;
    - el corte mínimo son las dos calles que salen de la fuente (3 420 + 855 veh/h): el cuello de botella está en el origen;
    - Voronoi usa la misma coordenada del centro.
  - **DAG:** DSLIB no declara licencia y no se versiona. Con el proyecto descargado (`scripts/data/dslib_dag.py all`) la demo usa C2025-27; sin él, como en el CI, usa `data/fixtures/dag.csv` y lo marca sintético.
  - Los datos del profesor (`data/sample`) se quedan en las pruebas unitarias y en los casos inválidos.
- **Robustez:** 9 casos inválidos con su mensaje y su código de salida (nodo inexistente, parámetro faltante, DAG con ciclo, archivo inexistente, CSV sin las columnas requeridas, algoritmo desconocido, `source = sink` en flujo, TSP fuera de 10 a 15 nodos y tope de memoria bajo). Ninguno colapsa: cada uno termina con el código documentado en la sección 7.4.
- **Regresión en el CI:** `ctest` corre `demo.py --check` (prueba `demo.integration_check`) contra el binario recién compilado en los jobs de GCC, Clang, MSVC y sanitizers.
  - **Algoritmos:** cada implementado sale con 0 y con su valor esperado, cada stub con 4, y todo algoritmo registrado tiene escenario.
  - **Casos inválidos:** cada uno sale con su código esperado.
  - **Dependencias:** un caso que depende de un algoritmo que sigue como stub espera 4 hasta que se implemente. El de TSP fuera de rango sale con 2 desde el PR #3.

Los datos de la demo se cambian solo en el JSON. Los 8 escenarios tardan menos de 0.1 s cada uno.

### 8.7 Capturas de la demo

Imágenes de la salida real, sin editar (solo se parten las líneas largas), generadas con `python scripts/demo_capturas.py --ci-run <id>` y el mismo `render_capture` de `scripts/bench.py`. La demo corrió en la máquina de la sección 9.2 (Intel Core i5-10210U, 7.8 GB, Windows 11, GCC 16.1.0, Release), sobre el commit `506fc1a` de `main`.

![Tabla de algoritmos de la demo](img/demo_algoritmos.png)

![Robustez: los 9 casos inválidos con su mensaje y su código de salida](img/demo_robustez.png)

La corrida del CI sobre el mismo commit (corrida 47188514567 de GitHub Actions): los 5 jobs en verde, y en los 4 que compilan, `demo.integration_check` y `demo.points_rule` pasan con 313 de 313 pruebas.

![demo.integration_check en los 5 jobs del CI](img/demo_ci.png)

---

## 9. Pruebas de estrés (QA)

### 9.1 Metodología

- Datasets sintéticos deterministas de 10³ a 10⁶ elementos (misma semilla = mismo archivo) para el escalamiento (9.2) y los datasets reales del proyecto para la evidencia (9.3).
- Cada medición se repite N veces tras un calentamiento; se reporta la **mediana** (robusta a ruido del sistema), además de mínimo y máximo.
- Se registra el hardware y el compilador de cada corrida.
- Se compara la curva medida contra la complejidad teórica (por ejemplo, Dijkstra contra (V + E) log V).
- Se compara contra una alternativa simple cuando aplica: Dijkstra con heap contra búsqueda lineal del mínimo, TSP con poda contra fuerza bruta, ABB óptimo contra ABB balanceado.

### 9.2 Resultados

**Dijkstra sobre datos sintéticos (10³ a 10⁵ nodos).**

- **Hardware:** Intel Core i5-10210U (4 núcleos / 8 hilos), 7.8 GB de RAM, Windows 11 Home (build 26200) (fuente: `Get-CimInstance Win32_Processor`, `Win32_ComputerSystem` y `Win32_OperatingSystem` en la máquina de medición).
- **Compilador:** GCC 16.1.0 (MinGW-w64 UCRT64), preset `release`.
- **Datos:** `scripts/data/generate_synthetic.py --n <n> --kinds nodes,streets` (semilla 42): retícula con 30 % de calles de un sentido.
- **Consulta:** del nodo 1 al nodo n (esquinas opuestas de la retícula), `--repeat 10 --warmup 2`. Tope de memoria por defecto (75 % de la RAM).
- No se corrió 10⁶ para no presionar la memoria de la laptop de 8 GB durante las mediciones.

| Algoritmo | Tamaño | Mediana (ms) | Mín (ms) | Máx (ms) | Memoria est. | Dataset |
|---|---|---:|---:|---:|---:|---|
| dijkstra | n = 1 000 nodos, m = 1 936 calles | 0.4036 | 0.3857 | 0.4076 | 179 080 B (0.17 MiB) | `data/large/synthetic_n1000_s42` (sintético) |
| dijkstra | n = 10 000 nodos, m = 19 800 calles | 4.2042 | 4.0652 | 4.5731 | 1 798 328 B (1.72 MiB) | `data/large/synthetic_n10000_s42` (sintético) |
| dijkstra | n = 100 000 nodos, m = 199 367 calles | 46.6707 | 45.7676 | 52.3340 | 18 072 272 B (17.24 MiB) | `data/large/synthetic_n100000_s42` (sintético) |

| Paso | n × | Mediana × | (V + E) log₂ V × |
|---|---:|---:|---:|
| 1 000 → 10 000 | 10 | 10.42 | 13.53 |
| 10 000 → 100 000 | 10 | 11.10 | 12.56 |

Fuente: `output/benchmarks.csv`, 3 filas de `dijkstra` con `synthetic=true` (`timestamp_utc` de 2026-11-30T02:11:47.064Z a 2026-11-30T02:11:48.365Z); `repetitions` = 10, `warmup` = 2, `build_type` = Release, `compiler` = GCC 16.1.0, `platform` = windows.

**Alcance de la medición:** la consulta es de esquina a esquina y Dijkstra se detiene en cuanto extrae el destino del heap, así que **no recorre todo el grafo**: solo los vértices más cercanos al origen que el destino. Por eso el tiempo crece algo menos que (V + E) log₂ V, lo cual es consistente con O((V + E) log V) como cota superior, pero no mide el peor caso. Son datos **sintéticos**: muestran el escalamiento, no son evidencia sobre la ciudad.

La comparación contra Dijkstra sin heap (mínimo por búsqueda lineal, O(V²)), el recorrido completo del grafo (peor caso), las gráficas de tiempo contra tamaño, las capturas de las corridas, los demás algoritmos y los datasets reales están en la **sección 9.3**, y la campaña sintética completa con sus gráficas en [`docs/stress-tests.md`](stress-tests.md).

### 9.3 Datos reales

Campaña de estrés con los datasets oficiales del proyecto (lo que pide la rúbrica). Se repite con
un comando, que compila en Release, mide, dibuja las gráficas y reescribe las tablas de abajo desde
`output/<campaña>/benchmarks.csv`:

```sh
.venv/bin/python scripts/bench.py --real
```

- **Datos:** red vial de Toluca y Metepec de OpenStreetMap en dos tamaños (demo de 9 543 esquinas y
  estrés de 75 105 esquinas, 91 756 calles y 168 924 arcos de capacidad); los proyectos de obra C2025-27
  y C2019-22 (*BAM deelproject 1*, 1 419 actividades) de DSLIB; todas las estaciones de emergencia y
  todas las colonias de Toluca y Metepec del DENUE; recortes de 10 a 14 puntos de la matriz real del
  TSP; el catálogo de suministros de IFRC/ICRC con las capacidades de 3 vehículos del mismo catálogo.
  Fuentes y licencias en el `SOURCE.md` de cada carpeta y en `data/README.md`.
- **Medición:** preset `release`, 10 repeticiones con 2 de calentamiento, tope de memoria de 4 GB por
  corrida (`--max-memory-mb 4096`). Pares origen–destino y puntos de emergencia al azar con semilla 42.
- **Detalle completo** (qué se mide de cada algoritmo, todas las capturas y observaciones):
  [`docs/stress-tests.md`](stress-tests.md#campaña-con-datos-reales).

![Dijkstra con datos reales](img/real_dijkstra.png)

![Kruskal, Edmonds-Karp y DAG con datos reales](img/real_grafos.png)

![Voronoi y ABB óptimo con datos reales](img/real_sectorizacion.png)

![TSP con la matriz real](img/real_tsp.png)

![Mochila con el catálogo real](img/real_knapsack.png)

Capturas de las corridas (salida de `urban_os run` sin editar; las de los 8 algoritmos están en
`docs/stress-tests.md`):

![Captura de dijkstra sobre la red demo](img/real_captura_dijkstra.png)

![Captura de tsp_branch_and_bound](img/real_captura_tsp_branch_and_bound.png)

![Captura de optimal_bst](img/real_captura_optimal_bst.png)

<!-- bench-real:inicio -->
<!-- Generado por scripts/bench.py --real desde benchmarks.csv: no editar. -->

Campaña `real-2026-12-03` · Apple M1, 16.0 GB, macOS-27.2.1-arm64-arm-64bit-Mach-O · Clang 21.0.0 (clang-2100.4.1.1), preset `release` · commit `1c35bd9` · 2026-12-03T16:27:33+00:00 · `--repeat 10 --warmup 2` · tope de memoria 4096 MB (en macOS el motor no lo aplica; ver pico medido).

**Resumen.** Una fila por dataset; si hay varias corridas (pares o puntos), la mediana es la mediana de sus medianas y el rango va de la menor a la mayor.

| Algoritmo | Impl. | Datos | Fuente | n | m | Corridas | Mediana (ms) | Rango (ms) | Pico RSS (MB) |
|---|---|---|---|---:|---:|---:|---:|---|---:|
| `dijkstra` | motor | demo | OSM (ODbL) | 9 543 | 12 713 | 10 | 1.711 | 1.341 – 1.848 | 5.6 |
| `dijkstra` | heap | demo: recorrido completo | OSM (ODbL) | 9 544 | 12 713 | 1 | 1.949 | — | 6.4 |
| `dijkstra` | sin_heap | demo: recorrido completo | OSM (ODbL) | 9 544 | 12 713 | 1 | 54.492 | — | 6.1 |
| `dijkstra` | solo_grafo | demo: recorrido completo | OSM (ODbL) | 9 544 | 12 713 | 1 | 1.224 | — | 6.2 |
| `kruskal` | motor | demo: red completa | OSM (ODbL) | 9 543 | 12 713 | 1 | 2.985 | — | 10.9 |
| `max_flow_edmonds_karp` | motor | demo | OSM + tabla HCM/MATSim | 9 543 | 20 072 | 10 | 2.567 | 2.205 – 2.987 | 8.3 |
| `dijkstra` | motor | estrés | OSM (ODbL) | 75 105 | 91 756 | 10 | 13.447 | 10.592 – 17.276 | 29.0 |
| `dijkstra` | heap | estrés: recorrido completo | OSM (ODbL) | 75 106 | 91 756 | 1 | 17.355 | — | 33.4 |
| `dijkstra` | sin_heap | estrés: recorrido completo | OSM (ODbL) | 75 106 | 91 756 | 1 | 3 260.630 | — | 32.8 |
| `dijkstra` | solo_grafo | estrés: recorrido completo | OSM (ODbL) | 75 106 | 91 756 | 1 | 10.434 | — | 32.7 |
| `kruskal` | motor | estrés: red completa | OSM (ODbL) | 75 105 | 91 756 | 1 | 25.559 | — | 71.9 |
| `max_flow_edmonds_karp` | motor | estrés | OSM + tabla HCM/MATSim | 75 105 | 168 924 | 10 | 21.560 | 19.733 – 26.778 | 43.7 |
| `dag_shortest_path` | motor | demo C2025-27: camino crítico INICIO → FIN | DSLIB | 256 | 284 | 1 | 0.037 | — | 2.7 |
| `dag_shortest_path` | motor | estrés C2019-22: camino crítico INICIO → FIN | DSLIB | 2 840 | 3 489 | 1 | 0.276 | — | 3.8 |
| `voronoi_locate` | motor | 100 puntos al azar | INEGI DENUE | 70 | 0 | 100 | 0.00092 | 0.00075 – 0.0012 | 2.2 |
| `optimal_bst` | motor | colonias demo | INEGI DENUE | 352 | 0 | 1 | 7.438 | — | 4.4 |
| `optimal_bst` | motor | colonias completo | INEGI DENUE | 937 | 0 | 1 | 188.343 | — | 16.4 |
| `tsp_branch_and_bound` | motor | recorte de 10 puntos | OSM + DENUE | 10 | 90 | 1 | 1.254 | — | 2.2 |
| `tsp_branch_and_bound` | motor | recorte de 11 puntos | OSM + DENUE | 11 | 110 | 1 | 3.433 | — | 2.2 |
| `tsp_branch_and_bound` | motor | recorte de 12 puntos | OSM + DENUE | 12 | 132 | 1 | 11.247 | — | 2.2 |
| `tsp_branch_and_bound` | motor | recorte de 13 puntos | OSM + DENUE | 13 | 156 | 1 | 47.789 | — | 2.2 |
| `tsp_branch_and_bound` | motor | recorte de 14 puntos | OSM + DENUE | 14 | 182 | 1 | 183.003 | — | 2.2 |
| `knapsack_01` | motor | TTOY079H01: 1000 kg | IFRC/ICRC | 15 | 1 000 | 1 | 0.0087 | — | 2.3 |
| `knapsack_01` | motor | TMISTRUC01: 8000 kg | IFRC/ICRC | 15 | 8 000 | 1 | 0.063 | — | 3.1 |
| `knapsack_01` | motor | TMISTRUC02: 16000 kg | IFRC/ICRC | 15 | 16 000 | 1 | 0.107 | — | 4.1 |

**Contra la complejidad teórica.** Cociente entre filas consecutivas: si el tiempo crece como la cota, las dos últimas columnas se parecen.

| Algoritmo | Impl. | De → a | n | m | Tiempo × | Cota | Cota × |
|---|---|---|---|---|---:|---|---:|
| `dijkstra` | heap | demo: recorrido completo → estrés: recorrido completo | 9 544 → 75 106 | 12 713 → 91 756 | 8.90 | (V+E)·log V | 9.18 |
| `dijkstra` | sin_heap | demo: recorrido completo → estrés: recorrido completo | 9 544 → 75 106 | 12 713 → 91 756 | 59.84 | V² | 61.93 |
| `kruskal` | motor | demo: red completa → estrés: red completa | 9 543 → 75 105 | 12 713 → 91 756 | 8.56 | E·log E | 8.73 |
| `dag_shortest_path` | motor | demo C2025-27: camino crítico INICIO → FIN → estrés C2019-22: camino crítico INICIO → FIN | 256 → 2 840 | 284 → 3 489 | 7.53 | V+E | 11.72 |
| `optimal_bst` | motor | colonias demo → colonias completo | 352 → 937 | 0 → 0 | 25.32 | n³ | 18.86 |
| `knapsack_01` | motor | TTOY079H01: 1000 kg → TMISTRUC01: 8000 kg | 15 → 15 | 1 000 → 8 000 | 7.18 | n·W | 8.00 |
| `knapsack_01` | motor | TMISTRUC01: 8000 kg → TMISTRUC02: 16000 kg | 15 → 15 | 8 000 → 16 000 | 1.72 | n·W | 2.00 |
| `tsp_branch_and_bound` | motor | recorte de 10 puntos → recorte de 11 puntos | 10 → 11 | 90 → 110 | 2.74 | (n−1)! | 10.00 |
| `tsp_branch_and_bound` | motor | recorte de 11 puntos → recorte de 12 puntos | 11 → 12 | 110 → 132 | 3.28 | (n−1)! | 11.00 |
| `tsp_branch_and_bound` | motor | recorte de 12 puntos → recorte de 13 puntos | 12 → 13 | 132 → 156 | 4.25 | (n−1)! | 12.00 |
| `tsp_branch_and_bound` | motor | recorte de 13 puntos → recorte de 14 puntos | 13 → 14 | 156 → 182 | 3.83 | (n−1)! | 13.00 |

**Edmonds-Karp.** La cota O(V·E²) supone muchos caminos aumentantes; en la red vial hay pocos (k = caminos medidos). Cada camino cuesta una búsqueda en anchura O(V+E), y armar la red residual otra O(V+E). Las columnas permiten ver cuál de los dos domina: si los ns por (V+E) se parecen con k distinta, domina armar la red; si crecen con k, dominan los caminos.

| Datos | Par | k | Tiempo (ms) | ns por (V+E) | ns por k·(V+E) |
|---|---|---:|---:|---:|---:|
| demo | par 1 | 1 | 2.585 | 87.3 | 87.3 |
| demo | par 2 | 2 | 2.549 | 86.1 | 43.0 |
| demo | par 3 | 1 | 2.357 | 79.6 | 79.6 |
| demo | par 4 | 4 | 2.987 | 100.9 | 25.2 |
| demo | par 5 | 3 | 2.886 | 97.4 | 32.5 |
| demo | par 6 | 1 | 2.205 | 74.5 | 74.5 |
| demo | par 7 | 1 | 2.693 | 90.9 | 90.9 |
| demo | par 8 | 3 | 2.813 | 95.0 | 31.7 |
| demo | par 9 | 1 | 2.418 | 81.6 | 81.6 |
| demo | par 10 | 1 | 2.249 | 75.9 | 75.9 |
| estrés | par 1 | 1 | 23.416 | 96.0 | 96.0 |
| estrés | par 2 | 1 | 22.601 | 92.6 | 92.6 |
| estrés | par 3 | 1 | 21.716 | 89.0 | 89.0 |
| estrés | par 4 | 1 | 20.740 | 85.0 | 85.0 |
| estrés | par 5 | 1 | 19.907 | 81.6 | 81.6 |
| estrés | par 6 | 5 | 26.778 | 109.7 | 21.9 |
| estrés | par 7 | 1 | 23.034 | 94.4 | 94.4 |
| estrés | par 8 | 1 | 21.404 | 87.7 | 87.7 |
| estrés | par 9 | 3 | 19.733 | 80.9 | 27.0 |
| estrés | par 10 | 1 | 20.632 | 84.5 | 84.5 |

**Contra la alternativa simple.**

| Algoritmo | Datos | Alternativa | Medido | Alternativa | Ventaja |
|---|---|---|---:|---:|---:|
| `dijkstra` (recorrido completo) | demo | mínimo por búsqueda lineal, O(V²) | 1.949 ms | 54.492 ms | 28× más rápido |
| `dijkstra` (recorrido completo) | estrés | mínimo por búsqueda lineal, O(V²) | 17.355 ms | 3 260.630 ms | 188× más rápido |
| `optimal_bst` | colonias demo | ABB balanceado | 5.027 comparaciones | 7.845 comparaciones | 35.9 % menos |
| `optimal_bst` | colonias completo | ABB balanceado | 6.092 comparaciones | 8.775 comparaciones | 30.6 % menos |
| `tsp_branch_and_bound` | recorte de 10 puntos | fuerza bruta: 362 880 rutas | 42 872 nodos (30 428 ramas podadas) | 986 410 nodos | 95.65 % menos nodos |
| `tsp_branch_and_bound` | recorte de 11 puntos | fuerza bruta: 3 628 800 rutas | 111 434 nodos (84 248 ramas podadas) | 9 864 101 nodos | 98.87 % menos nodos |
| `tsp_branch_and_bound` | recorte de 12 puntos | fuerza bruta: 39 916 800 rutas | 334 193 nodos (261 596 ramas podadas) | 108 505 112 nodos | 99.69 % menos nodos |
| `tsp_branch_and_bound` | recorte de 13 puntos | fuerza bruta: 479 001 600 rutas | 1 329 235 nodos (1 063 667 ramas podadas) | 1 302 061 345 nodos | 99.90 % menos nodos |
| `tsp_branch_and_bound` | recorte de 14 puntos | fuerza bruta: 6 227 020 800 rutas | 5 259 194 nodos (4 281 875 ramas podadas) | 16 926 797 486 nodos | 99.97 % menos nodos |
| `knapsack_01` | TTOY079H01: 1000 kg | fuerza bruta: 2ⁿ subconjuntos × n sumas | 15 015 celdas n·(W+1) | 491 520 sumas | DP hace 32.7× menos operaciones |
| `knapsack_01` | TMISTRUC01: 8000 kg | fuerza bruta: 2ⁿ subconjuntos × n sumas | 120 015 celdas n·(W+1) | 491 520 sumas | DP hace 4.1× menos operaciones |
| `knapsack_01` | TMISTRUC02: 16000 kg | fuerza bruta: 2ⁿ subconjuntos × n sumas | 240 015 celdas n·(W+1) | 491 520 sumas | DP hace 2.0× menos operaciones |

**Voronoi.** 100 puntos al azar (semilla 42) en el rectángulo de estrés, 70 estaciones del DENUE. Mediana por consulta: 0.92 µs. Ya es la alternativa simple (recorrido lineal, O(k)).

<!-- bench-real:fin -->

**Lectura.** Con datos reales los algoritmos crecen como su cota o por debajo (tabla "Contra la
complejidad teórica"). Dos casos se apartan de la cota y conviene explicarlos en la defensa:

- **Edmonds-Karp:** la red vial tiene pocos caminos aumentantes por par, así que el tiempo lo domina
  armar la red residual (O(V+E)), no O(V·E²).
- **TSP:** el tiempo crece mucho menos que (n−1)! porque la poda descarta casi todo el árbol.

Con heap contra sin heap, ABB óptimo contra balanceado, TSP contra fuerza bruta y la mochila contra
enumerar subconjuntos están en la tabla "Contra la alternativa simple". Límites: una sola máquina y un
compilador; en macOS el tope de memoria no se aplica, por eso se reporta el pico medido.

---

## 10. Supuestos, límites y riesgos

### 10.1 Supuestos de datos

- **`Es_Un_Sentido`:** `True` = solo de Origen a Destino; `False` = doble sentido. Confirmado con el profesor.
- **DAG:** se modela como dependencias de obras públicas en formato de aristas (actividad en la arista, peso = duración en días laborables). Datos reales: proyectos de DSLIB (Batselier y Vanhoucke 2015, doi:10.1016/j.ijproman.2014.09.004), de Bélgica y Latinoamérica, no de Toluca; no se versionan porque el repositorio de DSLIB no declara licencia.
- **Capacidades de flujo:** carriles de OSM × capacidad por carril del HCM según el tipo de vía, con valores por defecto si falta el número de carriles.
- **Voronoi:** latitud/longitud se proyectan a metros antes de calcular distancias euclidianas.
- **Colonias:** la frecuencia de cada colonia es el número de establecimientos del DENUE en ella. Es un proxy de demanda, no incidentes ni búsquedas reales: no encontramos una fuente pública con esos datos por colonia para Toluca.

### 10.2 Protección de `main`

Desde la migración (sección 8.5) el repositorio es público y GitHub aplica la regla de protección de `main`:

- Todo cambio entra por PR, con 1 aprobación y revisión de Code Owners (`.github/CODEOWNERS`). Las aprobaciones se descartan si llegan commits nuevos.
- Requiere los 5 checks del CI en verde (`build-test (linux-gcc)`, `build-test (linux-clang)`, `build-test (windows-msvc)`, `sanitizers (asan-ubsan)`, `format (clang-format)`) y que la rama esté al día con `main`.
- No se permite force push ni borrar `main`.
- La regla no se aplica a administradores (`enforce_admins` desactivado). Así el Integration Architect puede fusionar sus propios PRs, porque GitHub no deja aprobar el PR propio. Es el único riesgo residual: un administrador podría saltarse la regla.

Antes de la migración, en el repo privado de una organización con plan gratuito, GitHub no aplicaba la protección y solo se mitigaba con la revisión de cada PR por el Integration Architect.

### 10.3 Memoria

Durante la revisión del PR #8, una corrida con 20 000 vértices agotó la memoria de Windows en una laptop de 8 GB (fuente: revisión del PR #8, cambios solicitados). Hubo dos correcciones:

- **PR #8:** `dag_shortest_path` sin destino ya no guarda caminos completos; su salida es O(V).
- **PR #9:** `urban_os` se impone un tope de memoria al arrancar.
  - Prioridad: `--max-memory-mb` > `URBAN_OS_MAX_MEMORY_MB` > 75 % de la RAM física (fuente: `include/urban/core/memory_limit.hpp`, `kDefaultMemoryPercent`).
  - Mecanismo: Job Object en Windows, `setrlimit` en Linux.
  - Al rebasarlo, la corrida termina con "memoria insuficiente", el tope usado y el código de salida 7 (fuente: `src/cli/args.hpp`, `kExitOutOfMemory`), sin afectar al sistema operativo. El tope aplicado queda en el JSON (`memory_limit`).

Límite: en macOS y en las compilaciones con sanitizers el tope está desactivado.

### 10.4 Datos sintéticos vs. reales

Los fixtures y el generador sintético sirven para pruebas unitarias y para medir escalamiento, pero **no** sustituyen la evidencia con datos reales. La evidencia de la entrega final usa datasets de fuente oficial: la demo (8.6) corre los 8 algoritmos con datos de OpenStreetMap, INEGI DENUE, el catálogo IFRC/ICRC y DSLIB, y la campaña de estrés (9.3) mide los 8 con esos datos. Los datos del profesor (`data/sample`) se quedan en las pruebas unitarias. Único caso que sigue siendo sintético fuera de las pruebas: el DAG de la demo cuando DSLIB no está descargado (sección 10.1).

---

## 11. Siguientes pasos

- [x] Corregir y fusionar el PR #8 (camino crítico en DAG).
- [x] Kruskal (Vanessa, PR #13).
- [x] Edmonds-Karp (Vanessa, PR #15).
- [x] Mochila 0/1 y TSP (Yael, PRs #4 y #3 del repo actual).
- [x] Voronoi y ABB óptimo (Yael, PRs #9 y #10 del repo actual).
- [x] Tabla HCM (Alberto, PR #8), conversión de OSM y del DENUE (PRs #12 y #13), pruebas de estrés con datos sintéticos y reales (Alberto, PRs #7 y #18).
- [x] Tope de memoria automático (René, PR #9).
- [x] Protección de `main` aplicada (repo público, sección 10.2); sustituye al workflow que detectaría push directo.
- [x] Integración final de los 8 algoritmos (PRs #21 y #22) y corrida completa de estrés (PR #18).
- [x] Versión final de este reporte (PR #23).

Fuera del repositorio queda la defensa individual de Big O de cada integrante. Si el proyecto siguiera, lo siguiente sería obtener permiso para versionar los proyectos de DSLIB, medir la memoria real del proceso en lugar de la estimada por cada módulo y reemplazar la frecuencia de las colonias (proxy de demanda) por datos de incidentes.

---

## 12. Referencias

- Cormen, T. H., Leiserson, C. E., Rivest, R. L. y Stein, C. *Introduction to Algorithms*, 4.ª ed. MIT Press. Caminos mínimos, MST, flujo máximo, programación dinámica.
- Edmonds, J. y Karp, R. M. (1972). Theoretical improvements in algorithmic efficiency for network flow problems. *Journal of the ACM*, 19(2).
- Gilbert, E. N. y Moore, E. F. (1959). Variable-length binary encodings. *Bell System Technical Journal*, 38(4).
- Transportation Research Board (2000). *Highway Capacity Manual* (HCM 2000). Citado a través de Federal Highway Administration, *HPMS Field Manual*, Apéndice N: [N.1, autopistas](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn1.cfm), ecuación (2); [N.2, carreteras de varios carriles](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn2.cfm), ecuación (10); [N.5, intersecciones semaforizadas](https://www.fhwa.dot.gov/ohim/hpmsmanl/appn5.cfm), con la *HCM* ecuación 16-6 (las tres “Updated: 10/12/2022”, consultadas el 2 de diciembre de 2026). Detalle por tipo de vía: `docs/data-contracts.md`, sección *capacities*.
- MATSim, `contribs/osm`, [`LinkProperties.java`](https://github.com/matsim-org/matsim-libs/blob/067ec396bf5a0c357206f79e9176c3a9e0b15f1d/contribs/osm/src/main/java/org/matsim/contrib/osm/networkReader/LinkProperties.java), commit `067ec39` (15 de julio de 2025).
- Zilske, M., Neumann, A. y Nagel, K. (2011). OpenStreetMap for traffic simulation. En *Proceedings of the 1st European State of the Map (SotM-EU 2011)*, Viena, pp. 126–134. [doi:10.14279/depositonce-4679](https://doi.org/10.14279/depositonce-4679). Su capacidad por tipo de vía viene de FGSV (2009), *Handbuch für die Bemessung von Straßenverkehrsanlagen*.
- Batselier, J. y Vanhoucke, M. (2015). Construction and evaluation framework for a real-life project database. *International Journal of Project Management*, 33(3), 697–710. [doi:10.1016/j.ijproman.2014.09.004](https://doi.org/10.1016/j.ijproman.2014.09.004). Base DSLIB/PSLIB.
- IFRC/ICRC. *Emergency Items Catalogue* (Standard Products Catalogue). <https://itemscatalogue.redcross.int/>, una ficha por artículo, consultado el 3 de diciembre de 2026. Licencia: <https://itemscatalogue.redcross.int/legal.aspx>.
- INEGI. *Directorio Estadístico Nacional de Unidades Económicas (DENUE)*, 11_2026 (actualización del 25 de noviembre de 2026). <https://www.inegi.org.mx/app/mapa/denue/>. Términos de Libre Uso de la Información del INEGI: <https://www.inegi.org.mx/inegi/terminos.html>.
- OpenStreetMap contributors. Instantánea del 2 de diciembre de 2026 (Overpass API), bajo la Open Database License (ODbL) 1.0: <https://www.openstreetmap.org/copyright>. Los puntos de la demo usan la relación 4851677 (Plaza de los Mártires, vía Nominatim) y el way 96160125 (Paseo Tollocan, MEX 15).
