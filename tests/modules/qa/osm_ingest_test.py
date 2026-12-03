#!/usr/bin/env python3
"""Pruebas de scripts/data/osm_ingest.py (Data & QA). Las corre ctest (qa.data.osm_ingest_unit).

    python -I tests/modules/qa/osm_ingest_test.py [--urban-os <ruta>]

Dos grupos:
  * Reglas, con XML de OSM escritos a mano (IDs inventados, solo para ejercitar cada regla).
  * Un extracto real de OSM del centro de Toluca (fixtures/osm_centro_toluca, ODbL), de punta a
    punta: la salida pasa `urban_os validate`, es determinista y conserva la longitud de las vías.
Además comprueba que osm_capacity_table.json coincide con la tabla de docs/data-contracts.md.
"""

import csv
import math
import re
import subprocess
import sys
import tempfile
import unittest
from collections import Counter
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "scripts" / "data"))
import osm_ingest  # noqa: E402
from common import haversine_m  # noqa: E402

FIXTURE = Path(__file__).resolve().parent / "fixtures" / "osm_centro_toluca" / "map.osm"
URBAN_OS = None  # se llena con --urban-os


def osm_xml(nodes, ways):
    """nodes: [(id, lat, lon, {tags})]; ways: [(id, [refs], {tags})]."""
    out = ['<?xml version="1.0" encoding="UTF-8"?>', '<osm version="0.6">',
           '<meta osm_base="2000-01-01T00:00:00Z"/>']
    for node_id, lat, lon, tags in nodes:
        inner = "".join(f'<tag k="{k}" v="{v}"/>' for k, v in tags.items())
        out.append(f'<node id="{node_id}" lat="{lat}" lon="{lon}">{inner}</node>')
    for way_id, refs, tags in ways:
        inner = "".join(f'<nd ref="{r}"/>' for r in refs)
        inner += "".join(f'<tag k="{k}" v="{v}"/>' for k, v in tags.items())
        out.append(f'<way id="{way_id}">{inner}</way>')
    out.append("</osm>")
    return "\n".join(out)


def grid_nodes(count, signals=()):
    """Nodos 1..count sobre una línea este-oeste, ~10 m entre cada uno."""
    return [(i, 19.29, -99.66 + i * 0.0001, {"highway": "traffic_signals"} if i in signals else {})
            for i in range(1, count + 1)]


def dijkstra(adjacency, source):
    import heapq

    dist, heap = {source: 0.0}, [(0.0, source)]
    while heap:
        d, u = heapq.heappop(heap)
        if d > dist[u]:
            continue
        for v, w in adjacency.get(u, ()):
            if d + w < dist.get(v, math.inf):
                dist[v] = d + w
                heapq.heappush(heap, (d + w, v))
    return dist


class Built:
    def __init__(self, nodes, ways, keep_all=True):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "map.osm"
            path.write_text(osm_xml(nodes, ways), encoding="utf-8")
            self.osm = osm_ingest.parse_osm(path)
        self.net = osm_ingest.build_network(self.osm, osm_ingest.load_table(), keep_all=keep_all)
        self.streets = {(a, b): (round(d, 2), one) for a, b, d, one in self.net.streets}
        self.caps = {(a, b): c for a, b, c in self.net.capacities}
        self.node_ids = [n for n, *_ in self.net.nodes]


