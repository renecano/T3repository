#!/usr/bin/env python3
"""Proyectos reales de DSLIB -> dag.csv (camino crítico de obras) (Data & QA).

Fuente: DSLIB/PSLIB, base empírica de proyectos reales de Batselier y Vanhoucke
(2015), "Construction and evaluation framework for a real-life project
database", International Journal of Project Management 33(3), 697–710,
doi:10.1016/j.ijproman.2014.09.004.

El repositorio de DSLIB **no declara licencia**: ni los datos crudos ni el
dag.csv derivado se versionan. `download` baja solo los Excel de los proyectos de
dslib_projects.json (lectura por rangos HTTP del zip del release, sin bajar los
137 MB) a data/raw/dslib/ (ignorado por git); `build` escribe dag.csv,
actividades.csv y SOURCE.md en data/large/dslib/<código>/ (ignorado por git) y
termina con `urban_os validate`.

    python -I scripts/data/dslib_dag.py all              # descarga y convierte todos los proyectos
    python -I scripts/data/dslib_dag.py build --project C2025-27

Conversión (docs/data-contracts.md, sección dag): tarea T con duración d →
inicio(T)=2T → fin(T)=2T+1 con peso d; relaciones FS fin(P)→inicio(T), SS
inicio(P)→inicio(T), FF fin(P)→fin(T), SF inicio(P)→fin(T), con el desfase como
peso; INICIO=0 → cada inicio sin entrada; cada fin sin salida → FIN=1. Las filas
de resumen (las que tienen hijas en la WBS) no son tareas. Duración en días
laborables: 1w = 5d y 1d = 8h, según los propios archivos de DSLIB.
"""

import argparse
import datetime
import hashlib
import io
import json
import re
import subprocess
import sys
import urllib.error
import urllib.request
import zipfile
from collections import Counter, defaultdict, deque
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import REPO_ROOT, validate_with_engine, write_csv  # noqa: E402
from xlsx_reader import read_sheet  # noqa: E402

SCRIPT_PATH = Path(__file__).resolve()
CONFIG_PATH = SCRIPT_PATH.parent / "dslib_projects.json"
DEFAULT_RAW = REPO_ROOT / "data" / "raw" / "dslib"
USER_AGENT = "t3-urban-os-data/1.0"
SHEET = "Baseline Schedule"
START, FINISH = 0, 1
DAYS_PER_UNIT = {"w": 5.0, "d": 1.0, "h": 1.0 / 8.0}
AMOUNT = re.compile(r"^(?:\d+(?:\.\d+)?[wdh](?:\s+|$))+$")
RELATION = re.compile(r"^(\d+)(FS|SS|FF|SF)?(?:([+-])(.+))?$")
CITATION = ("Batselier, J. y Vanhoucke, M. (2015). Construction and evaluation framework for a real-life project "
            "database. International Journal of Project Management, 33(3), 697–710. "
            "https://doi.org/10.1016/j.ijproman.2014.09.004")


class DslibError(Exception):
    """Error de datos o de descarga que debe detener el script con un mensaje claro."""


def load_config(path=CONFIG_PATH):
    with Path(path).open(encoding="utf-8") as f:
        return json.load(f)


