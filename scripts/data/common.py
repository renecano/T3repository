"""Utilidades compartidas por los scripts de datos de Data & QA.

Solo biblioteca estándar. Los scripts de esta carpeta la importan con
`sys.path.insert(0, carpeta_del_script)` para que funcionen también con `python -I`.
"""

import csv
import math
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
EARTH_RADIUS_M = 6_371_008.8  # radio medio terrestre (IUGG), el mismo de docs/data-contracts.md


def haversine_m(lat1, lon1, lat2, lon2):
    """Distancia de gran círculo en metros entre dos puntos WGS84 en grados."""
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dp, dl = p2 - p1, math.radians(lon2 - lon1)
    a = math.sin(dp / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dl / 2) ** 2
    return 2 * EARTH_RADIUS_M * math.asin(math.sqrt(a))


def write_csv(path, header, rows):
    """Escribe un CSV UTF-8 con LF. Devuelve el número de filas de datos."""
    path.parent.mkdir(parents=True, exist_ok=True)
    count = 0
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(header)
        for row in rows:
            writer.writerow(row)
            count += 1
    return count


def find_urban_os(explicit=None):
    """Ruta del ejecutable urban_os: argumento, variable URBAN_OS, build/*/bin o PATH."""
    if explicit:
        return Path(explicit)
    if os.environ.get("URBAN_OS"):
        return Path(os.environ["URBAN_OS"])
    exe = "urban_os.exe" if os.name == "nt" else "urban_os"
    for candidate in sorted((REPO_ROOT / "build").glob(f"*/bin/**/{exe}")):
        return candidate
    found = shutil.which("urban_os")
    return Path(found) if found else None


def validate_with_engine(data_dir, urban_os=None, extra_args=()):
    """Corre `urban_os validate --input data_dir` y termina el script si el contrato falla.

    Es la verificación final: lo que generan los scripts debe pasar los mismos
    cargadores que usa el motor (docs/data-contracts.md).
    """
    exe = find_urban_os(urban_os)
    if exe is None or not exe.exists():
        sys.exit("ERROR: no encontré urban_os para validar. Compila el motor o usa --urban-os <ruta> "
                 "(o --no-validate si de verdad no quieres validar).")
    cmd = [str(exe), "validate", "--input", str(data_dir), *extra_args]
    print("$ " + " ".join(cmd), flush=True)
    result = subprocess.run(cmd)
    if result.returncode != 0:
        sys.exit(f"ERROR: urban_os validate falló (código {result.returncode}) sobre {data_dir}")
