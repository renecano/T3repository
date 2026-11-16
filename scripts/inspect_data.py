#!/usr/bin/env python3
"""Inspección reproducible de los datos del profesor (solo lectura).

Genera en stdout el informe usado para docs/data-findings.md:
encabezados, tipos, filas, finales de línea, BOM, valores de "Es_Un_Sentido",
duplicados, referencias a nodos inexistentes, nodos aislados, distancias
nulas o negativas, conectividad y estadísticas de traffic_logs.txt.

Uso:
    python -I scripts/inspect_data.py [--data data/sample]

Solo usa la biblioteca estándar. Lee los archivos en streaming (línea por
línea o por bloques); nunca carga un archivo completo en memoria.
"""

from __future__ import annotations

import argparse
import codecs
import collections
import csv
import hashlib
import math
import os
import sys

CHUNK = 1 << 16


def sha256_of(path: str) -> str:
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(CHUNK), b""):
            digest.update(block)
    return digest.hexdigest()


def line_ending_profile(path: str) -> dict:
    """Cuenta CRLF, LF sueltos y CR sueltos sin cargar el archivo completo."""
    crlf = lf = cr = 0
    has_bom = False
    last_byte = b""
    prev_cr = False
    first = True
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(CHUNK), b""):
            if first:
                has_bom = block.startswith(b"\xef\xbb\xbf")
                first = False
            for byte in block:
                if byte == 0x0A:
                    if prev_cr:
                        crlf += 1
                    else:
                        lf += 1
                    prev_cr = False
                else:
                    if prev_cr:
                        cr += 1
                    prev_cr = byte == 0x0D
            last_byte = block[-1:]
    if prev_cr:
        cr += 1
    return {
        "bom": has_bom,
        "crlf": crlf,
        "lf": lf,
        "cr": cr,
        "ends_with_newline": last_byte in (b"\n", b"\r"),
    }


def is_utf8(path: str) -> bool:
    dec = codecs.getincrementaldecoder("utf-8")()
    with open(path, "rb") as handle:
        try:
            for block in iter(lambda: handle.read(CHUNK), b""):
                dec.decode(block)
            dec.decode(b"", final=True)
        except UnicodeDecodeError:
            return False
    return True


def infer_type(values: list[str]) -> str:
    def all_match(pred) -> bool:
        return all(pred(v) for v in values if v != "")

    def is_int(v: str) -> bool:
        try:
            int(v)
            return True
        except ValueError:
            return False

    def is_float(v: str) -> bool:
        try:
            return math.isfinite(float(v))
        except ValueError:
            return False

    if all_match(is_int):
        return "entero"
    if all_match(is_float):
        return "real"
    if all_match(lambda v: v in ("True", "False")):
        return "booleano (True/False)"
    return "texto"


def read_csv(path: str):
    with open(path, "r", encoding="utf-8-sig", newline="") as handle:
        reader = csv.reader(handle)
        header = next(reader)
        rows = []
        for line_no, row in enumerate(reader, start=2):
            rows.append((line_no, row))
        return header, rows


def describe_columns(header, rows):
    out = []
    for idx, name in enumerate(header):
        values = [r[idx] for _, r in rows if idx < len(r)]
        empties = sum(1 for v in values if v.strip() == "")
        out.append((name, infer_type(values), empties))
    return out


def weak_components(node_ids, edges):
    adj = collections.defaultdict(set)
    for u, v in edges:
        adj[u].add(v)
        adj[v].add(u)
    seen, comps = set(), []
    for start in sorted(node_ids):
        if start in seen:
            continue
        stack, comp = [start], []
        seen.add(start)
        while stack:
            cur = stack.pop()
            comp.append(cur)
            for nxt in adj[cur]:
                if nxt not in seen:
                    seen.add(nxt)
                    stack.append(nxt)
        comps.append(sorted(comp))
    return comps


def reachable(start, adj):
    seen, stack = {start}, [start]
    while stack:
        cur = stack.pop()
        for nxt in adj[cur]:
            if nxt not in seen:
                seen.add(nxt)
                stack.append(nxt)
    return seen


def has_directed_cycle(node_ids, arcs):
    indeg = {n: 0 for n in node_ids}
    adj = collections.defaultdict(list)
    for u, v in arcs:
        adj[u].append(v)
        indeg[v] = indeg.get(v, 0) + 1
        indeg.setdefault(u, 0)
    queue = [n for n, d in indeg.items() if d == 0]
    visited = 0
    while queue:
        cur = queue.pop()
        visited += 1
        for nxt in adj[cur]:
            indeg[nxt] -= 1
            if indeg[nxt] == 0:
                queue.append(nxt)
    return visited != len(indeg)


def report_file_header(path: str) -> None:
    size = os.path.getsize(path)
    prof = line_ending_profile(path)
    print(f"### {os.path.basename(path)}")
    print(f"- Tamaño: {size} bytes ({size / (1 << 20):.3f} MiB)")
    print(f"- SHA-256: `{sha256_of(path)}`")
    print(f"- UTF-8 válido: {'sí' if is_utf8(path) else 'NO'}; BOM: {'sí' if prof['bom'] else 'no'}")
    print(
        f"- Finales de línea: CRLF={prof['crlf']}, LF={prof['lf']}, CR={prof['cr']}; "
        f"termina en salto de línea: {'sí' if prof['ends_with_newline'] else 'no'}"
    )


