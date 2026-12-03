#!/usr/bin/env python3
"""Pruebas de scripts/data/colonias.py (Data & QA). Las corre ctest (qa.data.colonias_unit).

    python -I tests/modules/qa/colonias_test.py [--urban-os <ruta>]

  * Casos escritos a mano (zip sintético con las columnas del DENUE): normalización,
    fusión de acentos solo dentro del municipio, desempate, relleno excluido, clave
    `Colonia (Municipio)`, orden por bytes UTF-8 y selección por mediana de coordenadas.
  * Extracto real del DENUE (fixtures/denue_extracto): extremo a extremo con `urban_os validate`.
"""

import csv
import io
import json
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "scripts" / "data"))
import colonias  # noqa: E402

URBAN_OS = None
if "--urban-os" in sys.argv:
    _i = sys.argv.index("--urban-os")
    URBAN_OS = str(Path(sys.argv[_i + 1]).resolve())
    del sys.argv[_i : _i + 2]

FIXTURE = Path(__file__).resolve().parent / "fixtures" / "denue_extracto" / "denue_extracto_csv.zip"
HEADER = list(colonias.REQUIRED)
INSIDE = ("19.29", "-99.65")  # dentro del rectángulo toluca_metepec_demo
OUTSIDE = ("19.40", "-99.65")


def synthetic_zip(path, rows, header=HEADER):
    buf = io.StringIO()
    writer = csv.writer(buf, lineterminator="\n")
    writer.writerow(header)
    writer.writerows(rows)
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("conjunto_de_datos/x.csv", buf.getvalue().encode("latin-1"))
    return path


def row(name, mun="106", where=INSIDE, ent="15", kind="COLONIA"):
    values = {"CVE_ENT": ent, "CVE_MUN": mun, "NOMB_ASENT": name, "TIPO_ASENT": kind, "LATITUD": where[0],
              "LONGITUD": where[1]}
    return [values[c] for c in HEADER]


def read_csv(path):
    with Path(path).open(encoding="utf-8") as f:
        return list(csv.DictReader(f))


class RuleTests(unittest.TestCase):
    ROWS = [
        row("  centro "), row("CENTRO"), row("Centro", mun="054"),                        # espacios, mayúsculas
        row("SAN JERONIMO", mun="054"), row("SAN JERONIMO", mun="054"), row("SAN JERONIMO", mun="054"),
        row("SAN JERÓNIMO", mun="054"), row("SAN JERÓNIMO", mun="106"),                   # acentos
        row("LOS ANGELES"), row("LOS ÁNGELES"),                                            # empate
        row("ZETA"), row("ÁLAMO"), row("NIÑOS"), row("NIÑO PERDIDO"),                      # orden
        row("NINGUNO"), row("NINGUNO", mun="054"), row("2", kind="SECCION"),               # relleno
        row("CENTRO", mun="013"), row("CENTRO", ent="09"),                                 # otro municipio / estado
        row("LEJOS", where=OUTSIDE), row("LEJOS"), row("LEJOS", where=OUTSIDE),            # mediana fuera
    ]

    def build(self, rows=None):
        tmp = Path(tempfile.mkdtemp())
        zip_path = synthetic_zip(tmp / "d.zip", rows or self.ROWS)
        config = json.loads(colonias.CONFIG_PATH.read_text(encoding="utf-8"))
        config["conjuntos"] = {"todo": {"out": "x", "descripcion": "prueba"},
                               "demo": {"area": "toluca_metepec_demo", "out": "y", "descripcion": "prueba"}}
        (tmp / "c.json").write_text(json.dumps(config), encoding="utf-8")
        results, stats, merged = colonias.build([zip_path], out_root=tmp / "out", validate=False,
                                                config_path=tmp / "c.json")
        return tmp / "out", results, stats, merged

    def test_keys_frequencies_and_order(self):
        _, results, _, _ = self.build()
        self.assertEqual(results["todo"], [
            ("CENTRO (Metepec)", 1), ("CENTRO (Toluca)", 2), ("LEJOS (Toluca)", 3), ("LOS ÁNGELES (Toluca)", 2),
            ("NIÑO PERDIDO (Toluca)", 1), ("NIÑOS (Toluca)", 1), ("SAN JERONIMO (Metepec)", 4),
            ("SAN JERÓNIMO (Toluca)", 1), ("ZETA (Toluca)", 1), ("ÁLAMO (Toluca)", 1)])

    def test_placeholders_and_merges_are_counted(self):
        _, _, stats, merged = self.build()
        self.assertEqual(stats["establecimientos con nombre de relleno 'NINGUNO' en Toluca (excluidos)"], 1)
        self.assertEqual(stats["establecimientos con nombre de relleno 'NINGUNO' en Metepec (excluidos)"], 1)
        self.assertEqual(stats["establecimientos con nombre de relleno '2' en Toluca (excluidos)"], 1)
        self.assertEqual(merged, [("Metepec", [("SAN JERONIMO", 3), ("SAN JERÓNIMO", 1)]),
                                  ("Toluca", [("LOS ÁNGELES", 1), ("LOS ANGELES", 1)])])

    def test_demo_uses_median_coordinates(self):
        out, results, _, _ = self.build()
        demo = dict(results["demo"])
        self.assertNotIn("LEJOS (Toluca)", demo)  # 2 de 3 establecimientos fuera
        self.assertEqual(len(demo), len(results["todo"]) - 1)
        trace = {r["Colonia"]: r for r in read_csv(out / "todo" / "colonias_fuente.csv")}
        self.assertEqual(trace["SAN JERONIMO (Metepec)"]["Variantes_DENUE"], "SAN JERONIMO | SAN JERÓNIMO")
        self.assertEqual(trace["LEJOS (Toluca)"]["Latitud_Mediana"], "19.4000000")

    def test_missing_columns_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            zip_path = synthetic_zip(Path(tmp) / "d.zip", [["15"]], header=["CVE_ENT"])
            with self.assertRaises(colonias.ColoniasError):
                colonias.build([zip_path], out_root=tmp, validate=False)


