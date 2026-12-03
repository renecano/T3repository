#!/usr/bin/env python3
"""DENUE de INEGI -> estaciones.csv (hospitales, ambulancias y bomberos) (Data & QA).

Lee la descarga masiva del DENUE (los .zip de un estado, tal como los entrega
INEGI, sin descomprimir) por streaming, elige los establecimientos de las clases
SCIAN y municipios de denue_stations.json y escribe estaciones.csv según
docs/data-contracts.md, más estaciones_fuente.csv (clase y municipio de cada
estación) y SOURCE.md (fuente, licencia, transformaciones y conteos). Termina
corriendo `urban_os validate`.

    python -I scripts/data/denue_ingest.py                       # data/raw/denue/*_csv.zip
    python -I scripts/data/denue_ingest.py --zip a.zip --zip b.zip --out data/denue/otra

El CSV del DENUE viene en Latin-1 (ISO-8859-1); el script lo convierte a UTF-8.
Si encuentra caracteres de control C1 (0x80-0x9F), que en Windows-1252 serían
letras, lo reporta: indicaría que la codificación real es otra.
"""

import argparse
import csv
import hashlib
import io
import json
import re
import subprocess
import sys
import zipfile
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import REPO_ROOT, validate_with_engine, write_csv  # noqa: E402

SCRIPT_PATH = Path(__file__).resolve()
CONFIG_PATH = SCRIPT_PATH.parent / "denue_stations.json"
DEFAULT_RAW = REPO_ROOT / "data" / "raw" / "denue"
DEFAULT_OUT = REPO_ROOT / "data" / "denue" / "toluca_metepec"
ENCODING = "latin-1"
REQUIRED = ("ID", "NOM_ESTAB", "CODIGO_ACT", "NOMBRE_ACT", "CVE_ENT", "CVE_MUN", "MUNICIPIO", "LATITUD",
            "LONGITUD")
STATIONS_HEADER = ["ID", "Nombre", "Tipo", "Latitud", "Longitud"]
TRACE_HEADER = ["ID", "Tipo", "CODIGO_ACT", "NOMBRE_ACT", "CVE_MUN", "MUNICIPIO"]
C1 = re.compile("[\x80-\x9f]")


class DenueError(Exception):
    """Error de datos que debe detener el script con un mensaje claro."""


def load_config(path=CONFIG_PATH):
    with Path(path).open(encoding="utf-8") as f:
        config = json.load(f)
    by_class = {}
    for kind, rule in config["tipos"].items():
        for code in rule["clases"]:
            if code in by_class:
                raise DenueError(f"la clase {code} está en dos tipos: {by_class[code][0]} y {kind}")
            by_class[code] = (kind, [w.casefold() for w in rule.get("nombre_contiene", [])])
    places = {(m["cve_ent"], m["cve_mun"]): m["nombre"] for m in config["municipios"]}
    return config, by_class, places


def csv_member(archive):
    members = [n for n in archive.namelist() if n.startswith("conjunto_de_datos/") and n.endswith(".csv")]
    if len(members) != 1:
        raise DenueError(f"{archive.filename}: se esperaba un CSV en conjunto_de_datos/, hay {len(members)}")
    return members[0]


def read_metadata(archive):
    """Campos `Clave: valor` de metadatos/*.txt (Title, Modified, License...)."""
    meta = {}
    for name in archive.namelist():
        if name.startswith("metadatos/") and name.endswith(".txt"):
            text = archive.read(name).decode("utf-8-sig", errors="replace")
            for line in text.splitlines():
                key, sep, value = line.partition(":")
                if sep and key.strip() and " " not in key.strip():
                    meta.setdefault(key.strip(), value.strip())
    return meta


