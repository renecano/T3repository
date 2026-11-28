#!/usr/bin/env python3
"""Generador de datos SINTÉTICOS para pruebas de estrés (Data & QA).

Produce, con semilla fija, los archivos de docs/data-contracts.md a la escala
pedida (10^3 a 10^6) cuando no hay datos reales de ese tamaño. Todo lo que
escribe queda marcado con SYNTHETIC.md: el motor lo etiqueta como no evidencia.

    python3 -I scripts/data/generate_synthetic.py --n 10000
    python3 -I scripts/data/generate_synthetic.py --n 1000000 --kinds nodes,streets

Modelo de cada archivo (n = --n):
  nodos.csv        n intersecciones en una retícula de ceil(sqrt(n)) columnas, separación
                   0.001° (~110 m) desde el centro de Toluca, con jitter de ±0.0002°.
  calles.csv       tramo a la derecha y hacia abajo de cada nodo (m ≈ 2n, conexo sin sentido);
                   distancia haversine; 30 % de un sentido, con dirección al azar.
  capacidades.csv  un arco por sentido de cada calle; capacidad al azar en {600, 1200, 1800,
                   2400} veh/h. NO sigue el método OSM/HCM del contrato: es solo para estrés.
  dag.csv          n vértices 0..n-1 en orden topológico; cada j >= 1 recibe 1-3 arcos desde
                   [j-50, j-1] (m ≈ 2n), Peso = 1-30 días. Desde el vértice 0 se llega a todos.
  suministros.csv  n artículos, Peso_Kg entero 1-50, Valor entero 1-100.
  matriz_tsp.csv   --tsp-size puntos al azar en un cuadrado de 10 km; distancia euclidiana
                   redondeada a metros (simétrica, diagonal 0).
  estaciones.csv   n estaciones al azar dentro de la retícula, Tipo al azar.
  colonias.csv     n colonias con Frecuencia entera 0-1000.

Cada archivo usa su propio generador sembrado con "<seed>:<archivo>", así que su
contenido no depende de qué otros archivos se pidan.
"""

import argparse
import math
import random
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import REPO_ROOT, haversine_m, validate_with_engine, write_csv  # noqa: E402

LAT0, LON0 = 19.2925, -99.6569  # Palacio de Gobierno de Toluca (nodo 1 de data/sample)
STEP_DEG = 0.001
JITTER_DEG = 0.0002
ONE_WAY_RATIO = 0.3
CAPACITIES = (600, 1200, 1800, 2400)
DAG_WINDOW = 50
STATION_TYPES = ("bomberos", "hospital", "policia", "cruz_roja")
ALL_KINDS = ("nodes", "streets", "capacities", "dag", "supplies", "tsp_matrix", "stations", "colonies")


def rng_for(seed, kind):
    return random.Random(f"{seed}:{kind}")


def grid_coords(n, seed):
    rng = rng_for(seed, "nodes")
    cols = math.ceil(math.sqrt(n))
    for i in range(n):
        r, c = divmod(i, cols)
        lat = LAT0 + r * STEP_DEG + rng.uniform(-JITTER_DEG, JITTER_DEG)
        lon = LON0 + c * STEP_DEG + rng.uniform(-JITTER_DEG, JITTER_DEG)
        yield i + 1, round(lat, 7), round(lon, 7)


def gen_nodes(n, seed):
    return ((node_id, lat, lon, "") for node_id, lat, lon in grid_coords(n, seed))


def gen_streets_and_capacities(n, seed):
    """Itera (fila_calle, [filas_capacidad]) para que ambos archivos compartan topología."""
    coords = [(lat, lon) for _, lat, lon in grid_coords(n, seed)]
    cols = math.ceil(math.sqrt(n))
    rng = rng_for(seed, "streets")
    for i in range(n):
        for j in (i + 1 if (i + 1) % cols and i + 1 < n else None, i + cols if i + cols < n else None):
            if j is None:
                continue
            a, b = i, j
            one_way = rng.random() < ONE_WAY_RATIO
            if one_way and rng.random() < 0.5:
                a, b = b, a
            dist = round(haversine_m(*coords[a], *coords[b]), 1)
            cap = rng.choice(CAPACITIES)
            arcs = [(a + 1, b + 1, cap)] if one_way else [(a + 1, b + 1, cap), (b + 1, a + 1, cap)]
            yield (a + 1, b + 1, dist, "True" if one_way else "False"), arcs


def gen_dag(n, seed):
    rng = rng_for(seed, "dag")
    for j in range(1, n):
        lo = max(0, j - DAG_WINDOW)
        for i in sorted(rng.sample(range(lo, j), min(j - lo, rng.randint(1, 3)))):
            yield i, j, rng.randint(1, 30)


def gen_supplies(n, seed):
    rng = rng_for(seed, "supplies")
    return ((f"S{i:07d}", f"Insumo sintético {i}", rng.randint(1, 50), rng.randint(1, 100))
            for i in range(1, n + 1))


def gen_tsp(size, seed):
    rng = rng_for(seed, "tsp_matrix")
    pts = [(rng.uniform(0, 10_000), rng.uniform(0, 10_000)) for _ in range(size)]
    labels = [f"P{i:02d}" for i in range(1, size + 1)]
    header = ["ID", *labels]
    rows = [[labels[r], *(0 if r == c else max(1, round(math.dist(pts[r], pts[c]))) for c in range(size))]
            for r in range(size)]
    return header, rows


