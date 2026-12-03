#!/usr/bin/env python3
"""DENUE de INEGI -> colonias.csv (colonia y frecuencia) para optimal_bst (Data & QA).

Lee los .zip de la descarga masiva del DENUE (data/raw/denue/*_csv.zip, los
mismos de denue_ingest.py) por streaming y cuenta los establecimientos de cada
asentamiento (`NOMB_ASENT`) de los municipios de colonias.json.

**Frecuencia = número de establecimientos del DENUE en la colonia.** Es un proxy
de demanda (dónde hay más actividad económica), **no** son incidentes ni
búsquedas reales.

Reglas, en este orden:
  1. Nombre: espacios colapsados y mayúsculas (`str.upper`); se conservan los acentos.
  2. Se excluyen los nombres de relleno (`NINGUNO`, solo dígitos) y se cuentan.
  3. Variantes que solo difieren en acentos, dentro del mismo municipio, se fusionan:
     queda la grafía con más establecimientos (empate: la que tiene más letras
     acentuadas; luego la menor en bytes UTF-8) y se suman las frecuencias.
  4. Clave única `Colonia (Municipio)`: hay nombres repetidos entre municipios.
  5. Orden de las filas: bytes UTF-8 de la clave, el mismo que usa optimal_bst
     (`std::string::operator<`).

Escribe por conjunto colonias.csv, colonias_fuente.csv (municipio, variantes,
tipos de asentamiento y mediana de coordenadas de cada clave) y SOURCE.md, y
termina con `urban_os validate`.

    python -I scripts/data/colonias.py                 # todos los conjuntos de colonias.json
    python -I scripts/data/colonias.py --set demo
"""

import argparse
import csv
import io
import json
import statistics
import subprocess
import sys
import unicodedata
import zipfile
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import REPO_ROOT, validate_with_engine, write_csv  # noqa: E402
from denue_ingest import ENCODING, csv_member, read_metadata, sha256_of  # noqa: E402

SCRIPT_PATH = Path(__file__).resolve()
CONFIG_PATH = SCRIPT_PATH.parent / "colonias.json"
AREAS_PATH = SCRIPT_PATH.parent / "osm_areas.json"
DEFAULT_RAW = REPO_ROOT / "data" / "raw" / "denue"
REQUIRED = ("CVE_ENT", "CVE_MUN", "NOMB_ASENT", "TIPO_ASENT", "LATITUD", "LONGITUD")
TRACE_HEADER = ["Colonia", "Municipio", "Frecuencia", "Variantes_DENUE", "Tipos_Asentamiento", "Latitud_Mediana",
                "Longitud_Mediana"]


class ColoniasError(Exception):
    """Error de datos que debe detener el script con un mensaje claro."""


def normalize(name):
    return " ".join(name.split()).upper()


def accent_fold(name):
    return unicodedata.normalize("NFKD", name).encode("ascii", "ignore").decode("ascii")


def accented_letters(name):
    return sum(1 for c in name if ord(c) > 127)


def utf8_key(text):
    return text.encode("utf-8")


def scan(zip_paths, config):
    """Cuenta establecimientos por (nombre normalizado, municipio). Devuelve datos por nombre y conteos."""
    places = {(m["cve_ent"], m["cve_mun"]): m["nombre"] for m in config["municipios"]}
    excluded = {normalize(n) for n in config.get("excluir_nombres", [])}
    by_name = defaultdict(lambda: {"count": 0, "types": Counter(), "lat": [], "lon": []})
    stats, metas = Counter(), []
    for zip_path in zip_paths:
        with zipfile.ZipFile(zip_path) as archive:
            metas.append((Path(zip_path), read_metadata(archive)))
            with archive.open(csv_member(archive)) as raw:
                reader = csv.DictReader(io.TextIOWrapper(raw, encoding=ENCODING, newline=""))
                missing = [c for c in REQUIRED if c not in (reader.fieldnames or [])]
                if missing:
                    raise ColoniasError(f"{zip_path}: faltan columnas {missing}")
                for row in reader:
                    stats["filas leídas"] += 1
                    place = places.get((row["CVE_ENT"].strip(), row["CVE_MUN"].strip()))
                    if place is None:
                        continue
                    stats[f"establecimientos en {place}"] += 1
                    name = normalize(row["NOMB_ASENT"])
                    if not name:
                        stats["establecimientos sin nombre de asentamiento (excluidos)"] += 1
                        continue
                    if name in excluded or (config.get("excluir_solo_digitos") and name.isdigit()):
                        stats[f"establecimientos con nombre de relleno '{name}' en {place} (excluidos)"] += 1
                        continue
                    try:
                        lat, lon = float(row["LATITUD"]), float(row["LONGITUD"])
                    except ValueError:
                        lat = lon = None
                    entry = by_name[(name, place)]
                    entry["count"] += 1
                    entry["types"][normalize(row["TIPO_ASENT"])] += 1
                    if lat is not None and lon is not None:
                        entry["lat"].append(lat)
                        entry["lon"].append(lon)
    return by_name, stats, metas


