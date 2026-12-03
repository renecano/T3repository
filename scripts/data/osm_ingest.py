#!/usr/bin/env python3
"""Red vial de OpenStreetMap -> nodos.csv, calles.csv y capacidades.csv (Data & QA).

Descarga de Overpass las vías para autos dentro de un rectángulo, construye el
grafo de intersecciones y escribe los tres archivos del contrato
(docs/data-contracts.md), más un SOURCE.md con la fuente, la licencia y los
conteos de cada regla. Termina corriendo `urban_os validate` sobre la salida.

    python -I scripts/data/osm_ingest.py all --area toluca_metepec_demo
    python -I scripts/data/osm_ingest.py download --area toluca_metepec_estres
    python -I scripts/data/osm_ingest.py build --area toluca_metepec_estres
    python -I scripts/data/osm_ingest.py download --bbox 19.29,-99.66,19.30,-99.65 --name zona --raw-dir data/raw/osm/zona
    python -I scripts/data/osm_ingest.py build --raw data/raw/osm/zona/map.osm --out data/large/zona

Las áreas con nombre están en osm_areas.json y la tabla de capacidades en
osm_capacity_table.json (la misma de docs/data-contracts.md). Solo biblioteca
estándar. La lectura del XML es por streaming (iterparse) y las coordenadas se
guardan en arreglos compactos, así que la memoria crece con el número de nodos
OSM (unos 24 bytes por nodo) y de referencias de las vías, no con el tamaño del
archivo.

Reglas (detalle y fuentes en docs/data-contracts.md y data/README.md):
  Vías       highway de la tabla de capacidades. Se descartan area=yes,
             access=no|private y motor_vehicle/motorcar=no|private.
  Nodos      donde se cruzan vías (un nodo OSM usado más de una vez) o donde una
             vía termina. Los nodos intermedios solo aportan geometría.
  Distancia  suma de haversine a lo largo de la geometría del tramo.
  Sentido    oneway=yes|true|1 -> sentido de la vía; -1 -> inverso; no|false|0 ->
             ambos. Sin etiqueta: implícito de un sentido en highway=motorway y
             junction=roundabout (Wiki de OSM, Key:oneway). reversible, alternating
             y valores desconocidos -> ambos sentidos (se cuentan).
  Lazos      un tramo que empieza y termina en el mismo nodo se parte en su nodo
             intermedio central (el contrato no admite lazos).
  Paralelos  un segundo tramo entre los mismos dos nodos en el mismo sentido se
             parte en su nodo intermedio central; si no tiene, se descarta (se cuenta).
  Componente se conserva la componente débilmente conexa más grande (--keep-all
             conserva todas).
  Capacidad  carriles en ese sentido × capacidad por carril del tipo de vía;
             trunk con semáforo (algún nodo del tramo, extremos incluidos, con
             highway=traffic_signals) usa la fila de primary.
"""

import argparse
import array
import bisect
import hashlib
import json
import math
import re
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
from collections import Counter
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import REPO_ROOT, haversine_m, validate_with_engine, write_csv  # noqa: E402

SCRIPT_PATH = Path(__file__).resolve()
AREAS_PATH = SCRIPT_PATH.parent / "osm_areas.json"
TABLE_PATH = SCRIPT_PATH.parent / "osm_capacity_table.json"
DEFAULT_ENDPOINT = "https://overpass-api.de/api/interpreter"
USER_AGENT = "urban-os-osm-ingest/1.0"
MPH_IN_KMH = 1.609344
CHUNK = 1 << 20

# Etiquetas de vía que el script usa; el resto se ignora al leer.
KEPT_TAGS = frozenset({"highway", "oneway", "junction", "lanes", "lanes:forward", "lanes:backward",
                       "maxspeed", "name", "access", "motor_vehicle", "motorcar", "area"})
EXCLUDED_ACCESS = frozenset({"no", "private"})

FORWARD, BACKWARD, BOTH = "forward", "backward", "both"
ONEWAY_FORWARD = frozenset({"yes", "true", "1"})
ONEWAY_BACKWARD = frozenset({"-1"})
ONEWAY_NO = frozenset({"no", "false", "0"})
ONEWAY_VARIABLE = frozenset({"reversible", "alternating"})