def sha256_of(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as f:
        while chunk := f.read(1 << 20):
            digest.update(chunk)
    return digest.hexdigest()


# --- descarga por rangos ----------------------------------------------------------------------


class RemoteFile(io.RawIOBase):
    """Archivo remoto de solo lectura con `seek`: cada lectura es una petición HTTP Range."""

    def __init__(self, url):
        request = urllib.request.Request(url, method="HEAD", headers={"User-Agent": USER_AGENT})
        with urllib.request.urlopen(request, timeout=60) as response:
            self.url = response.url
            self.size = int(response.headers["Content-Length"])
        self.position = 0
        self.transferred = 0

    def readable(self):
        return True

    def seekable(self):
        return True

    def tell(self):
        return self.position

    def seek(self, offset, whence=0):
        self.position = {0: offset, 1: self.position + offset, 2: self.size + offset}[whence]
        return self.position

    def readinto(self, buffer):
        count = min(len(buffer), self.size - self.position)
        if count <= 0:
            return 0
        headers = {"User-Agent": USER_AGENT, "Range": f"bytes={self.position}-{self.position + count - 1}"}
        with urllib.request.urlopen(urllib.request.Request(self.url, headers=headers), timeout=120) as response:
            if response.status != 206:
                raise DslibError(f"el servidor no aceptó la lectura por rangos (HTTP {response.status})")
            data = response.read()
        buffer[: len(data)] = data
        self.position += len(data)
        self.transferred += len(data)
        return len(data)


def project_member(names, folder, code):
    found = [n for n in names if n.startswith(folder + code + " ") and n.endswith(".xlsx")]
    if len(found) != 1:
        raise DslibError(f"se esperaba un Excel de {code} en '{folder}' del zip, hay {len(found)}")
    return found[0]


def download(config, codes, raw_dir=DEFAULT_RAW):
    release = config["release"]
    target = Path(raw_dir) / release["etiqueta"]
    target.mkdir(parents=True, exist_ok=True)
    try:
        remote = RemoteFile(release["url"])
        archive = zipfile.ZipFile(io.BufferedReader(remote, buffer_size=1 << 16))
    except urllib.error.HTTPError as err:
        raise DslibError(f"{release['url']}: HTTP {err.code}. DSLIB borra el release anterior al publicar uno "
                         "nuevo: revisa la etiqueta en dslib_projects.json") from err
    files = []
    for code in codes:
        member = project_member(archive.namelist(), release["carpeta_excel"], code)
        dest = target / Path(member).name
        dest.write_bytes(archive.read(member))
        files.append({"proyecto": code, "miembro_zip": member, "archivo": dest.name,
                      "bytes": dest.stat().st_size, "sha256": sha256_of(dest)})
        print(f"  {code}: {dest} ({dest.stat().st_size} bytes)")
    meta = {"fuente": release["repositorio"], "etiqueta": release["etiqueta"], "url": release["url"],
            "bytes_zip": remote.size, "bytes_transferidos": remote.transferred,
            "descargado_utc": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "cita": CITATION, "archivos": files}
    with (target / "download.json").open("w", encoding="utf-8", newline="\n") as f:
        json.dump(meta, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print(f"  {remote.transferred} de {remote.size} bytes transferidos")
    return meta


# --- conversión -------------------------------------------------------------------------------


def parse_amount(text, where):
    """'3d', '1w 2d', '5d 4h', '0' o vacío -> días laborables (1w = 5d, 1d = 8h)."""
    text = (text or "").strip()
    if text in ("", "0"):
        return 0.0
    if not AMOUNT.match(text):
        raise DslibError(f"{where}: duración o desfase no reconocido: '{text}'")
    return sum(float(n) * DAYS_PER_UNIT[u] for n, u in re.findall(r"(\d+(?:\.\d+)?)([wdh])", text))


def read_activities(xlsx):
    """Lee la hoja Baseline Schedule. Devuelve (tareas, filas de resumen) con tareas {id: dict}."""
    rows = read_sheet(xlsx, SHEET)
    header_index = next((i for i, r in enumerate(rows) if r.get("A") == "ID"), None)
    if header_index is None:
        raise DslibError(f"{xlsx}: la hoja '{SHEET}' no tiene la fila de encabezado (ID, Name, WBS...)")
    columns = {v: k for k, v in rows[header_index].items()}
    missing = [c for c in ("ID", "Name", "WBS", "Predecessors", "Duration") if c not in columns]
    if missing:
        raise DslibError(f"{xlsx}: faltan columnas {missing}")
    records = []
    for r in rows[header_index + 1 :]:
        if not r.get(columns["ID"]):
            continue
        records.append({k: (r.get(columns[k]) or "").strip() for k in ("ID", "Name", "WBS", "Predecessors",
                                                                        "Duration")})
    wbs = {rec["WBS"] for rec in records}
    summary = {rec["ID"] for rec in records if any(other.startswith(rec["WBS"] + ".") for other in wbs)}
    tasks = {}
    for rec in records:
        if rec["ID"] in summary:
            continue
        if not rec["ID"].isdigit() or int(rec["ID"]) < 1:
            raise DslibError(f"{xlsx}: ID de tarea no válido '{rec['ID']}' (se espera un entero ≥ 1)")
        if not rec["Duration"]:
            raise DslibError(f"{xlsx}: la tarea {rec['ID']} no tiene duración y no es fila de resumen")
        tasks[rec["ID"]] = rec
    return tasks, summary


def build_edges(tasks, summary, xlsx="proyecto"):
    """Aristas {(origen, destino): peso} del modelo de eventos y conteos por regla."""
    edges, stats = {}, Counter()

    def add(src, dst, weight):
        if (src, dst) in edges:
            stats["relaciones repetidas entre los mismos eventos (se conserva el mayor peso)"] += 1
            edges[(src, dst)] = max(edges[(src, dst)], weight)
        else:
            edges[(src, dst)] = weight

    for tid, task in tasks.items():
        t = int(tid)
        add(2 * t, 2 * t + 1, parse_amount(task["Duration"], f"{xlsx}, tarea {tid}"))
        for token in filter(None, (p.strip() for p in task["Predecessors"].split(";"))):
            m = RELATION.match(token)
            if not m:
                raise DslibError(f"{xlsx}, tarea {tid}: relación no reconocida '{token}'")
            pid, kind, sign, lag_text = m.group(1), m.group(2) or "FS", m.group(3), m.group(4)
            if pid in summary:
                raise DslibError(f"{xlsx}, tarea {tid}: la predecesora {pid} es una fila de resumen")
            if pid not in tasks:
                raise DslibError(f"{xlsx}, tarea {tid}: la predecesora {pid} no existe")
            lag = parse_amount(lag_text, f"{xlsx}, tarea {tid}") if lag_text else 0.0
            if sign == "-" and lag > 0:
                raise DslibError(f"{xlsx}, tarea {tid}: desfase negativo '{token}'. El contrato de dag.csv no "
                                 "admite pesos negativos en mode=critical; hay que decidir cómo tratarlo antes "
                                 "de convertir este proyecto")
            p = int(pid)
            src = 2 * p + (1 if kind[0] == "F" else 0)
            dst = 2 * t + (1 if kind[1] == "F" else 0)
            add(src, dst, lag)
            stats[f"relaciones {kind}"] += 1
            if lag:
                stats["relaciones con desfase"] += 1
    has_in = {dst for _, dst in edges}
    has_out = {src for src, _ in edges}
    for tid in tasks:
        t = int(tid)
        if 2 * t not in has_in:
            add(START, 2 * t, 0.0)
            stats["tareas sin restricción de inicio (INICIO → inicio)"] += 1
        if 2 * t + 1 not in has_out:
            add(2 * t + 1, FINISH, 0.0)
            stats["tareas sin sucesora (fin → FIN)"] += 1
    return edges, stats


def longest_path(edges):
    """Camino más largo de INICIO a FIN por orden topológico (Kahn). Error si hay ciclo."""
    adj, indeg, nodes = defaultdict(list), Counter(), set()
    for (a, b), w in edges.items():
        adj[a].append((b, w))
        indeg[b] += 1
        nodes |= {a, b}
    queue = deque(sorted(n for n in nodes if indeg[n] == 0))
    dist = {n: float("-inf") for n in nodes}
    dist[START] = 0.0
    seen = 0
    while queue:
        u = queue.popleft()
        seen += 1
        for v, w in adj[u]:
            dist[v] = max(dist[v], dist[u] + w)
            indeg[v] -= 1
            if indeg[v] == 0:
                queue.append(v)
    if seen != len(nodes):
        raise DslibError(f"las relaciones forman un ciclo: {len(nodes) - seen} eventos sin orden topológico")
    return dist[FINISH], len(nodes)


def fmt(x):
    return f"{x:.10g}"


def _git_commit():
    try:
        out = subprocess.run(["git", "-C", str(REPO_ROOT), "rev-parse", "--short", "HEAD"],
                             capture_output=True, text=True, check=True)
        return out.stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "desconocido"


def write_source(out_dir, code, spec, xlsx, meta, stats, command):
    lines = [
        f"# SOURCE — dag.csv del proyecto DSLIB {code}",
        "",
        "Generado por `scripts/data/dslib_dag.py`; no se edita a mano. **No se versiona**: el",
        "repositorio de DSLIB no declara licencia.",
        "",
        spec["descripcion"],
        "",
        "## Fuente",
        "",
        f"- {CITATION}",
        f"- Repositorio: {meta.get('fuente', '—')}, release `{meta.get('etiqueta', '—')}`"
        f" (descargado {meta.get('descargado_utc', '—')}).",
        f"- Archivo: `{Path(xlsx).name}`, SHA-256 `{sha256_of(xlsx)}`.",
        "- Proyecto real, no de Toluca (ver límites en `data/README.md`). Transformación del equipo T3.",
        "",
        "## Conversión",
        "",
        "Modelo de eventos de `docs/data-contracts.md` (sección `dag`): `inicio(T) = 2T`, `fin(T) = 2T + 1`,",
        "`INICIO = 0`, `FIN = 1`, con `T` = ID de la tarea en DSLIB. Pesos en días laborables (1w = 5d, 1d = 8h).",
        "",
        "| Medida | Valor |",
        "|---|---:|",
        *[f"| {k} | {v} |" for k, v in stats.items()],
        "",
        "## Generación",
        "",
        f"- Comando: `{command}`",
        f"- Script: commit base `{_git_commit()}`, SHA-256 de `dslib_dag.py` `{sha256_of(SCRIPT_PATH)[:16]}`,"
        f" de `dslib_projects.json` `{sha256_of(CONFIG_PATH)[:16]}`",
        "",
    ]
    (Path(out_dir) / "SOURCE.md").write_text("\n".join(lines), encoding="utf-8", newline="\n")


def find_xlsx(raw_dir, config, code):
    folder = Path(raw_dir) / config["release"]["etiqueta"]
    found = sorted(folder.glob(f"{code} *.xlsx"))
    if len(found) != 1:
        raise DslibError(f"no encontré el Excel de {code} en {folder}; corre primero "
                         "`python -I scripts/data/dslib_dag.py download`")
    meta_path = folder / "download.json"
    meta = json.loads(meta_path.read_text(encoding="utf-8")) if meta_path.exists() else {}
    expected = next((f["sha256"] for f in meta.get("archivos", []) if f["archivo"] == found[0].name), None)
    if expected and expected != sha256_of(found[0]):
        raise DslibError(f"{found[0]}: el SHA-256 no coincide con download.json; vuelve a descargar")
    return found[0], meta


def build_project(code, config, raw_dir=DEFAULT_RAW, out_dir=None, validate=True, urban_os=None, command="",
                  xlsx=None):
    spec = config["proyectos"][code]
    meta = {}
    if xlsx is None:
        xlsx, meta = find_xlsx(raw_dir, config, code)
    tasks, summary = read_activities(xlsx)
    edges, rule_stats = build_edges(tasks, summary, Path(xlsx).name)
    length, events = longest_path(edges)
    stats = {"tareas": len(tasks), "filas de resumen (excluidas)": len(summary), "eventos (vértices)": events,
             "aristas": len(edges), **dict(sorted(rule_stats.items())),
             "camino crítico calculado (días laborables)": fmt(length)}
    out_dir = Path(out_dir) if out_dir else REPO_ROOT / spec["out"]
    write_csv(out_dir / "dag.csv", ["Origen_ID", "Destino_ID", "Peso"],
              ([a, b, fmt(w)] for (a, b), w in sorted(edges.items())))
    write_csv(out_dir / "actividades.csv", ["Tarea", "Inicio_ID", "Fin_ID", "Nombre", "WBS", "Duracion_DSLIB",
                                            "Duracion_Dias"],
              ([tid, 2 * int(tid), 2 * int(tid) + 1, t["Name"], t["WBS"], t["Duration"],
                fmt(parse_amount(t["Duration"], tid))] for tid, t in sorted(tasks.items(), key=lambda x: int(x[0]))))
    write_source(out_dir, code, spec, xlsx, meta, stats, command)
    print(f"  {code}: {len(tasks)} tareas, {len(edges)} aristas, camino crítico {fmt(length)} días -> "
          f"{out_dir / 'dag.csv'}")
    if validate:
        validate_with_engine(out_dir, urban_os)
    return edges, stats, length


def main(argv=None):
    sys.stdout.reconfigure(errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("command", choices=["download", "build", "all"])
    parser.add_argument("--project", action="append", help="código de dslib_projects.json (repetible); por defecto todos")
    parser.add_argument("--raw-dir", default=str(DEFAULT_RAW))
    parser.add_argument("--urban-os", help="ejecutable para validar")
    parser.add_argument("--no-validate", action="store_true")
    args = parser.parse_args(argv)
    config = load_config()
    codes = args.project or list(config["proyectos"])
    command = "python -I scripts/data/dslib_dag.py " + " ".join(argv if argv is not None else sys.argv[1:])
    try:
        if args.command in ("download", "all"):
            download(config, codes, args.raw_dir)
        if args.command in ("build", "all"):
            for code in codes:
                build_project(code, config, args.raw_dir, None, not args.no_validate, args.urban_os, command.strip())
    except (DslibError, zipfile.BadZipFile, KeyError, urllib.error.URLError) as err:
        sys.exit(f"ERROR: {err}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