class RuleTests(unittest.TestCase):
    def test_graph_nodes_are_intersections_and_ends(self):
        # Vía 10: 1-2-3-4-5; vía 11 cruza en 3 (6-3-7). Nodos del grafo: 1, 3, 5, 6, 7.
        b = Built(grid_nodes(7), [(10, [1, 2, 3, 4, 5], {"highway": "residential"}),
                                  (11, [6, 3, 7], {"highway": "residential"})])
        self.assertEqual(b.node_ids, [1, 3, 5, 6, 7])
        self.assertEqual(set(b.streets), {(1, 3), (3, 5), (6, 3), (3, 7)})

    def test_distance_sums_haversine_along_geometry(self):
        nodes = [(1, 19.29, -99.66, {}), (2, 19.291, -99.66, {}), (3, 19.291, -99.659, {})]
        b = Built(nodes, [(10, [1, 2, 3], {"highway": "residential"})])
        expected = haversine_m(19.29, -99.66, 19.291, -99.66) + haversine_m(19.291, -99.66, 19.291, -99.659)
        self.assertAlmostEqual(b.net.streets[0][2], expected, places=6)
        self.assertGreater(expected, haversine_m(19.29, -99.66, 19.291, -99.659))  # no es la recta

    def test_oneway_values(self):
        cases = {"yes": ((1, 2), True), "true": ((1, 2), True), "1": ((1, 2), True),
                 "-1": ((2, 1), True), "no": ((1, 2), False), "reversible": ((1, 2), False)}
        for value, (arc, one) in cases.items():
            with self.subTest(oneway=value):
                b = Built(grid_nodes(2), [(10, [1, 2], {"highway": "residential", "oneway": value})])
                self.assertEqual(b.streets, {arc: (b.streets[arc][0], one)})

    def test_implicit_oneway_motorway_and_roundabout(self):
        for tags in ({"highway": "motorway"}, {"highway": "primary", "junction": "roundabout"}):
            with self.subTest(tags=tags):
                b = Built(grid_nodes(2), [(10, [1, 2], tags)])
                self.assertEqual(list(b.streets.values())[0][1], True)
        b = Built(grid_nodes(2), [(10, [1, 2], {"highway": "motorway", "oneway": "no"})])
        self.assertEqual(list(b.streets.values())[0][1], False)  # lo explícito gana

    def test_closed_roundabout_is_split_without_self_loops(self):
        nodes = [(1, 19.290, -99.660, {}), (2, 19.2901, -99.6599, {}), (3, 19.2902, -99.660, {}),
                 (4, 19.2901, -99.6601, {})]
        b = Built(nodes, [(10, [1, 2, 3, 4, 1], {"highway": "tertiary", "junction": "roundabout"})])
        self.assertTrue(all(a != c for a, c in b.streets))
        self.assertEqual(len(b.streets), 2)
        self.assertTrue(all(one for _, one in b.streets.values()))
        self.assertEqual(b.net.stats["tramos partidos: lazo (inicio = fin)"], 1)

    def test_parallel_segments_are_split_or_dropped(self):
        # Dos vías entre 1 y 3: la segunda (por 2 y 4) se parte en su nodo central.
        nodes = grid_nodes(4)
        b = Built(nodes, [(10, [1, 3], {"highway": "residential"}),
                          (11, [1, 2, 4, 3], {"highway": "residential"})])
        self.assertIn((1, 3), b.streets)
        self.assertEqual(len(b.streets), 3)
        self.assertEqual(b.net.stats["tramos partidos: paralelo a otro tramo"], 1)
        # Duplicado exacto de dos nodos: se descarta.
        b = Built(grid_nodes(2), [(10, [1, 2], {"highway": "residential"}),
                                  (11, [1, 2], {"highway": "residential"})])
        self.assertEqual(len(b.streets), 1)
        self.assertEqual(b.net.stats["tramos descartados: duplicado sin nodo intermedio"], 1)

    def test_opposite_oneways_between_same_nodes_are_kept(self):
        b = Built(grid_nodes(2), [(10, [1, 2], {"highway": "primary", "oneway": "yes"}),
                                  (11, [2, 1], {"highway": "primary", "oneway": "yes"})])
        self.assertEqual(set(b.streets), {(1, 2), (2, 1)})

    def test_non_car_ways_are_dropped(self):
        for tags in ({"highway": "footway"}, {"highway": "service"},
                     {"highway": "residential", "access": "private"},
                     {"highway": "residential", "motor_vehicle": "no"},
                     {"highway": "residential", "area": "yes"}):
            with self.subTest(tags=tags):
                b = Built(grid_nodes(2), [(10, [1, 2], tags)])
                self.assertEqual(b.streets, {})

    def test_lanes_rules(self):
        cases = [
            ({"lanes": "4"}, {(1, 2): 2 * 855, (2, 1): 2 * 855}),            # lanes / 2
            ({"lanes": "1"}, {(1, 2): 855, (2, 1): 855}),                    # mínimo 1
            ({"lanes": "3", "oneway": "yes"}, {(1, 2): 3 * 855}),            # completo en un sentido
            ({"lanes:forward": "3", "lanes:backward": "1"}, {(1, 2): 3 * 855, (2, 1): 855}),
            ({"lanes:backward": "2", "oneway": "-1"}, {(2, 1): 2 * 855}),
            ({}, {(1, 2): 855, (2, 1): 855}),                                # por defecto
            ({"lanes": "2;3"}, {(1, 2): 855, (2, 1): 855}),                  # inválido -> defecto
        ]
        for extra, expected in cases:
            with self.subTest(tags=extra):
                b = Built(grid_nodes(2), [(10, [1, 2], {"highway": "primary", **extra})])
                self.assertEqual(b.caps, expected)

    def test_capacity_per_highway_follows_table(self):
        table = osm_ingest.load_table()
        for highway, row in table.items():
            with self.subTest(highway=highway):
                b = Built(grid_nodes(2), [(10, [1, 2], {"highway": highway, "oneway": "yes"})])
                self.assertEqual(b.caps, {(1, 2): row["default_lanes"] * row["per_lane"]})

    def test_trunk_with_signal_uses_primary_row(self):
        # Semáforo en el nodo 2 (intermedio del tramo 1-3); el tramo 3-5 no tiene.
        b = Built(grid_nodes(5, signals={2}),
                  [(10, [1, 2, 3], {"highway": "trunk", "oneway": "yes"}),
                   (11, [3, 4, 5], {"highway": "trunk", "oneway": "yes"})])
        self.assertEqual(b.caps, {(1, 3): 2 * 855, (3, 5): 2 * 2200})
        self.assertEqual(b.net.stats["trunk: tramos con semáforo (fila primary, 855)"], 1)
        self.assertEqual(b.net.stats["trunk: tramos sin semáforo (2 200 o fórmula de maxspeed)"], 1)
        # El semáforo en un extremo también cuenta (el tramo lo contiene).
        b = Built(grid_nodes(2, signals={2}), [(10, [1, 2], {"highway": "trunk", "oneway": "yes"})])
        self.assertEqual(b.caps, {(1, 2): 2 * 855})

    def test_maxspeed_formula_and_cap(self):
        b = Built(grid_nodes(2), [(10, [1, 2], {"highway": "trunk", "oneway": "yes", "maxspeed": "80"})])
        self.assertAlmostEqual(b.caps[(1, 2)], 2 * (1000 + 20 * 80 / 1.609344))
        b = Built(grid_nodes(2), [(10, [1, 2], {"highway": "motorway", "maxspeed": "130"})])
        self.assertEqual(b.caps[(1, 2)], 2 * 2400)  # tope
        b = Built(grid_nodes(2), [(10, [1, 2], {"highway": "motorway", "maxspeed": "50 mph"})])
        self.assertAlmostEqual(b.caps[(1, 2)], 2 * (1700 + 10 * 50))
        b = Built(grid_nodes(2), [(10, [1, 2], {"highway": "motorway", "maxspeed": "MX:urban"})])
        self.assertEqual(b.caps[(1, 2)], 2 * 2400)  # no numérico -> valor base

    def test_largest_component_kept(self):
        b = Built(grid_nodes(6), [(10, [1, 2, 3], {"highway": "residential"}),
                                  (11, [3, 4], {"highway": "residential"}),
                                  (12, [5, 6], {"highway": "residential"})], keep_all=False)
        self.assertEqual(b.node_ids, [1, 3, 4])
        self.assertEqual(b.net.stats["componentes débilmente conexas"], 2)

    def test_overpass_remark_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "map.osm"
            path.write_text('<osm><remark>runtime error: timeout</remark></osm>', encoding="utf-8")
            with self.assertRaises(osm_ingest.OsmError):
                osm_ingest.parse_osm(path)