def merge_accent_variants(by_name):
    """Fusiona, por municipio, los nombres que solo difieren en acentos. Devuelve colonias y grupos fusionados."""
    groups = defaultdict(list)
    for (name, place) in by_name:
        groups[(accent_fold(name), place)].append(name)
    colonies, merged = {}, []
    for (_, place), names in groups.items():
        names.sort(key=lambda n: (-by_name[(n, place)]["count"], -accented_letters(n), utf8_key(n)))
        keep = names[0]
        entry = {"count": 0, "types": Counter(), "lat": [], "lon": [], "variants": names}
        for n in names:
            src = by_name[(n, place)]
            entry["count"] += src["count"]
            entry["types"].update(src["types"])
            entry["lat"] += src["lat"]
            entry["lon"] += src["lon"]
        colonies[f"{keep} ({place})"] = (keep, place, entry)
        if len(names) > 1:
            merged.append((place, [(n, by_name[(n, place)]["count"]) for n in names]))
    merged.sort(key=lambda g: (g[0], utf8_key(g[1][0][0])))
    return colonies, merged


def select(colonies, spec, areas):
    if "area" not in spec:
        return dict(colonies)
    south, west, north, east = areas[spec["area"]]["bbox"]
    chosen = {}
    for key, (name, place, entry) in colonies.items():
        if not entry["lat"]:
            continue
        lat, lon = statistics.median(entry["lat"]), statistics.median(entry["lon"])
        if south <= lat <= north and west <= lon <= east:
            chosen[key] = (name, place, entry)
    return chosen


def _git_commit():
    try:
        out = subprocess.run(["git", "-C", str(REPO_ROOT), "rev-parse", "--short", "HEAD"],
                             capture_output=True, text=True, check=True)
        return out.stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "desconocido"


def write_source(out_dir, name, spec, config, zip_paths, metas, stats, merged, chosen, command):
    title = next((m.get("Title") for _, m in metas if m.get("Title")), "DENUE")
    modified = next((m.get("Modified") for _, m in metas if m.get("Modified")), "no registrada")
    freqs = sorted(e["count"] for _, _, e in chosen.values())
    per_place = Counter(p for _, p, _ in chosen.values())
    lines = [
        f"# SOURCE — colonias `{name}`",
        "",
        "Generado por `scripts/data/colonias.py`; no se edita a mano.",
        "",
        spec["descripcion"],
        "",
        "## Fuente y licencia",
        "",
        f"- **Fuente: INEGI, {title}** (actualización {modified}), columna `NOMB_ASENT`.",
        "- Licencia: Términos de Libre Uso de la Información del INEGI",
        "  (<https://www.inegi.org.mx/inegi/terminos.html>).",
        "- Transformación del equipo T3, no de INEGI ni una postura oficial de INEGI.",
        "",
        "**`Frecuencia` = número de establecimientos del DENUE en la colonia.** Es un proxy de",
        "demanda, **no** son incidentes ni búsquedas reales.",
        "",
        "## Archivos de entrada",
        "",
        "| Archivo | Bytes | SHA-256 |",
        "|---|---:|---|",
        *[f"| `{p.name}` | {p.stat().st_size} | `{sha256_of(p)}` |" for p in zip_paths],
        "",
        "## Reglas",
        "",
        "1. Nombre: espacios colapsados y mayúsculas; se conservan los acentos.",
        f"2. Se excluyen los nombres de relleno {config.get('excluir_nombres', [])}"
        + (" y los que son solo dígitos." if config.get("excluir_solo_digitos") else "."),
        "3. Dentro de un municipio, las variantes que solo difieren en acentos se fusionan en la grafía",
        "   con más establecimientos y se suman (tabla abajo).",
        "4. Clave `Colonia (Municipio)`.",
        "5. Orden por bytes UTF-8 de la clave (el de `optimal_bst`).",
    ]
    if "area" in spec:
        lines.append(f"6. Solo colonias cuya mediana de coordenadas cae en el rectángulo `{spec['area']}` "
                     "de `osm_areas.json`.")
    lines += [
        "",
        "## Conteos",
        "",
        "| Medida | Valor |",
        "|---|---:|",
        *[f"| {k} | {v} |" for k, v in sorted(stats.items())],
        f"| variantes por acentos fusionadas (grupos, en todo Toluca y Metepec) | {len(merged)} |",
        f"| colonias en este conjunto | {len(chosen)} |",
        *[f"| colonias de {p} | {n} |" for p, n in sorted(per_place.items())],
        f"| frecuencia mínima / mediana / máxima | {freqs[0]} / {statistics.median(freqs):g} / {freqs[-1]} |",
        "",
        "## Variantes fusionadas (todo Toluca y Metepec)",
        "",
        "| Municipio | Grafía que queda (establecimientos) | Variantes fusionadas (establecimientos) |",
        "|---|---|---|",
        *[f"| {p} | {g[0][0]} ({g[0][1]}) | {'; '.join(f'{n} ({c})' for n, c in g[1:])} |" for p, g in merged],
        "",
        "## Generación",
        "",
        f"- Comando: `{command}`",
        f"- Script: commit base `{_git_commit()}`, SHA-256 de `colonias.py` `{sha256_of(SCRIPT_PATH)[:16]}`,"
        f" de `colonias.json` `{sha256_of(CONFIG_PATH)[:16]}`",
        "",
    ]
    (Path(out_dir) / "SOURCE.md").write_text("\n".join(lines), encoding="utf-8", newline="\n")


