#!/usr/bin/env python3
"""Deriva data/demo/estaciones.csv de los nodos del profesor (Data & QA).

Elige los nodos cuyo Nombre contiene una palabra clave de servicio de emergencia
y les asigna su Tipo. Así no se fija ningún ID en el código: con los datos del
profesor salen los nodos 7 (Hospital General), 9 (Estación de Bomberos Sur) y
14 (Cruz Roja), y el mismo script sirve para otro nodos.csv con nombres.
Las coordenadas se copian tal cual (texto original, sin reformatear).

    python3 -I scripts/data/make_demo_stations.py            # regenera y valida
    python3 -I scripts/data/make_demo_stations.py --check    # falla si el versionado está desactualizado
"""

import argparse
import csv
import io
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import REPO_ROOT, validate_with_engine  # noqa: E402

# Tipo -> palabra clave buscada en Nombre (sin distinguir mayúsculas). El orden decide empates.
KEYWORDS = {"bomberos": "bomberos", "cruz_roja": "cruz roja", "hospital": "hospital"}
HEADER = ["ID", "Nombre", "Tipo", "Latitud", "Longitud"]


def derive(nodes_path):
    """Devuelve (filas de estaciones, cuántos nodos no eran estación)."""
    rows, skipped = [], 0
    with nodes_path.open(encoding="utf-8-sig", newline="") as f:
        for node in csv.DictReader(f):
            name = node["Nombre"].casefold()
            kind = next((k for k, word in KEYWORDS.items() if word in name), None)
            if kind is None:
                skipped += 1
                continue
            rows.append([node["ID"], node["Nombre"], kind, node["Latitud"], node["Longitud"]])
    return rows, skipped


def render(rows):
    buf = io.StringIO()
    writer = csv.writer(buf, lineterminator="\n")
    writer.writerow(HEADER)
    writer.writerows(rows)
    return buf.getvalue()


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--nodes", type=Path, default=REPO_ROOT / "data" / "sample" / "nodos.csv")
    p.add_argument("--out", type=Path, default=REPO_ROOT / "data" / "demo" / "estaciones.csv")
    p.add_argument("--check", action="store_true", help="no escribe; falla si --out no coincide")
    p.add_argument("--urban-os", help="ruta al ejecutable urban_os para validar la salida")
    p.add_argument("--no-validate", action="store_true")
    args = p.parse_args(argv)

    rows, skipped = derive(args.nodes)
    if not rows:
        sys.exit(f"ERROR: ningún nodo de {args.nodes} coincide con {sorted(KEYWORDS.values())}")
    text = render(rows)
    for row in rows:
        print(f"  estación {row[0]:>6}  {row[2]:<10} {row[1]}")
    print(f"{len(rows)} estaciones, {skipped} nodos descartados por no ser servicio de emergencia")

    if args.check:
        current = args.out.read_text(encoding="utf-8") if args.out.exists() else None
        if current != text:
            sys.exit(f"ERROR: {args.out} está desactualizado; corre make_demo_stations.py sin --check")
        print(f"{args.out} está al día")
    else:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(text, encoding="utf-8", newline="")
        print(f"Escrito {args.out}")
    if not args.no_validate:
        validate_with_engine(args.out.parent, args.urban_os)


if __name__ == "__main__":
    main()
