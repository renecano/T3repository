#!/usr/bin/env python3
"""Puntos de la demo con datos reales: de coordenadas citables a nodos de la red (René Cano).

La demo (scripts/demo.py) corre dijkstra, kruskal, max_flow_edmonds_karp y voronoi_locate
sobre la red vial de OpenStreetMap de data/osm/toluca_metepec_demo y las estaciones del
DENUE de data/denue/toluca_metepec. Sus parámetros (nodos y coordenadas) no se eligen a
mano: salen de la sección `demo_points` de scripts/demo_scenarios.json con estas reglas.

  * Centro de Toluca: centroide de la Plaza de los Mártires (relación 4851677 de OSM).
    Fuente del flujo máximo = el nodo de la red más cercano (haversine). Punto de
    emergencia de voronoi_locate = la misma coordenada.
  * Salida hacia la autopista México–Toluca: el punto más al este, dentro del área de la
    demo, de Paseo Tollocan con `ref` MEX 15 (way 96160125 de OSM). Sumidero = el nodo más
    cercano que sea alcanzable desde la fuente en el grafo dirigido de capacidades.csv; si
    el más cercano no lo es, se reporta y se usa el alcanzable más cercano.
  * Dijkstra: de los bomberos de Toluca (DENUE 2498804) al hospital público más cercano por
    calle, con el mismo ajuste a nodos que scripts/data/tsp_matrix.py (data/tsp: puntos.csv
    y la fila del origen en matriz_tsp.csv).

    python -I scripts/demo_points.py           # imprime los puntos y la regla
    python -I scripts/demo_points.py --check   # código != 0 si demo_scenarios.json no coincide

Solo biblioteca estándar. La corre ctest (demo.points_rule).
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import sys
from collections import deque
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SCENARIOS = REPO / "scripts" / "demo_scenarios.json"
EARTH_RADIUS_M = 6371008.8  # el mismo radio que el motor (docs/data-contracts.md)


def haversine_m(lat1: float, lon1: float, lat2: float, lon2: float) -> float:
    p1, p2 = math.radians(lat1), math.radians(lat2)
    h = math.sin((p2 - p1) / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(math.radians(lon2 - lon1) / 2) ** 2
    return 2 * EARTH_RADIUS_M * math.asin(math.sqrt(h))


def read_rows(path: Path) -> list[dict[str, str]]:
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def nearest(nodes: dict[int, tuple[float, float, str]], lat: float, lon: float, among=None) -> tuple[float, int]:
    """(distancia en metros, nodo) del nodo más cercano; empate: el menor ID."""
    ids = nodes if among is None else among
    return min((haversine_m(lat, lon, nodes[n][0], nodes[n][1]), n) for n in ids)


def reachable(arcs: dict[int, list[int]], source: int) -> set[int]:
    seen, queue = {source}, deque([source])
    while queue:
        for nxt in arcs.get(queue.popleft(), []):
            if nxt not in seen:
                seen.add(nxt)
                queue.append(nxt)
    return seen


def compute(points: dict) -> dict:
    net = REPO / points["red"]
    nodes = {int(r["ID"]): (float(r["Latitud"]), float(r["Longitud"]), r["Nombre"])
             for r in read_rows(net / "nodos.csv")}
    arcs: dict[int, list[int]] = {}
    for r in read_rows(net / "capacidades.csv"):
        arcs.setdefault(int(r["Origen_ID"]), []).append(int(r["Destino_ID"]))

    centro, salida = points["centro_toluca"], points["salida_mex15"]
    d_src, source = nearest(nodes, centro["lat"], centro["lon"])
    d_sink, sink = nearest(nodes, salida["lat"], salida["lon"])
    from_source = reachable(arcs, source)
    nearest_sink = {"nodo": sink, "ajuste_m": round(d_sink, 1), "alcanzable": sink in from_source}
    if sink not in from_source:
        d_sink, sink = nearest(nodes, salida["lat"], salida["lon"], among=from_source)

    tsp = REPO / points["tsp"]
    labels = {r["Etiqueta"]: r for r in read_rows(tsp / "puntos.csv")}
    origin = points["bomberos_denue"]
    row = next(r for r in read_rows(tsp / "matriz_tsp.csv") if r["ID"] == origin)
    meters, hospital = min((float(v), k) for k, v in row.items() if k not in ("ID", origin))
    return {
        "max_flow": {"source": source, "source_m": round(d_src, 1), "source_name": nodes[source][2],
                     "sink": sink, "sink_m": round(d_sink, 1), "sink_name": nodes[sink][2],
                     "nearest_sink": nearest_sink, "reachable_nodes": len(from_source), "nodes": len(nodes)},
        "voronoi": {"lat": centro["lat"], "lon": centro["lon"]},
        "dijkstra": {"origin": int(labels[origin]["Nodo_OSM"]), "destination": int(labels[hospital]["Nodo_OSM"]),
                     "hospital": hospital, "hospital_name": labels[hospital]["Nombre"], "matrix_m": meters},
    }


def scenario(spec: dict, algorithm: str) -> dict:
    return next(s for s in spec["scenarios"] if s["algorithm"] == algorithm)


def check(spec: dict, got: dict) -> list[str]:
    """Diferencias entre los parámetros del JSON y los que da la regla."""
    want = {
        "max_flow_edmonds_karp": {"source": str(got["max_flow"]["source"]), "sink": str(got["max_flow"]["sink"])},
        "voronoi_locate": {"lat": str(got["voronoi"]["lat"]), "lon": str(got["voronoi"]["lon"])},
        "dijkstra": {"origin": str(got["dijkstra"]["origin"]), "destination": str(got["dijkstra"]["destination"])},
    }
    errors = []
    for algorithm, params in want.items():
        actual = scenario(spec, algorithm)["params"]
        for key, value in params.items():
            if actual.get(key) != value:
                errors.append(f"{algorithm}.{key}: el JSON dice {actual.get(key)!r}; la regla da {value!r}")
    expected = scenario(spec, "dijkstra")["expect"].get("solution.distance_m")
    if expected is not None and not math.isclose(expected, got["dijkstra"]["matrix_m"], abs_tol=0.005):
        errors.append(f"dijkstra: el JSON espera {expected} m; la matriz del TSP dice {got['dijkstra']['matrix_m']} m")
    return errors


def main(argv: list[str] | None = None) -> int:
    sys.stdout.reconfigure(errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true", help="falla si demo_scenarios.json no sigue la regla")
    args = parser.parse_args(argv)
    spec = json.loads(SCENARIOS.read_text(encoding="utf-8"))
    got = compute(spec["demo_points"])
    mf, dj = got["max_flow"], got["dijkstra"]
    print(f"Fuente del flujo: nodo {mf['source']} ({mf['source_name']}), a {mf['source_m']} m del centro")
    ns = mf["nearest_sink"]
    if not ns["alcanzable"]:
        print(f"El nodo más cercano a la salida, {ns['nodo']} (a {ns['ajuste_m']} m), no es alcanzable desde la"
              " fuente en el grafo dirigido.")
    print(f"Sumidero: nodo {mf['sink']} ({mf['sink_name']}), a {mf['sink_m']} m de la salida;"
          f" alcanzables desde la fuente: {mf['reachable_nodes']} de {mf['nodes']} nodos")
    print(f"voronoi_locate: lat={got['voronoi']['lat']} lon={got['voronoi']['lon']}")
    print(f"Dijkstra: nodo {dj['origin']} -> {dj['destination']} (hospital {dj['hospital']}, {dj['hospital_name']}),"
          f" {dj['matrix_m']} m en la matriz del TSP")
    if args.check:
        errors = check(spec, got)
        for e in errors:
            print(f"ERROR: {e}")
        print("Resultado: " + ("los parámetros de la demo siguen la regla." if not errors else "no coinciden."))
        return 1 if errors else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
