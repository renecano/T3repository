# Pruebas de estrés — Data & QA

> ⚠️ **Hasta "Lo que esta campaña no mide", todo usa datos SINTÉTICOS**
> (`scripts/data/generate_synthetic.py`, semilla 42): sirve para ver **cómo escala** cada algoritmo,
> no dice nada sobre la ciudad. Los datos **reales** (OSM, DENUE, DSLIB, catálogo IFRC/ICRC) están
> en [Campaña con datos reales](#campaña-con-datos-reales), con sus propias gráficas (`real_*.png`):
> nunca se mezclan.

Responsable: Alberto Guillen (Data & QA). Campaña `stress-2026-12-02`.

## Cómo se reproduce

```sh
python3 -m venv .venv && .venv/bin/pip install -r requirements-qa.txt
.venv/bin/python scripts/bench.py --campaign stress-2026-12-02
```

`scripts/bench.py` hace todo el proceso:

1. Compila con el preset `release`.
2. Genera los datos, que quedan en `data/large/bench/` y no se versionan.
3. Mide cada algoritmo con `urban_os run --repeat 5 --warmup 1`.
4. Escribe `output/<campaña>/benchmarks.csv`, `entorno.json` y `resumen.md`.
5. Dibuja las gráficas de esta página en `docs/img/`.

Dijkstra sin heap, el peor caso de Dijkstra y el tiempo de solo armar el grafo se miden con
`urban_qa_bench_dijkstra` (`tests/modules/qa/bench_dijkstra.cpp`), que llama a la misma
`run_dijkstra` del motor. La campaña completa tarda ~80 s. `voronoi_locate` y `optimal_bst`
eran stub cuando se corrió `stress-2026-12-02`; se midieron después en una campaña aparte
(ver [Voronoi y ABB óptimo](#voronoi-y-abb-óptimo-sintéticos)).

## Entorno

| CPU | Núcleos | RAM | SO | Compilador | Preset | Commit | Fecha (UTC) |
|---|---:|---:|---|---|---|---|---|
| Apple M1 | 8 | 16 GB | macOS 27.2.1 (arm64) | Apple Clang 21.0.0 (clang-2100.4.1.1) | `release` (`-O3`) | `05b2a59` | 2026-12-02 21:20 |

## Metodología

- **Repeticiones:** 5 medidas por tamaño más 1 de calentamiento. Se reporta la **mediana** y la
  desviación estándar de las 5.
- **Qué incluye cada muestra:** toda la llamada a `run`, es decir, armar las estructuras, el
  algoritmo y la salida, igual que `timing` en el JSON del motor. La lectura de los CSV queda
  fuera.
- **Pico RSS:** es la memoria máxima del proceso completo, medida con `wait4` (macOS y Linux; en Windows no se mide). Incluye cargar los
  CSV y todas las repeticiones, así que es una cota superior de lo que usa el algoritmo.
- **Curvas teóricas:** cada curva es `c·f(n)`, con la constante `c` ajustada por media
  geométrica de `t/f(n)`. Así cada punto pesa igual en la escala log-log.
- **Pendiente log-log:** cuánto crece el tiempo entre el tamaño menor y el mayor (pendiente 1 =
  lineal, 2 = cuadrático).
- **Variación entre corridas:** dos campañas completas del mismo día difirieron hasta ~25 % en los
  tamaños mayores (Kruskal con 10⁶: 474 ms frente a 592 ms). Comparen formas de curva, no
  milisegundos sueltos.

## Resumen

| Algoritmo | Teoría | Tamaños | Pendiente medida | ¿Sigue la teoría? |
|---|---|---|---:|---|
| `dijkstra` (min-heap), retícula | O((V+E) log V) | V = 10³ … 10⁶ | 1.01–1.03 | **Sí, por debajo de la cota.** Crece casi lineal: el heap se queda chico (1 350 entradas con V = 10⁶) y armar el grafo es ~55 % del tiempo. |
| Dijkstra sin heap (referencia QA), retícula | O(V²) | V = 10³ … 10⁵ | 1.90 | **Sí.** Con V = 10⁵ tarda 4.7 s, contra 18 ms con heap (257×). |
| Dijkstra, grafo completo al azar | heap O(E log V) vs. O(V²) | V = 251 … 4 001 | 2.03 / 1.95 | **Empate.** Armar el grafo es ~83 % del tiempo y casi ninguna relajación mejora, así que el heap hace pocas inserciones. |
| Dijkstra, grafo completo adversarial | heap Θ(V² log V) vs. O(V²) | V = 251 … 4 001 | 2.16 / 2.05 | **Sí.** El heap pierde 10.7× en total (74× sin contar armar el grafo): toda relajación mejora y hay ~V²/2 inserciones. |
| `dag_shortest_path` | O(V+E) | V = 10³ … 10⁶ | 1.00 | **Sí, exacto.** `t/(V+E)` se mantiene entre 0.98 y 1.05 veces el valor del primer punto. |
| `kruskal` | O(E log E) | E = 1.9·10³ … 2·10⁶ | 1.07 | **Sí.** E log E predice 1.09 en este rango. |
| `max_flow_edmonds_karp` | O(V·E²) | V = 10³ … 10⁶ | 1.07 | **Muy por debajo de la cota.** Solo hubo k = 2–7 caminos aumentantes, así que el costo real es O(k·(V+E)). |
| `knapsack_01` | O(n·W) | n o W = 10³ … 5·10⁴ | 1.09 / 1.09 | **Sí.** Es lineal en n y lineal en W por separado; el pico de memoria (393 MB) ≈ n·W·8 B. |
| `tsp_branch_and_bound` | O(n!) peor caso | n = 10 … 15 | — | **Exponencial, pero la poda ahorra 98.2–99.999 %** frente a (n−1)!. De n = 10 a 15 el tiempo crece 215× mientras (n−1)! crece 240 240×. |

## Gráficas

### Dijkstra con min-heap

![Dijkstra con min-heap](img/bench_dijkstra.png)

Ir de una esquina a la opuesta cuesta lo mismo que un destino inalcanzable, porque la esquina
opuesta es casi lo último que se extrae: el recorrido toca prácticamente toda la retícula. La
curva queda por debajo de (V+E) log V por dos razones:

- **El heap se queda chico.** El frente de búsqueda de una retícula es de O(√V) nodos: 1 350
  entradas como máximo con V = 10⁶. Cada operación cuesta log(√V), no log V.
- **Armar el grafo pesa mucho.** Ese paso es O(V+E), con un mapa hash de ID a posición, y se lleva
  ~55 % del tiempo.

### Con heap vs. sin heap: cuándo gana cada uno

![Dijkstra con heap vs. sin heap](img/bench_dijkstra_heap_vs_naive.png)

- **Grafo ralo** (retícula, E ≈ 2V): **el heap gana por mucho.** Hace O(V log V) contra V². Con
  V = 10⁵, sin contar armar el grafo: 7 ms contra 4.6 s.
- **Grafo completo con pesos al azar:** **empate.** Los dos tienen que leer los E = V²/2 arcos,
  que es lo mismo que armar el grafo (~83 % del tiempo). Con pesos al azar casi ninguna
  relajación mejora una distancia, así que el heap recibe pocas inserciones y su log V casi no
  se nota.
- **Grafo completo adversarial:** **gana el O(V²).** Los pesos son w(i,i+1) = 1 y w(i,j) = 2n − 2i,
  así que cada esquina que se fija mejora la distancia de todas las siguientes. El heap recibe
  ~V²/2 inserciones y paga Θ(V² log V): 1 453 ms contra 20 ms sin contar armar el grafo, con
  V = 4 001.

**Regla:** con E = O(V), heap. Con E = Θ(V²) y muchas mejoras por relajación, búsqueda lineal. La
red vial real es rala, con grado medio ~2–4, así que el motor usa bien el heap.

### Camino mínimo en DAG

![DAG](img/bench_dag_shortest_path.png)

### Kruskal

![Kruskal](img/bench_kruskal.png)

### Edmonds-Karp

![Edmonds-Karp](img/bench_edmonds_karp.png)

O(V·E²) es la cota del peor caso: O(V·E) aumentos por O(E) cada BFS. Aquí la fuente es una
esquina de la retícula, con solo 2 calles. El corte mínimo tiene 1 a 3 arcos y basta con
k = 2 a 7 caminos aumentantes, así que el tiempo es k BFS de O(V+E). La línea verde, c·k·(V+E)
con el k medido, sigue los puntos; la naranja muestra cuánto sobreestima la cota.

### Mochila 0/1

![Mochila](img/bench_knapsack.png)

Duplicar n duplica el tiempo, y duplicar W también. Es **pseudo-polinomial**: polinomial en el
*valor* de W, pero W ocupa solo log₂ W bits de la entrada, así que es exponencial en el tamaño de
la entrada. En los tamaños grandes `t/(n·W)` sube ~1.4×, porque la tabla (hasta 400 MB) ya no cabe
en caché y manda el ancho de banda de memoria.

### TSP con ramificación y poda

![TSP](img/bench_tsp.png)

La poda no cambia la clase de complejidad: cada punto más multiplica el tiempo por 1.8 a 4.8. Lo que
hace es dejar el árbol explorado en una fracción mínima del árbol completo. Cada n usa una matriz
al azar distinta, y por eso el crecimiento no es parejo, por ejemplo de 11 a 12 puntos.

## Tablas completas

Fuente: `output/stress-2026-12-02/benchmarks.csv` (todas las filas tienen `sintetico = True`).

#### Dijkstra (motor, `urban_os run`), retícula, esquina 1 → esquina n

| n | m | Mediana (ms) | Desv. (ms) | Pico RSS (MB) | Extracciones del heap | Heap máx. |
|---:|---:|---:|---:|---:|---:|---:|
| 1 000 | 1 936 | 0.172 | 0.006 | 2.8 | 857 | 50 |
| 3 000 | 5 890 | 0.528 | 0.016 | 3.7 | 3 118 | 78 |
| 10 000 | 19 800 | 1.704 | 0.158 | 7.3 | 11 440 | 144 |
| 30 000 | 59 653 | 4.822 | 0.049 | 14.9 | 29 053 | 245 |
| 100 000 | 199 367 | 17.214 | 0.289 | 44.1 | 99 084 | 431 |
| 300 000 | 598 904 | 53.738 | 1.060 | 152.9 | 296 787 | 756 |
| 1 000 000 | 1 998 000 | 214.654 | 24.264 | 485.9 | 1 148 912 | 1 350 |

#### Dijkstra, destino inalcanzable · retícula (ms, mediana de 5)

| V | E | con heap | sin heap | solo armar el grafo | heap − grafo | sin heap − grafo |
|---:|---:|---:|---:|---:|---:|---:|
| 1 001 | 1 936 | 0.188 | 0.742 | 0.131 | 0.057 | 0.610 |
| 3 001 | 5 890 | 0.540 | 5.745 | 0.399 | 0.140 | 5.346 |
| 10 001 | 19 800 | 1.703 | 58.428 | 1.007 | 0.696 | 57.421 |
| 30 001 | 59 653 | 5.176 | 463.022 | 3.127 | 2.048 | 459.895 |
| 100 001 | 199 367 | 18.098 | 4 655.310 | 10.742 | 7.356 | 4 644.568 |
| 300 001 | 598 904 | 56.660 | — | 34.529 | 22.132 | — |
| 1 000 001 | 1 998 000 | 207.646 | — | 114.236 | 93.410 | — |

#### Dijkstra, destino inalcanzable · denso al azar (ms, mediana de 5)

| V | E | con heap | sin heap | solo armar el grafo | heap − grafo | sin heap − grafo |
|---:|---:|---:|---:|---:|---:|---:|
| 251 | 31 125 | 0.568 | 0.687 | 0.417 | 0.151 | 0.270 |
| 501 | 124 750 | 2.210 | 1.848 | 1.549 | 0.660 | 0.299 |
| 1 001 | 499 500 | 9.263 | 9.646 | 7.381 | 1.882 | 2.264 |
| 2 001 | 1 999 000 | 38.074 | 39.406 | 33.218 | 4.856 | 6.188 |
| 4 001 | 7 998 000 | 154.807 | 151.786 | 127.779 | 27.028 | 24.007 |

#### Dijkstra, destino inalcanzable · denso adversarial (ms, mediana de 5)

| V | E | con heap | sin heap | solo armar el grafo | heap − grafo | sin heap − grafo |
|---:|---:|---:|---:|---:|---:|---:|
| 251 | 31 125 | 3.968 | 0.509 | 0.409 | 3.559 | 0.100 |
| 501 | 124 750 | 17.738 | 1.944 | 1.687 | 16.050 | 0.257 |
| 1 001 | 499 500 | 79.044 | 8.174 | 7.673 | 71.371 | 0.500 |
| 2 001 | 1 999 000 | 378.498 | 37.469 | 32.429 | 346.069 | 5.040 |
| 4 001 | 7 998 000 | 1 581.340 | 148.321 | 128.746 | 1 452.594 | 19.575 |

#### Camino mínimo en DAG, vértice 0 → n−1

| n | m | Mediana (ms) | Desv. (ms) | Pico RSS (MB) | Relajaciones |
|---:|---:|---:|---:|---:|---:|
| 1 000 | 1 985 | 0.174 | 0.024 | 2.9 | 1 374 |
| 3 000 | 5 971 | 0.549 | 0.022 | 3.9 | 4 255 |
| 10 000 | 19 967 | 1.726 | 0.092 | 7.3 | 14 163 |
| 30 000 | 60 075 | 5.125 | 0.066 | 16.6 | 42 449 |
| 100 000 | 200 286 | 17.300 | 0.472 | 46.3 | 141 797 |
| 300 000 | 600 704 | 54.395 | 3.436 | 135.9 | 425 438 |
| 1 000 000 | 2 000 130 | 178.936 | 14.901 | 441.9 | 1 417 568 |

#### Kruskal + Union-Find, retícula

| n | m | Mediana (ms) | Desv. (ms) | Pico RSS (MB) | Aristas descartadas |
|---:|---:|---:|---:|---:|---:|
| 1 000 | 1 936 | 0.377 | 0.029 | 3.7 | 937 |
| 3 000 | 5 890 | 1.179 | 0.090 | 6.1 | 2 891 |
| 10 000 | 19 800 | 3.397 | 0.274 | 14.3 | 9 801 |
| 30 000 | 59 653 | 10.730 | 0.200 | 45.5 | 29 654 |
| 100 000 | 199 367 | 36.968 | 2.834 | 128.2 | 99 368 |
| 300 000 | 598 904 | 136.202 | 30.894 | 376.1 | 298 905 |
| 1 000 000 | 1 998 000 | 591.755 | 56.045 | 1 249.5 | 998 001 |

#### Edmonds-Karp, esquina 1 → esquina n (m = arcos dirigidos)

| n | m | Mediana (ms) | Desv. (ms) | Pico RSS (MB) | Caminos aumentantes k | BFS |
|---:|---:|---:|---:|---:|---:|---:|
| 1 000 | 3 301 | 0.364 | 0.008 | 3.1 | 4 | 5 |
| 3 000 | 10 021 | 1.191 | 0.144 | 4.8 | 6 | 7 |
| 10 000 | 33 646 | 2.999 | 0.124 | 8.9 | 2 | 3 |
| 30 000 | 101 488 | 9.687 | 0.244 | 23.4 | 3 | 4 |
| 100 000 | 339 156 | 32.650 | 0.495 | 68.5 | 2 | 3 |
| 300 000 | 1 018 636 | 131.508 | 13.384 | 223.2 | 4 | 5 |
| 1 000 000 | 3 397 601 | 586.654 | 23.857 | 743.2 | 7 | 8 |

#### Mochila 0/1, varía n con W = 1000

| n (artículos) | W (kg) | n·W | Mediana (ms) | Desv. (ms) | Pico RSS (MB) |
|---:|---:|---:|---:|---:|---:|
| 1 000 | 1 000 | 1 000 000 | 0.462 | 0.019 | 9.9 |
| 2 000 | 1 000 | 2 000 000 | 0.921 | 0.294 | 17.7 |
| 5 000 | 1 000 | 5 000 000 | 2.727 | 0.721 | 41.3 |
| 10 000 | 1 000 | 10 000 000 | 6.237 | 0.710 | 80.4 |
| 20 000 | 1 000 | 20 000 000 | 13.473 | 2.109 | 158.9 |
| 50 000 | 1 000 | 50 000 000 | 33.001 | 0.255 | 393.4 |

#### Mochila 0/1, varía W con n = 1000

| n (artículos) | W (kg) | n·W | Mediana (ms) | Desv. (ms) | Pico RSS (MB) |
|---:|---:|---:|---:|---:|---:|
| 1 000 | 1 000 | 1 000 000 | 0.458 | 0.011 | 9.9 |
| 1 000 | 2 000 | 2 000 000 | 1.197 | 0.373 | 17.6 |
| 1 000 | 5 000 | 5 000 000 | 2.975 | 0.309 | 40.5 |
| 1 000 | 10 000 | 10 000 000 | 7.875 | 1.571 | 78.8 |
| 1 000 | 20 000 | 20 000 000 | 14.091 | 0.810 | 155.2 |
| 1 000 | 50 000 | 50 000 000 | 32.142 | 1.240 | 384.2 |

#### TSP por ramificación y poda (matriz simétrica, puntos al azar en 10 km)

| n | Mediana (ms) | Desv. (ms) | Explorados | Podadas | (n−1)! | Ahorro vs (n−1)! | Ahorro vs árbol completo |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 10 | 0.236 | 0.091 | 6 590 | 5 039 | 362 880 | 98.1840 % | 99.3319 % |
| 11 | 1.134 | 0.035 | 29 944 | 23 301 | 3 628 800 | 99.1748 % | 99.6964 % |
| 12 | 2.030 | 0.053 | 49 895 | 40 462 | 39 916 800 | 99.8750 % | 99.9540 % |
| 13 | 8.656 | 0.313 | 198 220 | 163 499 | 479 001 600 | 99.9586 % | 99.9848 % |
| 14 | 21.555 | 0.409 | 491 012 | 410 894 | 6 227 020 800 | 99.9921 % | 99.9971 % |
| 15 | 50.757 | 0.589 | 1 137 238 | 972 660 | 87 178 291 200 | 99.9987 % | 99.9995 % |

### Voronoi y ABB óptimo (sintéticos)

Campaña `stress-2026-12-03-sectorizacion`, misma máquina, `--repeat 5 --warmup 1`:

```sh
.venv/bin/python scripts/bench.py --only voronoi_locate,optimal_bst --campaign stress-2026-12-03-sectorizacion
```

![Voronoi](img/bench_voronoi.png)

![ABB óptimo](img/bench_optimal_bst.png)

Tabla copiada sin cambios de `output/stress-2026-12-03-sectorizacion/resumen.md`:

| Algoritmo | Impl. | Caso | n | m | Mediana (ms) | Desv. (ms) | Pico (MB) | Métricas |
|---|---|---|---:|---:|---:|---:|---:|---|
| voronoi_locate | motor | una consulta | 1000 | 0 | 0.0054 | 0.0006 | 2.5 |  |
| voronoi_locate | motor | una consulta | 10000 | 0 | 0.0478 | 0.0001 | 5.59 |  |
| voronoi_locate | motor | una consulta | 100000 | 0 | 0.4936 | 0.0027 | 30.08 |  |
| voronoi_locate | motor | una consulta | 1000000 | 0 | 5.3419 | 0.2157 | 224.05 |  |
| optimal_bst | motor | frecuencias al azar | 125 | 0 | 0.2732 | 0.0024 | 2.53 | optimal_cost=5.529678904950748, balanced_cost=6.002254701292056, relative_improvement=0.07873304614007481 |
| optimal_bst | motor | frecuencias al azar | 250 | 0 | 2.4896 | 0.0097 | 3.3 | optimal_cost=6.520464923840753, balanced_cost=7.0188482638143945, relative_improvement=0.07100642744238428 |
| optimal_bst | motor | frecuencias al azar | 500 | 0 | 22.4760 | 0.1031 | 6.36 | optimal_cost=7.486149895430046, balanced_cost=7.979637412021422, relative_improvement=0.06184335090814164 |
| optimal_bst | motor | frecuencias al azar | 1000 | 0 | 206.2540 | 8.8515 | 18.12 | optimal_cost=8.449595280255053, balanced_cost=8.955972468154448, relative_improvement=0.05654072628069873 |
| optimal_bst | motor | frecuencias al azar | 2000 | 0 | 1864.6224 | 265.8171 | 64.61 | optimal_cost=9.452339420787329, balanced_cost=9.950829406428173, relative_improvement=0.05009532022715846 |

Una primera corrida de esta campaña dio, en n = 2000, una desviación mucho mayor que la mediana
(una muestra anómala, probablemente del sistema); se repitió completa y la tabla es la de la
repetición.

## Observaciones de QA

- **Memoria de Kruskal en 10⁶.** El pico es de 1 249 MB, contra 486 MB de Dijkstra con los mismos
  archivos de entrada (`nodos.csv` y `calles.csv`). Con `--repeat 1 --no-export`, Kruskal llega a
  832 MB, y con 6 corridas a ~1 065 MB. La diferencia sale de la solución, que incluye las
  999 999 aristas del MST (el JSON pesa 117 MB), y al repetir parece convivir más de una copia.
  Sigue siendo O(V+E): **no es un bug**, pero en una laptop de 8 GB conviene saberlo. Mismo patrón
  en Edmonds-Karp: 743 MB, con la lista de flujos por arco.
- **No se encontraron problemas de rendimiento:** todos los algoritmos crecen como su cota o por
  debajo.

## Lo que esta campaña no mide

- Ningún dato real: esos van en la [campaña con datos reales](#campaña-con-datos-reales).
- Una sola máquina (Apple M1) y un solo compilador. La sección 9.2 del reporte técnico tiene
  mediciones en Windows con GCC.
- Una sola instancia por tamaño de TSP y de mochila. Otras matrices u otros pesos pueden podar
  más o menos.
- El pico RSS es del proceso completo, no solo del algoritmo.
- En Windows `bench.py` no mide la RAM total (`ram_gb` queda vacío en `entorno.json`) ni el pico
  RSS (`memoria_pico_mb` queda vacío): Python no tiene `wait4` ahí. El tiempo sí se mide igual.

## Campaña con datos reales

Lo que pide la rúbrica: datasets masivos de fuentes oficiales. Mismo `scripts/bench.py`, campaña
aparte (`--real`): sus filas tienen `sintetico = False` y sus gráficas son `docs/img/real_*.png`.

```sh
.venv/bin/python scripts/bench.py --real     # compila Release, mide, grafica y escribe las tablas de abajo
.venv/bin/python scripts/bench.py --replot output/real-<fecha>   # solo regrafica y reescribe tablas
```

Si falta la red de estrés de OSM o DSLIB (no se versionan), el script los genera con
`osm_ingest.py all --area toluca_metepec_estres` y `dslib_dag.py all`. Necesita red.

### Datos

| Algoritmo | Dataset | Fuente | Qué se mide |
|---|---|---|---|
| `dijkstra` | `data/osm/toluca_metepec_demo` y `data/large/toluca_metepec_estres` | OpenStreetMap (ODbL) | 10 pares origen–destino al azar por red (semilla 42, mayor componente débilmente conexa) y el recorrido completo con heap, sin heap y solo armar el grafo |
| `kruskal` | las mismas dos redes | OpenStreetMap (ODbL) | la red completa |
| `max_flow_edmonds_karp` | las mismas dos redes (`capacidades.csv`) | OSM + tabla de capacidades HCM/MATSim | los mismos 10 pares |
| `dag_shortest_path` | DSLIB C2025-27 (demo) y C2019-22 *BAM deelproject 1* (estrés) | DSLIB (Batselier y Vanhoucke 2015) | camino crítico `INICIO → FIN` |
| `voronoi_locate` | `data/denue/toluca_metepec` (todas las estaciones) | INEGI DENUE 11_2026 | 100 puntos de emergencia al azar (semilla 42) en el rectángulo de estrés |
| `optimal_bst` | `data/colonias/demo` y `data/colonias/toluca_metepec` (todas) | INEGI DENUE 11_2026 | el ABB óptimo y el balanceado |
| `tsp_branch_and_bound` | recortes de 10 a 14 puntos de `data/tsp/hospitales_publicos_toluca` (las primeras k etiquetas; el origen siempre es bomberos de Toluca) | OSM + DENUE | nodos explorados y ramas podadas |
| `knapsack_01` | `data/suministros` | catálogo IFRC/ICRC | capacidades de los 3 vehículos del mismo catálogo (1 000, 8 000 y 16 000 kg) |

### Metodología

- Preset `release`, `--repeat 10 --warmup 2` por corrida, mediana y desviación de las 10.
- `--max-memory-mb 4096` en cada corrida del motor, para que quepa en una laptop de 8 GB. En macOS el
  motor no aplica el tope (lo dice la captura); por eso la tabla trae el pico RSS medido.
- Cada muestra es la llamada completa a `run` (armar estructuras, algoritmo y solución), sin leer el
  CSV.
- Todas las tablas y gráficas salen de `output/<campaña>/benchmarks.csv`. Las tablas de abajo las
  escribe el script entre marcadores: ningún número está escrito a mano.
- **Capturas:** la primera corrida de cada algoritmo se guarda en `output/<campaña>/capturas/` y se
  convierte en imagen (`docs/img/real_captura_*.png`) con el texto sin editar (solo se parten las
  líneas largas). El motor recibe rutas relativas al repositorio para que la salida no lleve
  carpetas personales.

### Gráficas

![Dijkstra con datos reales](img/real_dijkstra.png)

![Kruskal, Edmonds-Karp y DAG con datos reales](img/real_grafos.png)

![Voronoi y ABB óptimo con datos reales](img/real_sectorizacion.png)

![TSP con la matriz real](img/real_tsp.png)

![Mochila con el catálogo real](img/real_knapsack.png)

### Capturas de las corridas

![Captura de dijkstra](img/real_captura_dijkstra.png)

![Captura de kruskal](img/real_captura_kruskal.png)

![Captura de max_flow_edmonds_karp](img/real_captura_max_flow_edmonds_karp.png)

![Captura de dag_shortest_path](img/real_captura_dag_shortest_path.png)

![Captura de voronoi_locate](img/real_captura_voronoi_locate.png)

![Captura de optimal_bst](img/real_captura_optimal_bst.png)

![Captura de tsp_branch_and_bound](img/real_captura_tsp_branch_and_bound.png)

![Captura de knapsack_01](img/real_captura_knapsack_01.png)

### Tablas (generadas)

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

### Observaciones de QA (datos reales)

- **Edmonds-Karp no se parece a su cota.** O(V·E²) supone muchos caminos aumentantes; en las dos
  redes hay entre 1 y 5 por par. La columna "ns por (V+E)" casi no cambia entre pares con k distinta
  ni entre la red demo y la de estrés: el tiempo lo domina armar la red residual, que es O(V+E), y
  no los caminos.
- **Con heap contra sin heap.** En el recorrido completo, la versión sin heap crece como V² y la
  diferencia aumenta con el tamaño de la red (tabla "Contra la alternativa simple").
- **TSP.** Con la matriz real, el tiempo crece entre 2.7 y 4.3 veces por punto agregado, mientras
  (n−1)! crece entre 10 y 13 veces: la poda corta casi todo el árbol.
- **Mochila.** Los 15 artículos del catálogo pesan 1 023 kg, así que en los dos camiones caben
  todos: esas corridas miden el tiempo O(n·W), no una decisión.
- **Kruskal y DAG.** Solo hay dos tamaños reales de cada uno, así que la recta ajustada pasa por
  ambos puntos por construcción. El cociente de tiempos contra el de la cota (tabla "Contra la
  complejidad teórica") es la comparación útil. En el DAG los tiempos son de décimas de
  milisegundo y pesa el costo fijo.

### Límites

- Una sola máquina (Apple M1) y un compilador.
- Los pares y puntos son al azar con semilla fija: otra semilla da otros tiempos individuales, no
  otra tendencia.
- Las redes de OSM y el DENUE son instantáneas (fechas en cada `SOURCE.md`); regenerarlas otro día
  puede dar otros tamaños.
