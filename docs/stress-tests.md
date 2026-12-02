# Pruebas de estrés — Data & QA

> ⚠️ **Todo lo de este documento usa datos SINTÉTICOS** (`scripts/data/generate_synthetic.py`,
> semilla 42). Sirve para ver **cómo escala** cada algoritmo, no dice nada sobre la ciudad.
> Los resultados con datos reales (OSM, DENUE) van aparte, cuando existan, y nunca en las
> mismas gráficas.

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
`run_dijkstra` del motor. `voronoi_locate` y `optimal_bst` se omiten con un aviso porque
siguen como stub. La campaña completa tarda ~80 s.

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

- Ningún dato real: OSM y DENUE van en `data/osm-ingest` y `data/denue-ingest`.
- Una sola máquina (Apple M1) y un solo compilador. La sección 9.2 del reporte técnico tiene
  mediciones en Windows con GCC.
- Una sola instancia por tamaño de TSP y de mochila. Otras matrices u otros pesos pueden podar
  más o menos.
- El pico RSS es del proceso completo, no solo del algoritmo.
- En Windows `bench.py` no mide la RAM total (`ram_gb` queda vacío en `entorno.json`) ni el pico
  RSS (`memoria_pico_mb` queda vacío): Python no tiene `wait4` ahí. El tiempo sí se mide igual.
