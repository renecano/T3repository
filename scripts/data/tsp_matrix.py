#!/usr/bin/env python3
"""Matriz del TSP con distancias reales por calle (OSM) entre estaciones del DENUE (Data & QA).

Toma un conjunto de tsp_points.json: estaciones de data/denue (origen + clases
SCIAN) que caen dentro del rectángulo de una red de data/osm. Ajusta cada punto
al nodo más cercano de la componente fuertemente conexa más grande de la red
dirigida (así toda pareja tiene ruta), corre Dijkstra desde cada punto y escribe
matriz_tsp.csv según docs/data-contracts.md (metros; asimétrica por las calles
de un sentido), más puntos.csv (de dónde sale cada etiqueta) y SOURCE.md.
Termina con `urban_os validate`.

    python -I scripts/data/tsp_matrix.py                         # conjunto por defecto
    python -I scripts/data/tsp_matrix.py --check-engine          # además compara cada par con `urban_os run dijkstra`
"""

import argparse
import csv
import hashlib
import heapq
import json
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import REPO_ROOT, find_urban_os, haversine_m, validate_with_engine, write_csv  # noqa: E402

SCRIPT_PATH = Path(__file__).resolve()
CONFIG_PATH = SCRIPT_PATH.parent / "tsp_points.json"
AREAS_PATH = SCRIPT_PATH.parent / "osm_areas.json"
DEFAULT_SET = "hospitales_publicos_toluca"
MIN_POINTS, MAX_POINTS = 10, 15  # rango del reto; lo valida el algoritmo (docs/data-contracts.md)
POINTS_HEADER = ["Etiqueta", "DENUE_ID", "Nombre", "Tipo", "CODIGO_ACT", "Latitud", "Longitud", "Nodo_OSM",
                 "Ajuste_m"]


class TspDataError(Exception):
    """Error de datos que debe detener el script con un mensaje claro."""


def read_rows(path):
    with Path(path).open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f))


def load_network(net_dir):
    """Nodos {id: (lat, lon)} y adyacencia dirigida {id: [(vecino, metros)]} de nodos.csv/calles.csv."""
    nodes = {int(r["ID"]): (float(r["Latitud"]), float(r["Longitud"])) for r in read_rows(Path(net_dir) / "nodos.csv")}
    adj = {n: [] for n in nodes}
    for r in read_rows(Path(net_dir) / "calles.csv"):
        a, b, d = int(r["Origen_ID"]), int(r["Destino_ID"]), float(r["Distancia_Metros"])
        adj[a].append((b, d))
        if r["Es_Un_Sentido"].strip().lower() != "true":
            adj[b].append((a, d))
    return nodes, adj


def largest_scc(adj):
    """Componente fuertemente conexa más grande (Kosaraju iterativo). Empate: la del menor ID."""
    order, seen = [], set()
    for start in sorted(adj):
        if start in seen:
            continue
        seen.add(start)
        stack = [(start, iter(adj[start]))]
        while stack:
            node, it = stack[-1]
            for nxt, _ in it:
                if nxt not in seen:
                    seen.add(nxt)
                    stack.append((nxt, iter(adj[nxt])))
                    break
            else:
                stack.pop()
                order.append(node)
    radj = {n: [] for n in adj}
    for a, outs in adj.items():
        for b, _ in outs:
            radj[b].append(a)
    best, assigned = set(), set()
    for start in reversed(order):
        if start in assigned:
            continue
        comp, stack = {start}, [start]
        assigned.add(start)
        while stack:
            for prev in radj[stack.pop()]:
                if prev not in assigned:
                    assigned.add(prev)
                    comp.add(prev)
                    stack.append(prev)
        if len(comp) > len(best) or (len(comp) == len(best) and min(comp) < min(best)):
            best = comp
    return best


def dijkstra(adj, source):
    dist = {source: 0.0}
    heap = [(0.0, source)]
    while heap:
        d, u = heapq.heappop(heap)
        if d > dist[u]:
            continue
        for v, w in adj[u]:
            nd = d + w
            if nd < dist.get(v, float("inf")):
                dist[v] = nd
                heapq.heappush(heap, (nd, v))
    return dist


def select_points(spec, areas):
    stations = {r["ID"]: r for r in read_rows(REPO_ROOT / spec["estaciones"] / "estaciones.csv")}
    trace = {r["ID"]: r for r in read_rows(REPO_ROOT / spec["estaciones"] / "estaciones_fuente.csv")}
    south, west, north, east = spec.get("bbox") or areas[spec["area"]]["bbox"]

    def inside(sid):
        s = stations[sid]
        return south <= float(s["Latitud"]) <= north and west <= float(s["Longitud"]) <= east

    origin = spec["origen"]
    if origin not in stations:
        raise TspDataError(f"el origen {origin} no está en {spec['estaciones']}/estaciones.csv")
    if not inside(origin):
        raise TspDataError(f"el origen {origin} está fuera del área {spec.get('area', spec.get('bbox'))}")
    classes = set(spec["clases"])
    rest = sorted((sid for sid in stations if sid != origin and trace[sid]["CODIGO_ACT"] in classes and inside(sid)),
                  key=int)
    points = [origin, *rest]
    if not MIN_POINTS <= len(points) <= MAX_POINTS:
        raise TspDataError(f"el conjunto tiene {len(points)} puntos; el reto pide {MIN_POINTS} a {MAX_POINTS}")
    return [(sid, stations[sid], trace[sid]) for sid in points]


