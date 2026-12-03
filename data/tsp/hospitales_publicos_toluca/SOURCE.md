# SOURCE — matriz del TSP `hospitales_publicos_toluca`

Generado por `scripts/data/tsp_matrix.py`; no se edita a mano.

Recorrido de abasto que sale de la Coordinación Municipal de Protección Civil y Bomberos de Toluca y visita todos los hospitales públicos (SCIAN 622112 y 622312) del área de la demo de OSM.

## Fuentes y licencia

- Red vial: `data/osm/toluca_metepec_demo` (© colaboradores de OpenStreetMap, ODbL 1.0; ver su `SOURCE.md`).
- Puntos: `data/denue/toluca_metepec` (Fuente: INEGI, DENUE; ver su `SOURCE.md`).
- Esta matriz es una base de datos derivada de OpenStreetMap: se distribuye bajo la
  **ODbL 1.0** (ver `data/osm/README.md`). Es una transformación del equipo T3, no de
  INEGI ni de OpenStreetMap.

## Entradas

| Archivo | SHA-256 |
|---|---|
| `data/osm/toluca_metepec_demo/nodos.csv` | `bd0418b1bc25a2fd` |
| `data/osm/toluca_metepec_demo/calles.csv` | `e955c10718139ab0` |
| `data/denue/toluca_metepec/estaciones.csv` | `4e1cd1206395fc5a` |
| `data/denue/toluca_metepec/estaciones_fuente.csv` | `8abf411adc3c019f` |

## Método

1. Puntos: origen `2498804` y las estaciones con clase SCIAN 622112, 622312 dentro del rectángulo `toluca_metepec_demo` (`osm_areas.json`), ordenadas por ID.
2. Cada punto se ajusta al nodo más cercano (haversine) de la componente fuertemente conexa más
   grande de la red dirigida, para que toda pareja tenga ruta. `puntos.csv` trae el nodo y la
   distancia de ajuste, que **no** se suma a la matriz.
3. `d(i, j)` = `urban_os run dijkstra` (el Dijkstra en C++ del motor) del nodo de `i` al de `j`
   sobre la misma red, respetando los sentidos (metros, 2 decimales): una corrida por par.
   La matriz no es simétrica: las calles de un sentido cambian la ida y la vuelta.

## Generación

- Comando: `python -I scripts/data/tsp_matrix.py --urban-os build/release/bin/urban_os.exe`
- Script: commit base `d1a13ef`, SHA-256 de `tsp_matrix.py` `b13e55592102c93a`, de `tsp_points.json` `1d8b7650135c4b92`

## Conteos

| Medida | Valor |
|---|---:|
| puntos | 14 |
| nodos de la red | 9543 |
| nodos en la componente fuertemente conexa más grande | 9360 |
| ajuste máximo al nodo (m) | 191.3 |
| pares con ida distinta de la vuelta | 91 de 91 |
| distancia mínima fuera de la diagonal (m) | 191.14 |
| distancia máxima (m) | 9938.82 |
| corridas de `urban_os run dijkstra` | 182 |
