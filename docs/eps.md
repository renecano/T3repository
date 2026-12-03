# Diagramas Entradas – Procesos – Salidas (EPS)

Diagramas en Mermaid (GitHub los dibuja directamente). Describen el **contrato**
de cada algoritmo según su registro en `src/modules/*/*_module.cpp` y
`docs/data-contracts.md`. Los procesos de cada algoritmo son la estructura
esperada: cada ingeniero ajusta su diagrama al implementar y lo justifica en su PR.

## General

```mermaid
flowchart LR
    subgraph E["Entradas"]
        F1[("CSV de entrada<br/>nodos · calles · capacidades · dag<br/>suministros · matriz_tsp · estaciones · colonias")]
        A1["Comando o menú<br/>algoritmo · --input · --file<br/>--param · --repeat · --warmup"]
    end

    subgraph P["Procesos"]
        P1["CLI<br/>parseo de argumentos<br/>o menú interactivo"]
        P2["Registro<br/>busca el algoritmo y valida<br/>parámetros (tipo, requeridos, defaults)"]
        P3["Cargadores<br/>lector CSV por streaming<br/>validación y referencias cruzadas"]
        P4["Registros planos<br/>vectores de records<br/>(Dataset)"]
        P5["Algoritmo<br/>construye sus estructuras<br/>(grafo, heap, tablas...) y resuelve"]
        P6["Timer<br/>steady_clock · warmup + N corridas<br/>mediana · mín · máx"]
        P7["Result<br/>solución · métricas · memoria estimada<br/>tamaño (n, m) · entorno"]
    end

    subgraph S["Salidas"]
        S1["Consola<br/>resumen, tiempos, advertencias"]
        S2[("output/#lt;algoritmo#gt;_#lt;timestamp#gt;.json")]
        S3[("output/benchmarks.csv<br/>(acumulativo)")]
        S4["Código de salida<br/>0 ok · 2 uso · 3 datos<br/>4 no implementado · 5 algoritmo"]
    end

    A1 --> P1 --> P2
    F1 --> P3
    P2 -->|entradas declaradas| P3 --> P4 --> P5
    P6 -.mide.-> P5
    P5 --> P7
    P7 --> S1
    P7 --> S2
    P7 --> S3
    P1 --> S4
```

---

## Módulo 2 – Ruteo de emergencias

### `dijkstra`

```mermaid
flowchart LR
    subgraph E["Entradas"]
        E1[("nodos.csv")]
        E2[("calles.csv<br/>distancia (m) · Es_Un_Sentido")]
        E3["origin, destination<br/>(IDs de nodo)"]
    end
    subgraph P["Procesos"]
        P1["Mapear IDs a índices densos"]
        P2["Lista de adyacencia propia (Core 1)<br/>True: 1 arco · False: 2 arcos<br/>(confirmado con el profesor)"]
        P3["Min-heap propio<br/>extraer mínimo · relajar aristas"]
        P4["Reconstruir ruta<br/>con predecesores"]
    end
    subgraph S["Salidas"]
        S1["Distancia mínima (m)"]
        S2["Ruta: lista de IDs<br/>o 'sin ruta'"]
        S3["Métricas: extracciones, relajaciones<br/>Tiempo · memoria estimada"]
    end
    E1 --> P1
    E2 --> P2
    P1 --> P2 --> P3
    E3 --> P3
    P3 --> P4 --> S1
    P4 --> S2
    P3 --> S3
```

### `dag_shortest_path`

```mermaid
flowchart LR
    subgraph E["Entradas"]
        E1[("dag.csv<br/>dependencias de obras públicas<br/>Peso = duración (días)")]
        E2["source · target (opcional)<br/>mode = shortest | critical"]
    end
    subgraph P["Procesos"]
        P1["Lista de adyacencia<br/>+ grados de entrada"]
        P2["Orden topológico<br/>(Kahn o DFS)"]
        P3{"¿Ciclo?"}
        P4["Relajar arcos en orden topológico<br/>min (shortest) o max (critical)"]
        P5["Reconstruir camino(s)"]
    end
    subgraph S["Salidas"]
        S1["Costo y camino por destino"]
        S2["Orden topológico"]
        S3["Error algorithm_error (código 5)<br/>vértices sin orden + uno del ciclo<br/>nunca resultado parcial"]
    end
    E1 --> P1 --> P2 --> P3
    P3 -->|sí| S3
    P3 -->|no| P4
    E2 --> P4 --> P5 --> S1
    P2 --> S2
```

## Módulo 3 – Infraestructura y evacuación

### `kruskal`

```mermaid
flowchart LR
    subgraph E["Entradas"]
        E1[("nodos.csv")]
        E2[("calles.csv<br/>(sin sentido)")]
    end
    subgraph P["Procesos"]
        P1["Lista de aristas no dirigidas"]
        P2["Ordenar por peso"]
        P3["Union-Find propio<br/>unión por rango + compresión"]
        P4["Aceptar arista si une<br/>componentes distintas"]
    end
    subgraph S["Salidas"]
        S1["Aristas del MST<br/>(o bosque si no es conexo)"]
        S2["Presupuesto total<br/>(suma de pesos)"]
        S3["Métricas: aristas descartadas"]
    end
    E1 --> P1
    E2 --> P1 --> P2 --> P4
    P3 <--> P4
    P4 --> S1
    P4 --> S2
    P4 --> S3
```

