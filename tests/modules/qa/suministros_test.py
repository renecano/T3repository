#!/usr/bin/env python3
"""Pruebas de scripts/data/suministros.py (Data & QA). Las corre ctest (qa.data.suministros_unit).

    python -I tests/modules/qa/suministros_test.py [--urban-os <ruta>]

  * Reglas con tablas escritas a mano: redondeo hacia arriba, códigos repetidos, personas
    no enteras, falta de cita, tope de 1 000 kg y el mínimo de 10 artículos.
  * data/suministros/ versionado == lo que genera el script desde suministros.json.
  * knapsack_01 sobre el catálogo real con la capacidad de cada vehículo de la tabla contra
    una programación dinámica independiente.
"""

import copy
import csv
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "scripts" / "data"))
import suministros  # noqa: E402

URBAN_OS = None
if "--urban-os" in sys.argv:
    _i = sys.argv.index("--urban-os")
    URBAN_OS = str(Path(sys.argv[_i + 1]).resolve())
    del sys.argv[_i : _i + 2]

DATA = REPO / "data" / "suministros"


def item(code, weight=1.0, persons=5):
    return {"codigo": code, "descripcion": f"ITEM {code}", "peso_envio_kg": weight, "personas": persons,
            "cita": f"for {persons} people", "ficha_actualizada": "2020-01-01", "url": f"https://example.org/{code}"}


def config(items):
    real = json.loads(suministros.CONFIG_PATH.read_text(encoding="utf-8"))
    return {**real, "articulos": items, "excluidos": []}


def write_config(tmp, items):
    path = Path(tmp) / "c.json"
    path.write_text(json.dumps(config(items)), encoding="utf-8")
    return path


class RuleTests(unittest.TestCase):
    def test_ceil_rounds_up_and_keeps_integers(self):
        self.assertEqual([suministros.ceil_kg(w) for w in (8.1, 1.58, 0.0002, 5.0, 98.5, 1033)], [9, 2, 1, 5, 99, 1033])

    def test_rejects_bad_tables(self):
        ten = [item(f"C{i:02d}") for i in range(10)]
        bad = {
            "repetido": ten[:9] + [item("C00")],
            "personas no entero": ten[:9] + [item("X", persons=2.5)],
            "personas cero": ten[:9] + [item("X", persons=0)],
            "peso cero": ten[:9] + [item("X", weight=0)],
            "más de 1 000 kg": ten[:9] + [item("X", weight=1000.5)],
            "menos de 10": ten[:9],
        }
        no_quote = copy.deepcopy(ten)
        no_quote[0]["cita"] = " "
        bad["sin cita"] = no_quote
        with tempfile.TemporaryDirectory() as tmp:
            for name, items in bad.items():
                with self.subTest(name), self.assertRaises(suministros.SuministrosError):
                    suministros.load(write_config(tmp, items))
            self.assertEqual(len(suministros.load(write_config(tmp, ten))["articulos"]), 10)

    def test_csv_columns_follow_contract(self):
        with tempfile.TemporaryDirectory() as tmp:
            suministros.build(tmp, config([item(f"C{i:02d}", weight=i + 0.5) for i in range(10)]))
            with (Path(tmp) / "suministros.csv").open(encoding="utf-8") as f:
                rows = list(csv.DictReader(f))
        self.assertEqual(list(rows[0]), ["ID", "Nombre", "Peso_Kg", "Valor"])
        self.assertEqual([r["Peso_Kg"] for r in rows[:3]], ["1", "2", "3"])

    def test_versioned_data_is_up_to_date(self):
        with tempfile.TemporaryDirectory() as tmp:
            suministros.build(tmp, suministros.load())
            for name in suministros.FILES:
                with self.subTest(name):
                    self.assertEqual((DATA / name).read_bytes(), (Path(tmp) / name).read_bytes(),
                                     "corre python -I scripts/data/suministros.py")


def knapsack(weights, values, capacity):
    best = [0] * (capacity + 1)
    for w, v in zip(weights, values):
        for c in range(capacity, w - 1, -1):
            best[c] = max(best[c], best[c - w] + v)
    return best[capacity]


class EngineTests(unittest.TestCase):
    @unittest.skipUnless(URBAN_OS, "requiere --urban-os")
    def test_knapsack_on_real_catalogue_matches_independent_dp(self):
        with (DATA / "suministros.csv").open(encoding="utf-8") as f:
            rows = list(csv.DictReader(f))
        weights, values = [int(r["Peso_Kg"]) for r in rows], [int(r["Valor"]) for r in rows]
        for vehicle in suministros.load()["vehiculos"]:
            capacity = vehicle["capacidad_kg"]
            with self.subTest(vehicle["codigo"]), tempfile.TemporaryDirectory() as out:
                done = subprocess.run([URBAN_OS, "run", "knapsack_01", "--input", str(DATA), "--param",
                                       f"capacity={capacity}", "--repeat", "1", "--out", out], capture_output=True)
                self.assertEqual(done.returncode, 0, done.stderr.decode("utf-8", "replace"))
                solution = json.loads(sorted(Path(out).glob("*.json"))[-1].read_text(encoding="utf-8"))["solution"]
                self.assertEqual(solution["max_value"], knapsack(weights, values, capacity))
                self.assertLessEqual(solution["used_weight_kg"], capacity)


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="replace")
    unittest.main(verbosity=2)