def snap(points, nodes, component):
    """Nodo más cercano (haversine) de la componente; empate: el menor ID."""
    snapped = []
    for sid, station, trace in points:
        lat, lon = float(station["Latitud"]), float(station["Longitud"])
        dist, node = min((haversine_m(lat, lon, *nodes[n]), n) for n in component)
        snapped.append((sid, station, trace, node, dist))
    nodes_used = [s[3] for s in snapped]
    if len(set(nodes_used)) != len(nodes_used):
        raise TspDataError("dos puntos quedaron en el mismo nodo de la red; la matriz tendría un 0 fuera de la diagonal")
    return snapped


def build_matrix(adj, snapped):
    matrix = []
    for _, _, _, source, _ in snapped:
        dist = dijkstra(adj, source)
        matrix.append([dist[target] for _, _, _, target, _ in snapped])
    return matrix


def check_engine(net_dir, snapped, matrix, urban_os=None, tolerance_m=0.01):
    """Compara cada par con `urban_os run dijkstra` sobre la misma red. Devuelve (pares, diferencia máxima)."""
    exe = find_urban_os(urban_os)
    if exe is None or not exe.exists():
        raise TspDataError("no encontré urban_os para --check-engine")
    worst, pairs = 0.0, 0
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        for i, (_, _, _, a, _) in enumerate(snapped):
            for j, (_, _, _, b, _) in enumerate(snapped):
                if i == j:
                    continue
                for f in out.glob("*.json"):
                    f.unlink()
                cmd = [str(exe), "run", "dijkstra", "--input", str(net_dir), "--param", f"origin={a}",
                       "--param", f"destination={b}", "--repeat", "1", "--out", str(out)]
                done = subprocess.run(cmd, capture_output=True)
                files = sorted(out.glob("*.json"))
                if done.returncode != 0 or not files:
                    raise TspDataError(f"urban_os falló en {a} -> {b} (código {done.returncode})")
                solution = json.loads(files[-1].read_text(encoding="utf-8"))["solution"]
                if not solution["reachable"]:
                    raise TspDataError(f"el motor no encontró ruta {a} -> {b}")
                diff = abs(solution["distance_m"] - matrix[i][j])
                worst = max(worst, diff)
                pairs += 1
                if diff > tolerance_m:
                    raise TspDataError(f"{a} -> {b}: motor {solution['distance_m']} m, script {matrix[i][j]} m")
    return pairs, worst


def _display(path):
    try:
        return Path(path).resolve().relative_to(REPO_ROOT).as_posix()
    except ValueError:
        return Path(path).name


