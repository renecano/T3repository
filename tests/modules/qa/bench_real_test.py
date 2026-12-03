#!/usr/bin/env python3
"""Pruebas de la campaña real de scripts/bench.py (Data & QA). Las corre ctest (qa.bench.real_unit).

    python -I tests/modules/qa/bench_real_test.py

Sin datos grandes ni matplotlib: filas escritas a mano para las tablas generadas, un archivo
temporal para los marcadores y un calles.csv pequeño para los pares origen-destino.
"""

import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "scripts"))
import bench  # noqa: E402

ENV = {"campana": "prueba", "cpu": "cpu", "ram_gb": 8, "so": "so", "compilador": "cc", "preset": "release",
       "commit": "abc", "fecha_utc": "2026-12-03", "repeticiones": 10, "calentamiento": 2, "tope_memoria_mb": 4096}


def row(alg, impl, case, n, m, ms, **metrics):
    return {"algoritmo": alg, "implementacion": impl, "caso": case, "n": n, "m": m, "tiempo_ms_mediana": ms,
            "tiempo_ms_desv": 0.0, "memoria_pico_mb": 1.0, "metricas": metrics, "sintetico": False}


ROWS = [
    row("dijkstra", "motor", "demo: par 1", 100, 150, 1.0, extractions=10),
    row("dijkstra", "motor", "demo: par 2", 100, 150, 3.0, extractions=30),
    row("dijkstra", "heap", "demo: recorrido completo", 101, 150, 2.0),
    row("dijkstra", "sin_heap", "demo: recorrido completo", 101, 150, 50.0),
    row("max_flow_edmonds_karp", "motor", "demo: par 1", 100, 200, 3.0, augmenting_paths=2),
    row("knapsack_01", "motor", "V: 1000 kg", 15, 1000, 0.01, subconjuntos_fuerza_bruta=2 ** 15),
    row("knapsack_01", "motor", "W: 8000 kg", 15, 8000, 0.08, subconjuntos_fuerza_bruta=2 ** 15),
    row("optimal_bst", "motor", "colonias demo", 10, 0, 1.0, optimal_cost=2.0, balanced_cost=4.0,
        relative_improvement=0.5),
    row("voronoi_locate", "motor", "punto 1", 70, 0, 0.001),
    row("voronoi_locate", "motor", "punto 2", 70, 0, 0.003),
]


class TableTests(unittest.TestCase):
    def setUp(self):
        self.text = bench.real_tables(ROWS, ENV)

    def test_groups_pairs_and_points(self):
        self.assertIn("| `dijkstra` | motor | demo | OSM (ODbL) | 100 | 150 | 2 | 2.000 | 1.000 – 3.000 |", self.text)
        self.assertIn("| 100 puntos al azar |", self.text)
        self.assertIn("Mediana por consulta: 2.00 µs", self.text)

    def test_alternatives_and_theory(self):
        self.assertIn("2.000 ms | 50.000 ms | 25× más rápido |", self.text)
        self.assertIn("2.000 comparaciones | 4.000 comparaciones | 50.0 % menos |", self.text)
        # Mochila: n·(W+1) = 15 015 celdas contra 2^15 · 15 = 491 520 sumas.
        self.assertIn("15 015 celdas n·(W+1) | 491 520 sumas | DP hace 32.7× menos operaciones |", self.text)
        # n·W: de W = 1000 a 8000 la cota crece 8×; el tiempo, 0.08 / 0.01 = 8×.
        self.assertIn("| 8.00 | n·W | 8.00 |", self.text)
        # Edmonds-Karp: 3 ms / (100 + 200) = 10 000 ns por (V+E); entre k = 2, 5 000.
        self.assertIn("| demo | par 1 | 2 | 3.000 | 10000.0 | 5000.0 |", self.text)


class MarkerTests(unittest.TestCase):
    def test_replaces_only_between_markers(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "doc.md"
            path.write_text("antes\n<!-- t:inicio -->\nviejo\n<!-- t:fin -->\ndespués\n", encoding="utf-8")
            bench.replace_marked(path, "t", "nuevo")
            bench.replace_marked(path, "t", "otra vez")  # idempotente: no acumula
            text = path.read_text(encoding="utf-8")
        self.assertTrue(text.startswith("antes\n<!-- t:inicio -->"))
        self.assertTrue(text.endswith("<!-- t:fin -->\ndespués\n"))
        self.assertIn("otra vez", text)
        self.assertNotIn("viejo", text)
        self.assertNotIn("nuevo", text)

    def test_missing_markers_leave_file_untouched(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "doc.md"
            path.write_text("sin marcadores\n", encoding="utf-8")
            bench.replace_marked(path, "t", "nuevo")
            self.assertEqual(path.read_text(encoding="utf-8"), "sin marcadores\n")


class PairTests(unittest.TestCase):
    def test_pairs_come_from_the_largest_component_and_are_reproducible(self):
        with tempfile.TemporaryDirectory() as tmp:
            data = Path(tmp)
            # Componente grande 1-2-3-4 (con un sentido) y una chica 10-11.
            (data / "calles.csv").write_text("Origen_ID,Destino_ID,Distancia_Metros,Es_Un_Sentido\n"
                                             "1,2,5,True\n3,2,5,True\n3,4,5,False\n10,11,5,False\n",
                                             encoding="utf-8")
            pairs, info = bench.city_pairs(data, 20)
            again, _ = bench.city_pairs(data, 20)
        self.assertEqual(pairs, again)
        self.assertEqual(info, {"nodos_con_calles": 6, "componentes": 2, "mayor_componente": 4})
        for a, b in pairs:
            self.assertNotEqual(a, b)
            self.assertTrue({a, b} <= {1, 2, 3, 4})


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="replace")
    unittest.main(verbosity=2)