### `max_flow_edmonds_karp`

```mermaid
flowchart LR
    subgraph E["Entradas"]
        E1[("nodos.csv")]
        E2[("capacidades.csv<br/>OSM: carriles × capacidad/carril (HCM)<br/>arcos dirigidos · veh/h")]
        E3["source, sink<br/>(IDs de nodo)"]
    end
    subgraph P["Procesos"]
        P1["Grafo residual<br/>con arcos inversos"]
        P2["BFS: camino aumentante<br/>más corto en aristas"]
        P3["Aumentar flujo por el<br/>cuello de botella"]
        P4["Corte mínimo:<br/>alcanzables desde source"]
    end
    subgraph S["Salidas"]
        S1["Flujo máximo (veh/h)"]
        S2["Flujo por arco"]
        S3["Corte mínimo"]
        S4["Métricas: caminos aumentantes"]
    end
    E1 --> P1
    E2 --> P1
    E3 --> P2
    P1 --> P2 --> P3 --> P2
    P2 -->|sin camino| P4
    P3 --> S1
    P3 --> S2
    P4 --> S3
    P2 --> S4
```

## Módulo 4 – Logística operativa

### `knapsack_01`

```mermaid
flowchart LR
    subgraph E["Entradas"]
        E1[("suministros.csv<br/>Peso_Kg (entero) · Valor")]
        E2["capacity W (kg)"]
    end
    subgraph P["Procesos"]
        P1["Validar W > 0"]
        P2["Tabla DP (n+1) × (W+1)<br/>tomar / no tomar"]
        P3["Reconstrucción hacia atrás"]
    end
    subgraph S["Salidas"]
        S1["Valor máximo"]
        S2["Suministros elegidos<br/>y peso usado"]
        S3["Memoria de la tabla"]
    end
    E1 --> P2
    E2 --> P1 --> P2 --> P3
    P3 --> S1
    P3 --> S2
    P2 --> S3
```

### `tsp_branch_and_bound`

```mermaid
flowchart LR
    subgraph E["Entradas"]
        E1[("matriz_tsp.csv<br/>n × n · n en 10..15")]
    end
    subgraph P["Procesos"]
        P1["Validar 10 ≤ n ≤ 15"]
        P2["Cota inferior por nodo<br/>(p. ej. reducción de matriz)"]
        P3["Ramificar: siguiente<br/>punto no visitado"]
        P4{"cota ≥ mejor<br/>costo conocido?"}
        P5["Podar rama"]
        P6["Actualizar mejor recorrido"]
    end
    subgraph S["Salidas"]
        S1["Recorrido óptimo y costo"]
        S2["Métricas obligatorias:<br/>pruned_branches · explored_nodes"]
    end
    E1 --> P1 --> P2 --> P3 --> P4
    P4 -->|sí| P5 --> P3
    P4 -->|no| P6 --> P3
    P6 --> S1
    P5 --> S2
```

## Módulo 5 – Sectorización

### `voronoi_locate`

```mermaid
flowchart LR
    subgraph E["Entradas"]
        E1[("estaciones.csv<br/>demo: derivado de nodos.csv<br/>real: DENUE")]
        E2["lat, lon<br/>punto de emergencia"]
    end
    subgraph P["Procesos"]
        P1["Validar rangos de coordenadas"]
        P2["Proyectar lat/lon a metros<br/>(equirectangular local o UTM 14N)<br/>distancia euclidiana"]
        P3["Ubicar celda de Voronoi<br/>= estación más cercana"]
        P4["Desempate documentado"]
    end
    subgraph S["Salidas"]
        S1["Estación asignada"]
        S2["Distancia al punto"]
        S3["Siguiente más cercana (opcional)"]
    end
    E1 --> P2
    E2 --> P1 --> P2 --> P3 --> P4
    P4 --> S1
    P3 --> S2
    P3 --> S3
```

### `optimal_bst`

```mermaid
flowchart LR
    subgraph E["Entradas"]
        E1[("colonias.csv<br/>Colonia · Frecuencia")]
    end
    subgraph P["Procesos"]
        P1["Ordenar claves<br/>(bytes UTF-8)"]
        P2["DP de costo esperado<br/>(Gilbert-Moore / Knuth)"]
        P3["Tabla de raíces → árbol"]
        P4["ABB balanceado con las<br/>mismas claves"]
        P5["Costo esperado de ambos"]
    end
    subgraph S["Salidas"]
        S1["Estructura del árbol óptimo"]
        S2["Métricas obligatorias:<br/>optimal_cost · balanced_cost · mejora"]
    end
    E1 --> P1 --> P2 --> P3 --> S1
    P1 --> P4 --> P5
    P3 --> P5 --> S2
```