STREETS_HEADER = ["Origen_ID", "Destino_ID", "Distancia_Metros", "Es_Un_Sentido"]
NODES_HEADER = ["ID", "Latitud", "Longitud", "Nombre"]
CAPACITIES_HEADER = ["Origen_ID", "Destino_ID", "Capacidad"]
MAX_NAMES_PER_NODE = 3


class OsmError(Exception):
    """Error de datos o de descarga que debe detener el script con un mensaje claro."""


# --- Configuración -------------------------------------------------------------


def load_table(path=TABLE_PATH):
    with Path(path).open(encoding="utf-8") as f:
        return json.load(f)["highway"]


def load_areas(path=AREAS_PATH):
    with Path(path).open(encoding="utf-8") as f:
        return {k: v for k, v in json.load(f).items() if not k.startswith("_")}


def parse_bbox(text):
    parts = [float(p) for p in text.split(",")]
    if len(parts) != 4:
        raise argparse.ArgumentTypeError("--bbox espera sur,oeste,norte,este")
    south, west, north, east = parts
    if not (-90 <= south < north <= 90 and -180 <= west < east <= 180):
        raise argparse.ArgumentTypeError(f"--bbox inválido: {text}")
    return parts


def overpass_query(bbox, highways, timeout_s):
    south, west, north, east = bbox
    pattern = "|".join(sorted(highways))
    return (f"[out:xml][timeout:{timeout_s}];\n"
            f'way["highway"~"^({pattern})$"]({south},{west},{north},{east});\n'
            "(._;>;);\n"
            "out body;\n")


# --- Descarga ------------------------------------------------------------------


def download(bbox, raw_dir, endpoint=DEFAULT_ENDPOINT, timeout_s=300, table=None, retries=3):
    """Descarga el XML de Overpass a raw_dir/map.osm por streaming y escribe download.json."""
    table = table or load_table()
    query = overpass_query(bbox, table.keys(), timeout_s)
    raw_dir = Path(raw_dir)
    raw_dir.mkdir(parents=True, exist_ok=True)
    target, partial = raw_dir / "map.osm", raw_dir / "map.osm.part"
    body = urllib.parse.urlencode({"data": query}).encode("utf-8")
    for attempt in range(1, retries + 1):
        request = urllib.request.Request(endpoint, data=body, headers={"User-Agent": USER_AGENT})
        try:
            digest, size, remark = hashlib.sha256(), 0, False
            tail = b""
            with urllib.request.urlopen(request, timeout=timeout_s + 60) as response, partial.open("wb") as out:
                while chunk := response.read(CHUNK):
                    out.write(chunk)
                    digest.update(chunk)
                    size += len(chunk)
                    remark = remark or b"<remark" in tail + chunk
                    tail = chunk[-16:]
                    print(f"\r  descargados {size / 2**20:.1f} MiB", end="", flush=True)
            print()
            break
        except urllib.error.HTTPError as err:
            if err.code not in (429, 502, 503, 504) or attempt == retries:
                raise OsmError(f"Overpass respondió HTTP {err.code}: {err.reason}") from err
            wait = 60 * attempt
            print(f"  Overpass ocupado (HTTP {err.code}); reintento {attempt + 1}/{retries} en {wait} s")
            time.sleep(wait)
    if remark:
        partial.unlink()
        raise OsmError("Overpass devolvió un <remark> (consulta incompleta o con error); no se guardó nada")
    partial.replace(target)
    osm_base = read_osm_base(target)
    meta = {
        "endpoint": endpoint,
        "query": query,
        "bbox": bbox,
        "downloaded_at_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "osm_base": osm_base,
        "bytes": size,
        "sha256": digest.hexdigest(),
    }
    (raw_dir / "download.json").write_text(json.dumps(meta, indent=2, ensure_ascii=False) + "\n",
                                          encoding="utf-8", newline="\n")
    print(f"  {target} ({size / 2**20:.1f} MiB, osm_base {osm_base})")
    return target


def read_osm_base(path):
    with Path(path).open("rb") as f:
        head = f.read(4096).decode("utf-8", "replace")
    match = re.search(r'osm_base="([^"]+)"', head)
    return match.group(1) if match else None


