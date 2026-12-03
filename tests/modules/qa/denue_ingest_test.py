#!/usr/bin/env python3
"""Pruebas de scripts/data/denue_ingest.py (Data & QA). Las corre ctest (qa.data.denue_ingest_unit).

    python -I tests/modules/qa/denue_ingest_test.py [--urban-os <ruta>]

  * Extracto real del DENUE (fixtures/denue_extracto, 21 filas): cada regla de selección,
    conversión a UTF-8, salida determinista y `urban_os validate`.
  * Casos escritos a mano (zip sintético en una carpeta temporal): coordenadas inválidas,
    ID repetido, columnas faltantes y caracteres C1.
"""

import csv
import io
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "scripts" / "data"))
import denue_ingest  # noqa: E402

FIXTURE = Path(__file__).resolve().parent / "fixtures" / "denue_extracto" / "denue_extracto_csv.zip"
URBAN_OS = None
HEADER = list(denue_ingest.REQUIRED)


def synthetic_zip(path, rows, header=HEADER, encoding="latin-1"):
    buf = io.StringIO()
    writer = csv.writer(buf, lineterminator="\n")
    writer.writerow(header)
    writer.writerows(rows)
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("conjunto_de_datos/x.csv", buf.getvalue().encode(encoding))
    return path


def row(id_, code, name="X", mun="106", lat="19.29", lon="-99.65"):
    values = {"ID": id_, "NOM_ESTAB": name, "CODIGO_ACT": code, "NOMBRE_ACT": "n", "CVE_ENT": "15",
              "CVE_MUN": mun, "MUNICIPIO": "m", "LATITUD": lat, "LONGITUD": lon}
    return [values[c] for c in HEADER]


def read_csv(path):
    with Path(path).open(encoding="utf-8") as f:
        return list(csv.DictReader(f))


class FixtureTests(unittest.TestCase):
    def build(self, out):
        return denue_ingest.build([FIXTURE], out, validate=URBAN_OS is not None, urban_os=URBAN_OS,
                                  command="prueba")

    def test_selection_rules(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.build(tmp)
            got = {r["ID"]: r["Tipo"] for r in read_csv(Path(tmp) / "estaciones.csv")}
        self.assertEqual(got, {
            "8683866": "bomberos", "2498804": "bomberos", "2519325": "bomberos", "11143186": "bomberos",
            "9795402": "bomberos", "2440396": "hospital", "8747774": "hospital", "8761427": "hospital",
            "2435888": "hospital", "6871870": "ambulancia"})

    def test_counts_and_source(self):
        with tempfile.TemporaryDirectory() as tmp:
            _, stats = self.build(tmp)
            source = (Path(tmp) / "SOURCE.md").read_text(encoding="utf-8")
            trace = read_csv(Path(tmp) / "estaciones_fuente.csv")
        self.assertEqual(stats["filas leídas"], 21)
        self.assertEqual(stats["bomberos: clase 931412 sin bomber en el nombre (descartado)"], 3)
        self.assertIn("Fuente: INEGI, Directorio Estadístico Nacional de Unidades Económicas (DENUE) 11_2026",
                      source)
        self.assertIn("transformación del equipo T3", source)
        self.assertEqual({(t["ID"], t["CODIGO_ACT"], t["MUNICIPIO"]) for t in trace if t["Tipo"] == "ambulancia"},
                         {("6871870", "621910", "Metepec")})

    def test_utf8_and_deterministic(self):
        with tempfile.TemporaryDirectory() as tmp:
            a, b = Path(tmp) / "a", Path(tmp) / "b"
            self.build(a)
            self.build(b)
            data = (a / "estaciones.csv").read_bytes()
            self.assertEqual(data, (b / "estaciones.csv").read_bytes())
        self.assertIn("HOSPITAL PARA EL NIÑO", data.decode("utf-8"))


class RuleTests(unittest.TestCase):
    def run_rows(self, rows, **kwargs):
        with tempfile.TemporaryDirectory() as tmp:
            zip_path = synthetic_zip(Path(tmp) / "d.zip", rows, **kwargs)
            _, by_class, places = denue_ingest.load_config()
            return denue_ingest.select_stations([zip_path], by_class, places)

    def test_invalid_coordinates_and_repeated_id_are_dropped(self):
        stations, _, stats, _ = self.run_rows([
            row("1", "622111"), row("2", "622111", lat=""), row("3", "622111", lon="-200"),
            row("1", "622112")])
        self.assertEqual([s[0] for s in stations], ["1"])
        self.assertEqual(stats["hospital: coordenadas inválidas (descartado)"], 2)
        self.assertEqual(stats["ID vacío o repetido (descartado)"], 1)

    def test_bomberos_need_class_and_name(self):
        stations, _, _, _ = self.run_rows([
            row("1", "931412", "Heroico Cuerpo de Bomberos"), row("2", "931412", "POLICIA"),
            row("3", "463213", "EL BOMBERITO")])
        self.assertEqual([(s[0], s[2]) for s in stations], [("1", "bomberos")])

    def test_other_municipality_is_ignored(self):
        stations, _, _, _ = self.run_rows([row("1", "622111", mun="013"), row("2", "622111", mun="054")])
        self.assertEqual([s[0] for s in stations], ["2"])

    def test_missing_columns_is_an_error(self):
        with self.assertRaises(denue_ingest.DenueError):
            self.run_rows([["1"]], header=["ID"])

    def test_c1_characters_are_reported(self):
        _, _, stats, _ = self.run_rows([row("1", "622111", "CL\u0093NICA")])
        self.assertEqual(stats["nombres con caracteres C1 (revisar codificación)"], 1)


if __name__ == "__main__":
    args = sys.argv[1:]
    if "--urban-os" in args:
        i = args.index("--urban-os")
        URBAN_OS = args[i + 1]
        del args[i : i + 2]
    sys.stdout.reconfigure(errors="replace")
    unittest.main(argv=[sys.argv[0], *args], verbosity=2)