def inspect_nodes(path):
    report_file_header(path)
    header, rows = read_csv(path)
    print(f"- Encabezado: `{','.join(header)}`")
    print(f"- Filas de datos: {len(rows)}")
    for name, kind, empties in describe_columns(header, rows):
        print(f"  - `{name}`: {kind}; vacíos={empties}")
    ids = [int(r[0]) for _, r in rows]
    dup = [i for i, c in collections.Counter(ids).items() if c > 1]
    print(f"- IDs duplicados: {dup or 'ninguno'}")
    print(f"- Rango de IDs: {min(ids)}..{max(ids)}; contiguos: {sorted(ids) == list(range(min(ids), max(ids) + 1))}")
    lats = [float(r[1]) for _, r in rows]
    lons = [float(r[2]) for _, r in rows]
    print(f"- Latitud: [{min(lats)}, {max(lats)}]; Longitud: [{min(lons)}, {max(lons)}]")
    coords = collections.Counter(zip(lats, lons))
    print(f"- Coordenadas repetidas: {[c for c, k in coords.items() if k > 1] or 'ninguna'}")
    names = collections.Counter(r[3] for _, r in rows)
    print(f"- Nombres repetidos: {[n for n, k in names.items() if k > 1] or 'ninguno'}")
    non_ascii = [r[3] for _, r in rows if any(ord(ch) > 127 for ch in r[3])]
    print(f"- Nombres con caracteres no ASCII: {non_ascii}")
    print()
    return set(ids)


def inspect_streets(path, node_ids):
    report_file_header(path)
    header, rows = read_csv(path)
    print(f"- Encabezado: `{','.join(header)}`")
    print(f"- Filas de datos: {len(rows)}")
    for name, kind, empties in describe_columns(header, rows):
        print(f"  - `{name}`: {kind}; vacíos={empties}")
    sentido = collections.Counter(r[3] for _, r in rows)
    print(f"- Valores de `{header[3]}`: {dict(sentido)}")
    dists = [float(r[2]) for _, r in rows]
    print(f"- Distancia: min={min(dists)}, max={max(dists)}, total={sum(dists)}")
    bad = [(ln, r) for ln, r in rows if float(r[2]) <= 0]
    print(f"- Distancias nulas o negativas: {bad or 'ninguna'}")
    selfloops = [(ln, r) for ln, r in rows if r[0] == r[1]]
    print(f"- Lazos (origen == destino): {selfloops or 'ninguno'}")

    exact = collections.Counter((r[0], r[1]) for _, r in rows)
    print(f"- Pares (origen, destino) repetidos exactos: {[k for k, c in exact.items() if c > 1] or 'ninguno'}")
    unordered = collections.defaultdict(list)
    for ln, r in rows:
        key = tuple(sorted((int(r[0]), int(r[1]))))
        unordered[key].append((ln, r))
    print("- Pares no ordenados que aparecen más de una vez (posibles duplicados o sentidos opuestos):")
    any_pair = False
    for key, items in sorted(unordered.items()):
        if len(items) > 1:
            any_pair = True
            desc = "; ".join(f"línea {ln}: {','.join(r)}" for ln, r in items)
            print(f"  - {key}: {desc}")
    if not any_pair:
        print("  - ninguno")

    refs = set()
    missing = []
    for ln, r in rows:
        for col in (0, 1):
            nid = int(r[col])
            refs.add(nid)
            if nid not in node_ids:
                missing.append((ln, header[col], nid))
    print(f"- Referencias a nodos inexistentes: {missing or 'ninguna'}")
    isolated = sorted(node_ids - refs)
    print(f"- Nodos aislados (sin ninguna calle): {isolated or 'ninguno'}")

    undirected = [(int(r[0]), int(r[1])) for _, r in rows]
    comps = weak_components(node_ids, undirected)
    print(f"- Componentes conexas (ignorando sentido): {len(comps)} -> {comps}")

    # Interpretación: Es_Un_Sentido=True -> solo origen->destino; False -> ambos sentidos.
    arcs = []
    for _, r in rows:
        u, v = int(r[0]), int(r[1])
        arcs.append((u, v))
        if r[3] == "False":
            arcs.append((v, u))
    adj = collections.defaultdict(set)
    radj = collections.defaultdict(set)
    for u, v in arcs:
        adj[u].add(v)
        radj[v].add(u)
    start = min(node_ids)
    strongly = reachable(start, adj) == node_ids and reachable(start, radj) == node_ids
    print(f"- Arcos dirigidos resultantes (True=1 arco, False=2 arcos): {len(arcs)}")
    print(f"- Fuertemente conexo con esa interpretación: {'sí' if strongly else 'no'}")
    one_way = [(int(r[0]), int(r[1])) for _, r in rows if r[3] == "True"]
    print(f"- Subgrafo de calles de un sentido tiene ciclo dirigido: {'sí' if has_directed_cycle(node_ids, one_way) else 'no'}")
    print(f"- Grafo dirigido completo tiene ciclo dirigido (no es DAG): {'sí' if has_directed_cycle(node_ids, arcs) else 'no'}")
    print()


def inspect_traffic(path):
    report_file_header(path)
    counts = collections.Counter()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(CHUNK), b""):
            counts.update(block)
    pretty = {repr(chr(b)): c for b, c in sorted(counts.items())}
    print(f"- Símbolos y frecuencias: {pretty}")
    print("- No se usa: pertenece al Módulo 1 (cadenas), descartado por el equipo.")
    print()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--data", default=os.path.join("data", "sample"))
    args = parser.parse_args()

    nodes = os.path.join(args.data, "nodos.csv")
    streets = os.path.join(args.data, "calles.csv")
    traffic = os.path.join(args.data, "traffic_logs.txt")
    for path in (nodes, streets):
        if not os.path.isfile(path):
            print(f"error: no existe {path}", file=sys.stderr)
            return 2

    node_ids = inspect_nodes(nodes)
    inspect_streets(streets, node_ids)
    if os.path.isfile(traffic):
        inspect_traffic(traffic)
    return 0


if __name__ == "__main__":
    sys.exit(main())