def sha256_of(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as f:
        while chunk := f.read(CHUNK):
            digest.update(chunk)
    return digest.hexdigest()


# --- Lectura del XML -------------------------------------------------------------


class OsmData:
    """Nodos en arreglos ordenados por ID (búsqueda binaria) y vías con sus etiquetas útiles."""

    def __init__(self):
        self.node_ids = array.array("q")
        self.lats = array.array("d")
        self.lons = array.array("d")
        self.signals = set()
        self.ways = []  # (way_id, array('q') de refs, dict de etiquetas)
        self.osm_base = None

    def coords(self, node_id):
        i = bisect.bisect_left(self.node_ids, node_id)
        if i < len(self.node_ids) and self.node_ids[i] == node_id:
            return self.lats[i], self.lons[i]
        return None


def parse_osm(path):
    """Lee un XML de OSM por streaming. Lanza OsmError si Overpass dejó un <remark>."""
    data = OsmData()
    pending = []  # nodos fuera de orden (Overpass los da ordenados; esto es por robustez)
    context = ET.iterparse(str(path), events=("start", "end"))
    _, root = next(context)
    for event, elem in context:
        if event != "end":
            continue
        tag = elem.tag
        if tag == "node":
            node_id = int(elem.get("id"))
            lat, lon = float(elem.get("lat")), float(elem.get("lon"))
            if data.node_ids and node_id <= data.node_ids[-1]:
                pending.append((node_id, lat, lon))
            else:
                data.node_ids.append(node_id)
                data.lats.append(lat)
                data.lons.append(lon)
            for child in elem.iter("tag"):
                if child.get("k") == "highway" and child.get("v") == "traffic_signals":
                    data.signals.add(node_id)
            root.clear()
        elif tag == "way":
            refs = array.array("q", (int(nd.get("ref")) for nd in elem.iter("nd")))
            tags = {t.get("k"): t.get("v") for t in elem.iter("tag") if t.get("k") in KEPT_TAGS}
            data.ways.append((int(elem.get("id")), refs, tags))
            root.clear()
        elif tag == "meta":
            data.osm_base = elem.get("osm_base")
        elif tag == "remark":
            raise OsmError(f"el XML trae un <remark> de Overpass: {(elem.text or '').strip()[:200]}")
        elif tag == "relation":
            root.clear()
    if pending:
        merged = sorted([*zip(data.node_ids, data.lats, data.lons), *pending])
        data.node_ids = array.array("q", (n for n, _, _ in merged))
        data.lats = array.array("d", (la for _, la, _ in merged))
        data.lons = array.array("d", (lo for _, _, lo in merged))
    for i in range(1, len(data.node_ids)):
        if data.node_ids[i] == data.node_ids[i - 1]:
            raise OsmError(f"nodo OSM repetido en el XML: {data.node_ids[i]}")
    data.ways.sort(key=lambda w: w[0])
    return data


# --- Reglas por vía --------------------------------------------------------------


def exclusion_reason(tags):
    """Motivo para descartar una vía que no es para autos, o None."""
    if tags.get("area") == "yes":
        return "area=yes"
    for key in ("access", "motor_vehicle", "motorcar"):
        value = tags.get(key, "").strip().lower()
        if value in EXCLUDED_ACCESS:
            return f"{key}={value}"
    return None


def travel_direction(tags):
    """(sentido, motivo). El sentido es relativo al orden de los nodos de la vía."""
    value = tags.get("oneway", "").strip().lower()
    if value in ONEWAY_FORWARD:
        return FORWARD, f"oneway={value}"
    if value in ONEWAY_BACKWARD:
        return BACKWARD, "oneway=-1"
    if value in ONEWAY_NO:
        return BOTH, f"oneway={value}"
    if value in ONEWAY_VARIABLE:
        return BOTH, f"oneway={value} (se trata como doble sentido)"
    if tags.get("junction", "").strip().lower() == "roundabout":
        return FORWARD, "implícito: junction=roundabout"
    if tags.get("highway") == "motorway":
        return FORWARD, "implícito: highway=motorway"
    if value:
        return BOTH, "oneway con valor desconocido (doble sentido)"
    return BOTH, "sin oneway (doble sentido)"


def parse_positive_int(value):
    """Entero positivo de una etiqueta (`lanes=2`), o None si falta o no es válido."""
    if value is None:
        return None
    text = value.strip()
    if text.isdigit() and int(text) > 0:
        return int(text)
    return None


def parse_maxspeed_kmh(value):
    """maxspeed en km/h ("50", "50 km/h", "30 mph"), o None si no es numérico."""
    if not value:
        return None
    match = re.fullmatch(r"\s*(\d+(?:\.\d+)?)\s*(mph|km/h|kmh|kph)?\s*", value.lower())
    if not match:
        return None
    speed = float(match.group(1))
    if speed <= 0:
        return None
    return speed * MPH_IN_KMH if match.group(2) == "mph" else speed


def lanes_for(tags, along_way, oneway, row, stats):
    """Carriles en un sentido: lanes:forward/backward, luego lanes, luego el valor por defecto."""
    key = "lanes:forward" if along_way else "lanes:backward"
    if key in tags:
        lanes = parse_positive_int(tags[key])
        if lanes:
            stats["carriles: lanes:forward/backward"] += 1
            return lanes
        stats[f"carriles: {key} inválido (se ignora)"] += 1
    if "lanes" in tags:
        total = parse_positive_int(tags["lanes"])
        if total:
            if oneway:
                stats["carriles: lanes (vía de un sentido)"] += 1
                return total
            stats["carriles: lanes / 2 (doble sentido)"] += 1
            return max(1, total // 2)
        stats["carriles: lanes inválido (se ignora)"] += 1
    stats["carriles: valor por defecto del tipo de vía"] += 1
    return row["default_lanes"]


def per_lane_capacity(tags, signalized, table, stats):
    highway = tags["highway"]
    row = table[highway]
    if signalized and "signalized_as" in row:
        stats[f"capacidad: {highway} con semáforo -> fila {row['signalized_as']}"] += 1
        return table[row["signalized_as"]]["per_lane"]
    formula = row.get("maxspeed_formula")
    if formula:
        kmh = parse_maxspeed_kmh(tags.get("maxspeed"))
        if kmh is not None:
            stats[f"capacidad: {highway} con fórmula de maxspeed"] += 1
            return min(row["per_lane"], formula["base"] + formula["per_mph"] * kmh / MPH_IN_KMH)
        if "maxspeed" in tags:
            stats[f"capacidad: {highway} con maxspeed no numérico (valor base)"] += 1
    stats[f"capacidad: {highway} valor de la tabla"] += 1
    return row["per_lane"]


# --- Grafo -----------------------------------------------------------------------


class Segment:
    __slots__ = ("refs", "tags", "direction", "way_id")

    def __init__(self, refs, tags, direction, way_id):
        self.refs, self.tags, self.direction, self.way_id = refs, tags, direction, way_id

    def arcs(self):
        """Arcos dirigidos (origen, destino, sigue el orden de la vía)."""
        a, b = self.refs[0], self.refs[-1]
        if self.direction == FORWARD:
            return [(a, b, True)]
        if self.direction == BACKWARD:
            return [(b, a, False)]
        return [(a, b, True), (b, a, False)]


class Network:
    def __init__(self):
        self.nodes = []  # (id, lat, lon, nombre)
        self.streets = []  # (origen, destino, distancia, un_sentido)
        self.capacities = []  # (origen, destino, capacidad)
        self.stats = Counter()
        self.highway_segments = Counter()
        self.length_m = 0.0


def _split_middle(seg):
    m = len(seg.refs) // 2
    return (Segment(seg.refs[: m + 1], seg.tags, seg.direction, seg.way_id),
            Segment(seg.refs[m:], seg.tags, seg.direction, seg.way_id))


def _largest_component(segments):
    parent = {}

    def find(x):
        root = x
        while parent.setdefault(root, root) != root:
            root = parent[root]
        while parent[x] != root:
            parent[x], x = root, parent[x]
        return root

    for seg in segments:
        ra, rb = find(seg.refs[0]), find(seg.refs[-1])
        if ra != rb:
            parent[max(ra, rb)] = min(ra, rb)
    sizes = Counter(find(n) for n in list(parent))
    best = min(sizes, key=lambda r: (-sizes[r], r)) if sizes else None
    return best, find, len(sizes)


def build_network(osm, table, keep_all=False):
    net = Network()
    stats = net.stats

    # 1. Vías para autos con geometría completa.
    kept = []
    for way_id, refs, tags in osm.ways:
        highway = tags.get("highway")
        if highway not in table:
            stats["vías descartadas: highway fuera de la tabla"] += 1
            continue
        reason = exclusion_reason(tags)
        if reason:
            stats[f"vías descartadas: {reason}"] += 1
            continue
        clean = [r for i, r in enumerate(refs) if i == 0 or r != refs[i - 1]]
        if len(clean) < 2:
            stats["vías descartadas: menos de 2 nodos"] += 1
            continue
        if any(osm.coords(r) is None for r in clean):
            stats["vías descartadas: nodo sin coordenadas en el XML"] += 1
            continue
        direction, why = travel_direction(tags)
        stats[f"sentido: {why}"] += 1
        kept.append((way_id, clean, tags, direction))
    stats["vías usadas"] = len(kept)

    # 2. Nodos del grafo: extremos de vía y nodos OSM usados más de una vez.
    all_refs = array.array("q")
    graph_nodes = set()
    for _, refs, _, _ in kept:
        all_refs.extend(refs)
        graph_nodes.add(refs[0])
        graph_nodes.add(refs[-1])
    ordered = sorted(all_refs)
    del all_refs
    graph_nodes.update(ordered[i] for i in range(1, len(ordered)) if ordered[i] == ordered[i - 1])
    del ordered

    # 3. Tramos entre nodos del grafo; lazos y paralelos se parten en su nodo central.
    occupied = set()
    segments = []

    def place(seg, depth=0):
        a, b = seg.refs[0], seg.refs[-1]
        if a == b:
            if len(seg.refs) < 3 or depth > 2:
                stats["tramos descartados: lazo sin nodo intermedio"] += 1
                return
            stats["tramos partidos: lazo (inicio = fin)"] += 1
            for part in _split_middle(seg):
                place(part, depth + 1)
            return
        arcs = {(u, v) for u, v, _ in seg.arcs()}
        if arcs & occupied:
            if len(seg.refs) < 3 or depth > 2:
                stats["tramos descartados: duplicado sin nodo intermedio"] += 1
                return
            stats["tramos partidos: paralelo a otro tramo"] += 1
            for part in _split_middle(seg):
                place(part, depth + 1)
            return
        occupied.update(arcs)
        segments.append(seg)

    for way_id, refs, tags, direction in kept:
        start = 0
        for i in range(1, len(refs)):
            if refs[i] in graph_nodes:
                place(Segment(refs[start : i + 1], tags, direction, way_id))
                start = i

    # 4. Componente débilmente conexa más grande.
    best, find, components = _largest_component(segments)
    stats["componentes débilmente conexas"] = components
    if not keep_all and best is not None:
        before = len(segments)
        segments = [s for s in segments if find(s.refs[0]) == best]
        stats["tramos fuera de la componente principal (descartados)"] = before - len(segments)

    # 5. Salidas.
    names = {}
    for seg in segments:
        dist = sum(haversine_m(*osm.coords(seg.refs[i]), *osm.coords(seg.refs[i + 1]))
                   for i in range(len(seg.refs) - 1))
        if round(dist, 2) <= 0:
            stats["tramos descartados: longitud 0"] += 1
            continue
        highway = seg.tags["highway"]
        net.highway_segments[highway] += 1
        net.length_m += dist
        a, b = seg.refs[0], seg.refs[-1]
        if seg.direction == BOTH:
            net.streets.append((a, b, dist, False))
        else:
            (u, v, _), = seg.arcs()
            net.streets.append((u, v, dist, True))
        signalized = any(r in osm.signals for r in seg.refs)
        if highway == "trunk":
            stats["trunk: tramos con semáforo (fila primary, 855)" if signalized
                  else "trunk: tramos sin semáforo (2 200 o fórmula de maxspeed)"] += 1
        per_lane = per_lane_capacity(seg.tags, signalized, table, stats)
        for u, v, along in seg.arcs():
            lanes = lanes_for(seg.tags, along, seg.direction != BOTH, table[highway], stats)
            net.capacities.append((u, v, lanes * per_lane))
        name = seg.tags.get("name", "").strip()
        for node in (a, b):
            bucket = names.setdefault(node, set())
            if name:
                bucket.add(name)
    for node_id in sorted(names):
        lat, lon = osm.coords(node_id)
        label = " / ".join(sorted(names[node_id])[:MAX_NAMES_PER_NODE])
        net.nodes.append((node_id, lat, lon, label))
    net.streets.sort()
    net.capacities.sort()
    return net


# --- Escritura -------------------------------------------------------------------


def _fmt_number(x):
    return str(int(x)) if float(x).is_integer() else f"{x:.1f}"


def write_outputs(net, out_dir):
    out_dir = Path(out_dir)
    counts = {
        "nodos.csv": write_csv(out_dir / "nodos.csv", NODES_HEADER,
                               ((n, f"{la:.7f}", f"{lo:.7f}", name) for n, la, lo, name in net.nodes)),
        "calles.csv": write_csv(out_dir / "calles.csv", STREETS_HEADER,
                                ((a, b, f"{d:.2f}", "True" if one else "False")
                                 for a, b, d, one in net.streets)),
        "capacidades.csv": write_csv(out_dir / "capacidades.csv", CAPACITIES_HEADER,
                                     ((a, b, _fmt_number(c)) for a, b, c in net.capacities)),
    }
    return counts


def _git_commit():
    try:
        out = subprocess.run(["git", "-C", str(REPO_ROOT), "rev-parse", "--short", "HEAD"],
                             capture_output=True, text=True, check=True)
        return out.stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "desconocido"


def write_source(net, out_dir, raw_path, counts, command):
    raw_path = Path(raw_path)
    meta_path = raw_path.parent / "download.json"
    meta = json.loads(meta_path.read_text(encoding="utf-8")) if meta_path.exists() else {}
    lines = [
        "# SOURCE — red vial de OpenStreetMap",
        "",
        "Generado por `scripts/data/osm_ingest.py`; no se edita a mano.",
        "",
        "## Fuente y licencia",
        "",
        "- **Datos:** © OpenStreetMap contributors, disponibles bajo la Open Database",
        "  License (ODbL) 1.0: <https://www.openstreetmap.org/copyright>.",
        "- Estos CSV son una **base de datos derivada** de OpenStreetMap: se distribuyen",
        "  bajo la misma ODbL 1.0 (no bajo la licencia MIT del código del repositorio).",
        "",
        "## Descarga",
        "",
        f"- Instantánea de OSM (`osm_base`): {meta.get('osm_base') or 'no registrada'}",
        f"- Descargado (UTC): {meta.get('downloaded_at_utc', 'no registrado')}",
        f"- Servidor: {meta.get('endpoint', 'no registrado')}",
        f"- Rectángulo (sur, oeste, norte, este): {meta.get('bbox', 'no registrado')}",
        f"- Archivo crudo: `{raw_path.name}`, {meta.get('bytes', raw_path.stat().st_size)} bytes,"
        f" SHA-256 `{sha256_of(raw_path)}`",
        "",
        "Consulta de Overpass:",
        "",
        "```",
        (meta.get("query") or "no registrada").rstrip(),
        "```",
        "",
        "## Generación",
        "",
        f"- Comando: `{command}`",
        f"- Script: commit base `{_git_commit()}`, SHA-256 de `osm_ingest.py`"
        f" `{sha256_of(SCRIPT_PATH)[:16]}`, de `osm_capacity_table.json` `{sha256_of(TABLE_PATH)[:16]}`",
        "- Reglas: cabecera de `scripts/data/osm_ingest.py`; tabla de capacidades y sus fuentes:",
        "  `docs/data-contracts.md`, sección *capacities*.",
        "",
        "## Resultado",
        "",
        "| Archivo | Filas |",
        "|---|---:|",
        *[f"| `{name}` | {rows} |" for name, rows in counts.items()],
        "",
        f"Longitud total de los tramos: {net.length_m / 1000:.1f} km.",
        "",
        "| `highway` | Tramos |",
        "|---|---:|",
        *[f"| `{hw}` | {n} |" for hw, n in sorted(net.highway_segments.items())],
        "",
        "## Conteos de cada regla",
        "",
        "| Regla | Conteo |",
        "|---|---:|",
        *[f"| {key} | {value} |" for key, value in sorted(net.stats.items())],
        "",
    ]
    (Path(out_dir) / "SOURCE.md").write_text("\n".join(lines), encoding="utf-8", newline="\n")


def build(raw_path, out_dir, keep_all=False, validate=True, urban_os=None, command=""):
    raw_path, out_dir = Path(raw_path), Path(out_dir)
    if not raw_path.exists():
        raise OsmError(f"no existe {raw_path}; corre primero `download`")
    started = time.perf_counter()
    osm = parse_osm(raw_path)
    print(f"  XML leído: {len(osm.node_ids)} nodos OSM, {len(osm.ways)} vías, "
          f"{len(osm.signals)} semáforos ({time.perf_counter() - started:.1f} s)")
    net = build_network(osm, load_table(), keep_all=keep_all)
    del osm
    counts = write_outputs(net, out_dir)
    write_source(net, out_dir, raw_path, counts, command)
    for name, rows in counts.items():
        print(f"  {out_dir / name}: {rows} filas")
    for key in sorted(k for k in net.stats if k.startswith("trunk:")):
        print(f"  {key}: {net.stats[key]}")
    if validate:
        validate_with_engine(out_dir, urban_os)
    return net, counts


# --- CLI -------------------------------------------------------------------------


def main(argv=None):
    # La consola de Windows usa cp1252: un nombre de calle fuera de esa página no debe tumbar el script.
    sys.stdout.reconfigure(errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("command", choices=("download", "build", "all"))
    parser.add_argument("--area", help="área con nombre de osm_areas.json")
    parser.add_argument("--bbox", type=parse_bbox, help="sur,oeste,norte,este (sustituye el del área)")
    parser.add_argument("--name", help="nombre de la descarga sin --area (carpeta data/raw/osm/<name>)")
    parser.add_argument("--raw-dir", help="carpeta de la descarga (por defecto data/raw/osm/<área>)")
    parser.add_argument("--raw", help="XML de OSM para build (por defecto <raw-dir>/map.osm)")
    parser.add_argument("--out", help="carpeta de salida de build (por defecto la del área)")
    parser.add_argument("--endpoint", default=DEFAULT_ENDPOINT)
    parser.add_argument("--timeout", type=int, default=300, help="tiempo máximo de Overpass en segundos")
    parser.add_argument("--keep-all", action="store_true", help="conserva todas las componentes")
    parser.add_argument("--urban-os", help="ejecutable para validar")
    parser.add_argument("--no-validate", action="store_true")
    args = parser.parse_args(argv)

    area = {}
    name = args.name
    if args.area:
        areas = load_areas()
        if args.area not in areas:
            parser.error(f"área desconocida: {args.area} (hay: {', '.join(sorted(areas))})")
        area, name = areas[args.area], args.area
    bbox = args.bbox or area.get("bbox")
    raw_dir = Path(args.raw_dir) if args.raw_dir else (REPO_ROOT / "data" / "raw" / "osm" / name if name else None)
    raw = Path(args.raw) if args.raw else (raw_dir / "map.osm" if raw_dir else None)
    out = Path(args.out) if args.out else (REPO_ROOT / area["out"] if area else None)
    command = "python -I scripts/data/osm_ingest.py " + " ".join(argv if argv is not None else sys.argv[1:])

    try:
        if args.command in ("download", "all"):
            if bbox is None or raw_dir is None:
                parser.error("download necesita --area, o --bbox con --name o --raw-dir")
            print(f"Descargando {bbox} de {args.endpoint}")
            download(bbox, raw_dir, args.endpoint, args.timeout)
        if args.command in ("build", "all"):
            if raw is None or out is None:
                parser.error("build necesita --area, o --raw con --out")
            print(f"Construyendo el grafo desde {raw}")
            build(raw, out, args.keep_all, not args.no_validate, args.urban_os, command)
    except OsmError as err:
        sys.exit(f"ERROR: {err}")
    except urllib.error.URLError as err:
        sys.exit(f"ERROR: no se pudo conectar con {args.endpoint}: {err.reason}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