class DocumentTests(unittest.TestCase):
    def test_table_matches_data_contracts(self):
        doc = (REPO / "docs" / "data-contracts.md").read_text(encoding="utf-8")
        rows = [line for line in doc.splitlines() if re.match(r"^\| `[a-z_]+`", line)]
        documented = {}
        for line in rows:
            cells = [c.strip() for c in line.strip("|").split("|")]
            if len(cells) != 4:
                continue
            bold = [re.search(r"\*\*([\d\s]+)\*\*", cells[i]) for i in (1, 2)]
            if not all(bold):
                continue
            capacity, lanes = (int(m.group(1).replace(" ", "")) for m in bold)
            for highway in re.findall(r"`([a-z_]+)`", cells[0]):
                documented[highway] = (capacity, lanes)
        table = {k: (v["per_lane"], v["default_lanes"]) for k, v in osm_ingest.load_table().items()}
        self.assertEqual(documented, table)


class FixtureTests(unittest.TestCase):
    """Extracto real del centro de Toluca: © OpenStreetMap contributors, ODbL 1.0."""

    def build(self, out):
        return osm_ingest.build(FIXTURE, out, validate=URBAN_OS is not None, urban_os=URBAN_OS,
                                command="prueba")

    def test_end_to_end_valid_and_deterministic(self):
        with tempfile.TemporaryDirectory() as tmp:
            a, b = Path(tmp) / "a", Path(tmp) / "b"
            net, counts = self.build(a)
            self.build(b)
            for name in ("nodos.csv", "calles.csv", "capacidades.csv"):
                self.assertEqual((a / name).read_bytes(), (b / name).read_bytes(), name)
            self.assertGreater(counts["calles.csv"], 10)
            source = (a / "SOURCE.md").read_text(encoding="utf-8")
            self.assertIn("© OpenStreetMap contributors", source)
            self.assertIn("ODbL", source)

    def test_length_is_preserved(self):
        osm = osm_ingest.parse_osm(FIXTURE)
        table = osm_ingest.load_table()
        net = osm_ingest.build_network(osm, table, keep_all=True)
        total = 0.0
        for _, refs, tags in osm.ways:
            if tags.get("highway") in table and osm_ingest.exclusion_reason(tags) is None:
                total += sum(haversine_m(*osm.coords(refs[i]), *osm.coords(refs[i + 1]))
                             for i in range(len(refs) - 1))
        self.assertEqual(net.stats["tramos descartados: duplicado sin nodo intermedio"], 0)
        self.assertTrue(math.isclose(net.length_m, total, rel_tol=1e-9))

    def test_shortest_distances_match_raw_osm_graph(self):
        """Dijkstra sobre el grafo crudo (cada nodo OSM, sin partir) == sobre calles.csv generado."""
        osm = osm_ingest.parse_osm(FIXTURE)
        table = osm_ingest.load_table()
        raw = {}
        for _, refs, tags in osm.ways:
            if tags.get("highway") not in table or osm_ingest.exclusion_reason(tags) is not None:
                continue
            direction, _ = osm_ingest.travel_direction(tags)
            for u, v in zip(refs, refs[1:]):
                w = haversine_m(*osm.coords(u), *osm.coords(v))
                if direction in (osm_ingest.FORWARD, osm_ingest.BOTH):
                    raw.setdefault(u, []).append((v, w))
                if direction in (osm_ingest.BACKWARD, osm_ingest.BOTH):
                    raw.setdefault(v, []).append((u, w))
        net = osm_ingest.build_network(osm, table, keep_all=True)
        built = {}
        for a, b, d, one in net.streets:
            built.setdefault(a, []).append((b, round(d, 2)))
            if not one:
                built.setdefault(b, []).append((a, round(d, 2)))
        graph_nodes = [n for n, *_ in net.nodes]
        for source in graph_nodes:
            expected, got = dijkstra(raw, source), dijkstra(built, source)
            for target in graph_nodes:
                with self.subTest(source=source, target=target):
                    self.assertEqual(target in expected, target in got)
                    if target in got:
                        self.assertAlmostEqual(got[target], expected[target], delta=0.05)

    def test_every_street_has_its_capacities(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.build(Path(tmp))
            with (Path(tmp) / "calles.csv").open(encoding="utf-8") as f:
                streets = list(csv.DictReader(f))
            with (Path(tmp) / "capacidades.csv").open(encoding="utf-8") as f:
                caps = Counter((r["Origen_ID"], r["Destino_ID"]) for r in csv.DictReader(f))
        expected = Counter()
        for s in streets:
            expected[(s["Origen_ID"], s["Destino_ID"])] += 1
            if s["Es_Un_Sentido"] == "False":
                expected[(s["Destino_ID"], s["Origen_ID"])] += 1
        self.assertEqual(caps, expected)


if __name__ == "__main__":
    args = sys.argv[1:]
    if "--urban-os" in args:
        i = args.index("--urban-os")
        URBAN_OS = args[i + 1]
        del args[i : i + 2]
    sys.stdout.reconfigure(errors="replace")
    unittest.main(argv=[sys.argv[0], *args], verbosity=2)