def sha256_of(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def _git_commit():
    try:
        out = subprocess.run(["git", "-C", str(REPO_ROOT), "rev-parse", "--short", "HEAD"],
                             capture_output=True, text=True, check=True)
        return out.stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "desconocido"


def write_source(out_dir, name, spec, stats, engine, command):
    net, st = REPO_ROOT / spec["red"], REPO_ROOT / spec["estaciones"]
    lines = [
        f"# SOURCE — matriz del TSP `{name}`",
        "",
        "Generado por `scripts/data/tsp_matrix.py`; no se edita a mano.",
        "",
        spec["descripcion"],
        "",
        "## Fuentes y licencia",
        "",
        f"- Red vial: `{spec['red']}` (© colaboradores de OpenStreetMap, ODbL 1.0; ver su `SOURCE.md`).",
        f"- Puntos: `{spec['estaciones']}` (Fuente: INEGI, DENUE; ver su `SOURCE.md`).",
        "- Esta matriz es una base de datos derivada de OpenStreetMap: se distribuye bajo la",
        "  **ODbL 1.0** (ver `data/osm/README.md`). Es una transformación del equipo T3, no de",
        "  INEGI ni de OpenStreetMap.",
        "",
        "## Entradas",
        "",
        "| Archivo | SHA-256 |",
        "|---|---|",
        *[f"| `{_display(p)}` | `{sha256_of(p)[:16]}` |"
          for p in (net / "nodos.csv", net / "calles.csv", st / "estaciones.csv", st / "estaciones_fuente.csv")],
        "",
        "## Método",
        "",
        f"1. Puntos: origen `{spec['origen']}` y las estaciones con clase SCIAN "
        f"{', '.join(spec['clases'])} dentro del rectángulo `{spec.get('area', spec.get('bbox'))}`"
        " (`osm_areas.json`), ordenadas por ID.",
        "2. Cada punto se ajusta al nodo más cercano (haversine) de la componente fuertemente conexa más",
        "   grande de la red dirigida, para que toda pareja tenga ruta. `puntos.csv` trae el nodo y la",
        "   distancia de ajuste, que **no** se suma a la matriz.",
        "3. `d(i, j)` = Dijkstra del nodo de `i` al de `j` respetando los sentidos (metros, 2 decimales).",
        "   La matriz no es simétrica: las calles de un sentido cambian la ida y la vuelta.",
        "",
        "## Generación",
        "",
        f"- Comando: `{command}`",
        f"- Script: commit base `{_git_commit()}`, SHA-256 de `tsp_matrix.py` `{sha256_of(SCRIPT_PATH)[:16]}`,"
        f" de `tsp_points.json` `{sha256_of(CONFIG_PATH)[:16]}`",
        "",
        "## Conteos",
        "",
        "| Medida | Valor |",
        "|---|---:|",
        *[f"| {k} | {v} |" for k, v in stats.items()],
    ]
    if engine:
        lines += ["", f"Verificación con el motor (`--check-engine`): {engine[0]} pares iguales a "
                      f"`urban_os run dijkstra`, diferencia máxima {engine[1]:.4f} m."]
    (Path(out_dir) / "SOURCE.md").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def build(name=DEFAULT_SET, out_dir=None, validate=True, urban_os=None, engine_check=False, command="",
          config_path=CONFIG_PATH):
    with Path(config_path).open(encoding="utf-8") as f:
        spec = json.load(f)["conjuntos"][name]
    with AREAS_PATH.open(encoding="utf-8") as f:
        areas = json.load(f)
    nodes, adj = load_network(REPO_ROOT / spec["red"])
    component = largest_scc(adj)
    snapped = snap(select_points(spec, areas), nodes, component)
    matrix = build_matrix(adj, snapped)
    out_dir = Path(out_dir) if out_dir else REPO_ROOT / spec["out"]

    labels = [s[0] for s in snapped]
    write_csv(out_dir / "matriz_tsp.csv", ["ID", *labels],
              ([labels[i], *(f"{d:.2f}" for d in row)] for i, row in enumerate(matrix)))
    write_csv(out_dir / "puntos.csv", POINTS_HEADER,
              ([sid, sid, st["Nombre"], st["Tipo"], tr["CODIGO_ACT"], st["Latitud"], st["Longitud"], node,
                f"{d:.1f}"] for sid, st, tr, node, d in snapped))
    n = len(labels)
    asym = sum(1 for i in range(n) for j in range(i + 1, n) if f"{matrix[i][j]:.2f}" != f"{matrix[j][i]:.2f}")
    stats = {
        "puntos": n,
        "nodos de la red": len(nodes),
        "nodos en la componente fuertemente conexa más grande": len(component),
        "ajuste máximo al nodo (m)": f"{max(s[4] for s in snapped):.1f}",
        "pares con ida distinta de la vuelta": f"{asym} de {n * (n - 1) // 2}",
        "distancia mínima fuera de la diagonal (m)": f"{min(min(r[j] for j in range(n) if j != i) for i, r in enumerate(matrix)):.2f}",
        "distancia máxima (m)": f"{max(max(r) for r in matrix):.2f}",
    }
    engine = check_engine(REPO_ROOT / spec["red"], snapped, matrix, urban_os) if engine_check else None
    write_source(out_dir, name, spec, stats, engine, command)
    print(f"  {n} puntos -> {out_dir / 'matriz_tsp.csv'}")
    for k, v in stats.items():
        print(f"  {k}: {v}")
    if engine:
        print(f"  motor: {engine[0]} pares, diferencia máxima {engine[1]:.4f} m")
    if validate:
        validate_with_engine(out_dir, urban_os)
    return labels, matrix, snapped, stats


def main(argv=None):
    sys.stdout.reconfigure(errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--set", default=DEFAULT_SET, help="conjunto de tsp_points.json")
    parser.add_argument("--out", help="carpeta de salida (por defecto la del conjunto)")
    parser.add_argument("--check-engine", action="store_true", help="compara cada par con urban_os run dijkstra")
    parser.add_argument("--urban-os", help="ejecutable para validar y comparar")
    parser.add_argument("--no-validate", action="store_true")
    args = parser.parse_args(argv)
    command = "python -I scripts/data/tsp_matrix.py " + " ".join(argv if argv is not None else sys.argv[1:])
    try:
        build(args.set, args.out, not args.no_validate, args.urban_os, args.check_engine, command.strip())
    except (TspDataError, KeyError) as err:
        sys.exit(f"ERROR: {err}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