class FixtureTests(unittest.TestCase):
    def test_real_extract_end_to_end(self):
        with tempfile.TemporaryDirectory() as tmp:
            results, stats, _ = colonias.build([FIXTURE], sets=["toluca_metepec"], out_root=tmp,
                                               validate=URBAN_OS is not None, urban_os=URBAN_OS)
            rows = read_csv(Path(tmp) / "toluca_metepec" / "colonias.csv")
            source = (Path(tmp) / "toluca_metepec" / "SOURCE.md").read_text(encoding="utf-8")
        inside = stats["establecimientos en Toluca"] + stats["establecimientos en Metepec"]
        self.assertEqual(inside, 19)  # 21 filas del extracto; 2 son de otros municipios
        self.assertEqual(sum(int(r["Frecuencia"]) for r in rows), inside)
        keys = [r["Colonia"] for r in rows]
        self.assertEqual(keys, sorted(set(keys), key=lambda k: k.encode("utf-8")))
        self.assertTrue(all(k.endswith((" (Toluca)", " (Metepec)")) for k in keys))
        self.assertIn("proxy de", source)


def optimal_bst_cost(w):
    """Costo esperado mínimo (raíz a profundidad 1), DP O(n³) sin la mejora de Knuth."""
    n, total = len(w), sum(w)
    prefix = [0.0]
    for x in w:
        prefix.append(prefix[-1] + x)
    cost = [[0.0] * (n + 1) for _ in range(n + 1)]  # cost[i][j]: claves i..j-1
    for length in range(1, n + 1):
        for i in range(n - length + 1):
            j = i + length
            cost[i][j] = prefix[j] - prefix[i] + min(cost[i][r] + cost[r + 1][j] for r in range(i, j))
    return cost[0][n] / total


def balanced_cost(w, i, j, depth):
    if i >= j:
        return 0.0
    r = i + (j - i) // 2
    return w[r] * depth + balanced_cost(w, i, r, depth + 1) + balanced_cost(w, r + 1, j, depth + 1)


class EngineTests(unittest.TestCase):
    @unittest.skipUnless(URBAN_OS, "requiere --urban-os")
    def test_optimal_bst_on_real_demo_matches_independent_dp(self):
        import json as _json
        import subprocess
        demo = REPO / "data" / "colonias" / "demo"
        w = [float(r["Frecuencia"]) for r in read_csv(demo / "colonias.csv")]
        with tempfile.TemporaryDirectory() as out:
            done = subprocess.run([URBAN_OS, "run", "optimal_bst", "--input", str(demo), "--repeat", "1", "--out", out],
                                  capture_output=True)
            self.assertEqual(done.returncode, 0, done.stderr.decode("utf-8", "replace"))
            metrics = _json.loads(sorted(Path(out).glob("*.json"))[-1].read_text(encoding="utf-8"))["metrics"]
        self.assertAlmostEqual(metrics["optimal_cost"], optimal_bst_cost(w), places=9)
        self.assertAlmostEqual(metrics["balanced_cost"], balanced_cost(w, 0, len(w), 1) / sum(w), places=9)


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="replace")
    unittest.main(verbosity=2)