def gen_stations(n, seed):
    rng = rng_for(seed, "stations")
    span = math.ceil(math.sqrt(n)) * STEP_DEG
    return ((f"E{i:07d}", f"Estación sintética {i}", rng.choice(STATION_TYPES),
             round(LAT0 + rng.uniform(0, span), 7), round(LON0 + rng.uniform(0, span), 7))
            for i in range(1, n + 1))


def gen_colonies(n, seed):
    rng = rng_for(seed, "colonies")
    return ((f"Colonia sintética {i:07d}", rng.randint(0, 1000)) for i in range(1, n + 1))


def generate(out, n, seed, kinds, tsp_size):
    counts = {}
    if "nodes" in kinds:
        counts["nodos.csv"] = write_csv(out / "nodos.csv", ["ID", "Latitud", "Longitud", "Nombre"],
                                        gen_nodes(n, seed))
    # Dos pasadas del mismo generador determinista: misma topología sin guardar 2n filas en memoria.
    if "streets" in kinds:
        counts["calles.csv"] = write_csv(
            out / "calles.csv", ["Origen_ID", "Destino_ID", "Distancia_Metros", "Es_Un_Sentido"],
            (street for street, _ in gen_streets_and_capacities(n, seed)))
    if "capacities" in kinds:
        counts["capacidades.csv"] = write_csv(
            out / "capacidades.csv", ["Origen_ID", "Destino_ID", "Capacidad"],
            (arc for _, arcs in gen_streets_and_capacities(n, seed) for arc in arcs))
    if "dag" in kinds:
        counts["dag.csv"] = write_csv(out / "dag.csv", ["Origen_ID", "Destino_ID", "Peso"], gen_dag(n, seed))
    if "supplies" in kinds:
        counts["suministros.csv"] = write_csv(out / "suministros.csv", ["ID", "Nombre", "Peso_Kg", "Valor"],
                                              gen_supplies(n, seed))
    if "tsp_matrix" in kinds:
        header, rows = gen_tsp(tsp_size, seed)
        counts["matriz_tsp.csv"] = write_csv(out / "matriz_tsp.csv", header, rows)
    if "stations" in kinds:
        counts["estaciones.csv"] = write_csv(out / "estaciones.csv", ["ID", "Nombre", "Tipo", "Latitud", "Longitud"],
                                             gen_stations(n, seed))
    if "colonies" in kinds:
        counts["colonias.csv"] = write_csv(out / "colonias.csv", ["Colonia", "Frecuencia"], gen_colonies(n, seed))
    return counts


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--n", type=int, required=True, help="tamaño base (10^3 a 10^6)")
    p.add_argument("--seed", type=int, default=42, help="semilla (por defecto 42)")
    p.add_argument("--out", type=Path, help="directorio de salida (por defecto data/large/synthetic_n<n>_s<seed>)")
    p.add_argument("--kinds", default=",".join(ALL_KINDS), help="archivos a generar, separados por coma")
    p.add_argument("--tsp-size", type=int, default=12, help="puntos de la matriz TSP (el reto pide 10-15)")
    p.add_argument("--urban-os", help="ruta al ejecutable urban_os para validar la salida")
    p.add_argument("--no-validate", action="store_true", help="no correr urban_os validate al final")
    args = p.parse_args(argv)

    kinds = {k.strip() for k in args.kinds.split(",") if k.strip()}
    unknown = kinds - set(ALL_KINDS)
    if unknown:
        p.error(f"tipos desconocidos: {', '.join(sorted(unknown))}. Válidos: {', '.join(ALL_KINDS)}")
    if args.n < 2 or args.tsp_size < 2:
        p.error("--n y --tsp-size deben ser >= 2")
    if kinds & {"streets", "capacities"}:
        kinds.add("nodes")  # sus IDs deben existir en nodos.csv del mismo directorio

    out = args.out or REPO_ROOT / "data" / "large" / f"synthetic_n{args.n}_s{args.seed}"
    out.mkdir(parents=True, exist_ok=True)
    start = time.perf_counter()
    counts = generate(out, args.n, args.seed, kinds, args.tsp_size)
    elapsed = time.perf_counter() - start

    command = "python3 -I scripts/data/generate_synthetic.py " + " ".join(argv if argv is not None else sys.argv[1:])
    (out / "SYNTHETIC.md").write_text(
        "# DATOS SINTÉTICOS\n\n"
        "Generados por `scripts/data/generate_synthetic.py` para pruebas de estrés. "
        "**No son evidencia de resultados de la ciudad.**\n\n"
        f"- Comando: `{command}`\n- Semilla: {args.seed}\n- n: {args.n}\n\n"
        "| Archivo | Filas |\n|---|---:|\n" + "".join(f"| `{f}` | {c} |\n" for f, c in counts.items()),
        encoding="utf-8")

    for name, count in counts.items():
        print(f"  {name:<16} {count:>10} filas")
    print(f"Generado en {elapsed:.2f} s -> {out}")
    if not args.no_validate:
        validate_with_engine(out, args.urban_os)


if __name__ == "__main__":
    main()