def sha256_of(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as f:
        while chunk := f.read(1 << 20):
            digest.update(chunk)
    return digest.hexdigest()


def clean_text(value):
    return " ".join(value.split())


def parse_coordinate(value, low, high):
    try:
        x = float(value)
    except ValueError:
        return None
    return x if low <= x <= high else None


def select_stations(zip_paths, by_class, places):
    """Recorre los CSV y devuelve (estaciones, trazas, conteos, metadatos por archivo)."""
    stations, trace, stats, metas = {}, {}, Counter(), []
    for zip_path in zip_paths:
        with zipfile.ZipFile(zip_path) as archive:
            metas.append((Path(zip_path), read_metadata(archive)))
            with archive.open(csv_member(archive)) as raw:
                reader = csv.DictReader(io.TextIOWrapper(raw, encoding=ENCODING, newline=""))
                missing = [c for c in REQUIRED if c not in (reader.fieldnames or [])]
                if missing:
                    raise DenueError(f"{zip_path}: faltan columnas {missing}")
                for row in reader:
                    stats["filas leídas"] += 1
                    if C1.search(row["NOM_ESTAB"]):
                        stats["nombres con caracteres C1 (revisar codificación)"] += 1
                    place = places.get((row["CVE_ENT"].strip(), row["CVE_MUN"].strip()))
                    if place is None:
                        continue
                    stats[f"establecimientos en {place}"] += 1
                    rule = by_class.get(row["CODIGO_ACT"].strip())
                    if rule is None:
                        continue
                    kind, words = rule
                    name = clean_text(row["NOM_ESTAB"])
                    if words and not any(w in name.casefold() for w in words):
                        stats[f"{kind}: clase {row['CODIGO_ACT']} sin {'/'.join(words)} en el nombre (descartado)"] += 1
                        continue
                    lat = parse_coordinate(row["LATITUD"].strip(), -90, 90)
                    lon = parse_coordinate(row["LONGITUD"].strip(), -180, 180)
                    if lat is None or lon is None:
                        stats[f"{kind}: coordenadas inválidas (descartado)"] += 1
                        continue
                    station_id = row["ID"].strip()
                    if not station_id or station_id in stations:
                        stats["ID vacío o repetido (descartado)"] += 1
                        continue
                    stations[station_id] = (station_id, name, kind, row["LATITUD"].strip(), row["LONGITUD"].strip())
                    trace[station_id] = (station_id, kind, row["CODIGO_ACT"].strip(), clean_text(row["NOMBRE_ACT"]),
                                         row["CVE_MUN"].strip(), place)
                    stats[f"{kind}: {place}"] += 1
    order = sorted(stations, key=lambda s: (int(s) if s.isdigit() else float("inf"), s))
    coords = Counter((s[3], s[4]) for s in stations.values())
    stats["estaciones que comparten coordenada con otra"] = sum(n for n in coords.values() if n > 1)
    return [stations[i] for i in order], [trace[i] for i in order], stats, metas


def _git_commit():
    try:
        out = subprocess.run(["git", "-C", str(REPO_ROOT), "rev-parse", "--short", "HEAD"],
                             capture_output=True, text=True, check=True)
        return out.stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "desconocido"


def write_source(out_dir, zip_paths, metas, config, stats, command):
    title = next((m.get("Title") for _, m in metas if m.get("Title")), "DENUE")
    modified = next((m.get("Modified") for _, m in metas if m.get("Modified")), "no registrada")
    license_text = next((m.get("License") for _, m in metas if m.get("License")),
                        "Términos de Libre Uso de la Información del INEGI")
    kinds = config["tipos"]
    lines = [
        "# SOURCE — estaciones de emergencia del DENUE",
        "",
        "Generado por `scripts/data/denue_ingest.py`; no se edita a mano.",
        "",
        "## Fuente y licencia",
        "",
        f"- **Fuente: INEGI, {title}** (actualización {modified}).",
        f"- Licencia: {license_text}.",
        "- Este archivo es una **transformación del equipo T3**, no de INEGI: se eligieron",
        "  establecimientos por municipio, clase SCIAN y (para bomberos) nombre, se convirtió",
        "  el texto de Latin-1 a UTF-8, se normalizaron los espacios del nombre y se",
        "  renombraron las columnas al contrato (`ID`, `Nombre`, `Tipo`, `Latitud`, `Longitud`).",
        "  No representa una postura oficial de INEGI.",
        "",
        "## Archivos de entrada",
        "",
        "| Archivo | Bytes | SHA-256 |",
        "|---|---:|---|",
        *[f"| `{p.name}` | {p.stat().st_size} | `{sha256_of(p)}` |" for p in zip_paths],
        "",
        "## Selección",
        "",
        "Municipios: " + ", ".join(f"{m['nombre']} ({m['cve_ent']}{m['cve_mun']})" for m in config["municipios"]) + ".",
        "",
        "| `Tipo` | Clases SCIAN | Además, el nombre contiene |",
        "|---|---|---|",
        *[f"| `{k}` | {', '.join(r['clases'])} | {', '.join(r.get('nombre_contiene', [])) or '—'} |"
          for k, r in kinds.items()],
        "",
        "Códigos y fuentes: `data/README.md`, sección *INEGI DENUE*.",
        "",
        "## Generación",
        "",
        f"- Comando: `{command}`",
        f"- Script: commit base `{_git_commit()}`, SHA-256 de `denue_ingest.py` `{sha256_of(SCRIPT_PATH)[:16]}`,"
        f" de `denue_stations.json` `{sha256_of(CONFIG_PATH)[:16]}`",
        "",
        "## Conteos",
        "",
        "| Regla | Conteo |",
        "|---|---:|",
        *[f"| {k} | {v} |" for k, v in sorted(stats.items())],
        "",
    ]
    (Path(out_dir) / "SOURCE.md").write_text("\n".join(lines), encoding="utf-8", newline="\n")


def build(zip_paths, out_dir, validate=True, urban_os=None, command=""):
    zip_paths = [Path(p) for p in zip_paths]
    if not zip_paths:
        raise DenueError(f"no hay archivos *_csv.zip en {DEFAULT_RAW}; ver data/raw/README.md")
    config, by_class, places = load_config()
    stations, trace, stats, metas = select_stations(zip_paths, by_class, places)
    if not stations:
        raise DenueError("ningún establecimiento cumple la selección")
    out_dir = Path(out_dir)
    rows = write_csv(out_dir / "estaciones.csv", STATIONS_HEADER, stations)
    write_csv(out_dir / "estaciones_fuente.csv", TRACE_HEADER, trace)
    write_source(out_dir, zip_paths, metas, config, stats, command)
    print(f"  {stats['filas leídas']} filas leídas; {rows} estaciones en {out_dir / 'estaciones.csv'}")
    for key in sorted(k for k in stats if ":" in k):
        print(f"  {key}: {stats[key]}")
    if validate:
        validate_with_engine(out_dir, urban_os)
    return stations, stats


def main(argv=None):
    sys.stdout.reconfigure(errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--zip", action="append", help="zip del DENUE (repetible); por defecto data/raw/denue/*_csv.zip")
    parser.add_argument("--out", default=str(DEFAULT_OUT))
    parser.add_argument("--urban-os", help="ejecutable para validar")
    parser.add_argument("--no-validate", action="store_true")
    args = parser.parse_args(argv)
    zips = args.zip or sorted(DEFAULT_RAW.glob("*_csv.zip"))
    command = "python -I scripts/data/denue_ingest.py " + " ".join(argv if argv is not None else sys.argv[1:])
    try:
        build(zips, args.out, not args.no_validate, args.urban_os, command.strip())
    except (DenueError, zipfile.BadZipFile, KeyError) as err:
        sys.exit(f"ERROR: {err}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