def build(zip_paths, sets=None, out_root=None, validate=True, urban_os=None, command="", config_path=CONFIG_PATH):
    zip_paths = [Path(p) for p in zip_paths]
    if not zip_paths:
        raise ColoniasError(f"no hay archivos *_csv.zip en {DEFAULT_RAW}; ver data/raw/README.md")
    with Path(config_path).open(encoding="utf-8") as f:
        config = json.load(f)
    with AREAS_PATH.open(encoding="utf-8") as f:
        areas = json.load(f)
    by_name, stats, metas = scan(zip_paths, config)
    colonies, merged = merge_accent_variants(by_name)
    results = {}
    for name in sets or list(config["conjuntos"]):
        spec = config["conjuntos"][name]
        chosen = select(colonies, spec, areas)
        if not chosen:
            raise ColoniasError(f"el conjunto {name} quedó vacío")
        keys = sorted(chosen, key=utf8_key)
        out_dir = Path(out_root) / name if out_root else REPO_ROOT / spec["out"]
        write_csv(out_dir / "colonias.csv", ["Colonia", "Frecuencia"], ([k, chosen[k][2]["count"]] for k in keys))
        write_csv(out_dir / "colonias_fuente.csv", TRACE_HEADER, (
            [k, chosen[k][1], chosen[k][2]["count"], " | ".join(chosen[k][2]["variants"]),
             " | ".join(sorted(chosen[k][2]["types"])),
             f"{statistics.median(chosen[k][2]['lat']):.7f}" if chosen[k][2]["lat"] else "",
             f"{statistics.median(chosen[k][2]['lon']):.7f}" if chosen[k][2]["lon"] else ""] for k in keys))
        write_source(out_dir, name, spec, config, zip_paths, metas, stats, merged, chosen, command)
        print(f"  {name}: {len(keys)} colonias -> {out_dir / 'colonias.csv'}")
        if validate:
            validate_with_engine(out_dir, urban_os)
        results[name] = [(k, chosen[k][2]["count"]) for k in keys]
    print(f"  {stats['filas leídas']} filas leídas; {len(merged)} grupos de variantes por acentos fusionados")
    return results, stats, merged


def main(argv=None):
    sys.stdout.reconfigure(errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--zip", action="append", help="zip del DENUE (repetible); por defecto data/raw/denue/*_csv.zip")
    parser.add_argument("--set", action="append", help="conjunto de colonias.json (repetible); por defecto todos")
    parser.add_argument("--urban-os", help="ejecutable para validar")
    parser.add_argument("--no-validate", action="store_true")
    args = parser.parse_args(argv)
    zips = args.zip or sorted(DEFAULT_RAW.glob("*_csv.zip"))
    command = "python -I scripts/data/colonias.py " + " ".join(argv if argv is not None else sys.argv[1:])
    try:
        build(zips, args.set, None, not args.no_validate, args.urban_os, command.strip())
    except (ColoniasError, zipfile.BadZipFile, KeyError) as err:
        sys.exit(f"ERROR: {err}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
