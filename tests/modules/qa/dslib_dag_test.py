#!/usr/bin/env python3
"""Pruebas de scripts/data/dslib_dag.py (Data & QA). Las corre ctest (qa.data.dslib_dag_unit).

    python -I tests/modules/qa/dslib_dag_test.py [--urban-os <ruta>]

  * Excel sintéticos escritos por la prueba (DSLIB no tiene licencia: no se versiona ni un
    extracto): filas de resumen por WBS, las cuatro relaciones, desfases en w/d/h, INICIO/FIN,
    relaciones repetidas y los errores (desfase negativo, relación desconocida, ciclo...).
  * Con --urban-os: el camino crítico del motor (`mode=critical`) es igual al calculado a mano.
  * Si DSLIB está descargado (data/raw/dslib): los dos proyectos reales dan las cifras
    documentadas y el motor coincide. Si no, esas pruebas se omiten y lo dicen.
"""

import json
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
from xml.sax.saxutils import escape

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "scripts" / "data"))
import dslib_dag  # noqa: E402

URBAN_OS = None
if "--urban-os" in sys.argv:
    _i = sys.argv.index("--urban-os")
    URBAN_OS = str(Path(sys.argv[_i + 1]).resolve())
    del sys.argv[_i : _i + 2]

RAW = REPO / "data" / "raw" / "dslib"
CONFIG = dslib_dag.load_config()
HAS_DSLIB = all(list((RAW / CONFIG["release"]["etiqueta"]).glob(f"{c} *.xlsx")) for c in CONFIG["proyectos"])
HEADER = ["ID", "Name", "WBS", "Predecessors", "Successors", "Baseline Start", "Baseline End", "Duration"]
COLUMNS = "ABCDEFGH"


def make_xlsx(path, tasks):
    """Excel mínimo con la hoja Baseline Schedule de DSLIB. tasks: (ID, Nombre, WBS, Predecesoras, Duración)."""
    rows = [["General", "", "", "Relations"], HEADER]
    rows += [[i, n, w, p, "", "", "", d] for i, n, w, p, d in tasks]
    xml_rows = []
    for r, values in enumerate(rows, start=1):
        cells = "".join(f'<c r="{COLUMNS[c]}{r}" t="inlineStr"><is><t>{escape(str(v))}</t></is></c>'
                        for c, v in enumerate(values) if v != "")
        xml_rows.append(f'<row r="{r}">{cells}</row>')
    main = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
    rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("xl/workbook.xml", f'<workbook xmlns="{main}" xmlns:r="{rel}"><sheets>'
                   '<sheet name="Baseline Schedule" sheetId="1" r:id="rId1"/></sheets></workbook>')
        z.writestr("xl/_rels/workbook.xml.rels",
                   '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                   '<Relationship Id="rId1" Target="worksheets/sheet1.xml" Type="x"/></Relationships>')
        z.writestr("xl/worksheets/sheet1.xml", f'<worksheet xmlns="{main}"><sheetData>{"".join(xml_rows)}'
                   "</sheetData></worksheet>")
    return path


# Proyecto de prueba. 1 y 2 son resumen (tienen hijas en la WBS) aunque traigan duración.
#   3: 2d                      -> empieza en 0, termina en 2
#   4: 1w 2d = 7d, FS de 3     -> 2 .. 9
#   5: 5d 4h = 5.5d, SS+1d de 4 -> 3 .. 8.5
#   6: 4h = 0.5d, FF+2d de 5    -> termina >= 10.5 -> 10 .. 10.5
#   7: 3d, SF de 3 (fin(7) >= inicio(3) = 0) y FS de 6 dos veces (FS y FS+1d: queda el mayor)
#                              -> 11.5 .. 14.5  => camino crítico 14.5
TASKS = [
    ("0", "Proyecto", "1", "", "20d"),
    ("1", "Fase A", "1.1", "", "9d"),
    ("3", "Excavación", "1.1.1", "", "2d"),
    ("4", "Cimentación", "1.1.2", "3FS", "1w 2d"),
    ("5", "Drenaje", "1.1.3", "4SS+1d", "5d 4h"),
    ("2", "Fase B", "1.2", "", ""),
    ("6", "Inspección", "1.2.1", "5FF+2d", "4h"),
    ("7", "Pavimento", "1.2.2", "3SF;6FS;6FS+1d", "3d"),
]


def build(tasks, tmp, validate=False):
    xlsx = make_xlsx(Path(tmp) / "p.xlsx", tasks)
    spec = {"descripcion": "prueba", "out": str(Path(tmp) / "out")}
    config = {**CONFIG, "proyectos": {"P": spec}}
    return dslib_dag.build_project("P", config, out_dir=Path(tmp) / "out", validate=validate, urban_os=URBAN_OS,
                                   command="prueba", xlsx=xlsx)


def engine_critical(directory):
    with tempfile.TemporaryDirectory() as out:
        done = subprocess.run([URBAN_OS, "run", "dag_shortest_path", "--input", str(directory), "--param", "source=0",
                               "--param", "target=1", "--param", "mode=critical", "--repeat", "1", "--out", out],
                              capture_output=True)
        assert done.returncode == 0, done.stderr.decode("utf-8", "replace")
        document = json.loads(sorted(Path(out).glob("*.json"))[-1].read_text(encoding="utf-8"))
    return document["solution"]["destinations"][0]["cost"]


class SyntheticTests(unittest.TestCase):
    def test_edges_follow_the_contract(self):
        with tempfile.TemporaryDirectory() as tmp:
            edges, stats, length = build(TASKS, tmp)
        self.assertEqual(edges, {
            (6, 7): 2.0, (8, 9): 7.0, (10, 11): 5.5, (12, 13): 0.5, (14, 15): 3.0,   # duraciones
            (7, 8): 0.0,                      # FS 3 -> 4
            (8, 10): 1.0,                     # SS+1d 4 -> 5
            (11, 13): 2.0,                    # FF+2d 5 -> 6
            (6, 15): 0.0,                     # SF 3 -> 7
            (13, 14): 1.0,                    # FS y FS+1d 6 -> 7: queda el mayor
            (0, 6): 0.0, (0, 12): 0.0,        # INICIO -> inicios sin entrada (3 y 6)
            (9, 1): 0.0, (15, 1): 0.0,        # fines sin salida (4 y 7) -> FIN
        })
        self.assertEqual(length, 14.5)
        self.assertEqual(stats["tareas"], 5)
        self.assertEqual(stats["filas de resumen (excluidas)"], 3)
        self.assertEqual(stats["relaciones repetidas entre los mismos eventos (se conserva el mayor peso)"], 1)
        self.assertEqual((stats["relaciones FS"], stats["relaciones SS"], stats["relaciones FF"],
                          stats["relaciones SF"]), (3, 1, 1, 1))

    def test_errors(self):
        cases = {
            "desfase negativo": [("1", "a", "1", "", "1d"), ("2", "b", "2", "1FS-2d", "1d")],
            "relación desconocida": [("1", "a", "1", "", "1d"), ("2", "b", "2", "1XX", "1d")],
            "unidad desconocida": [("1", "a", "1", "", "3 meses")],
            "predecesora inexistente": [("1", "a", "1", "9FS", "1d")],
            "predecesora de resumen": [("1", "R", "1", "", ""), ("2", "a", "1.1", "", "1d"), ("3", "b", "2", "1FS", "1d")],
            "tarea sin duración": [("1", "a", "1", "", "")],
            "ciclo": [("1", "a", "1", "2FS", "1d"), ("2", "b", "2", "1FS", "1d")],
        }
        for name, tasks in cases.items():
            with self.subTest(name), tempfile.TemporaryDirectory() as tmp:
                with self.assertRaises(dslib_dag.DslibError):
                    build(tasks, tmp)

    @unittest.skipUnless(URBAN_OS, "requiere --urban-os")
    def test_engine_critical_path_matches_hand_value(self):
        with tempfile.TemporaryDirectory() as tmp:
            build(TASKS, tmp, validate=True)
            self.assertEqual(engine_critical(Path(tmp) / "out"), 14.5)


@unittest.skipUnless(HAS_DSLIB, "DSLIB no descargado (python -I scripts/data/dslib_dag.py download)")
class RealProjectTests(unittest.TestCase):
    EXPECTED = {"C2025-27": (127, 52, 77.0, {"FS": 109, "SS": 2}),
                "C2019-22": (1419, 214, 443.0, {"FS": 1369, "SS": 123, "FF": 37, "SF": 4})}

    def test_projects(self):
        for code, (tasks, summary, critical, kinds) in self.EXPECTED.items():
            with self.subTest(code), tempfile.TemporaryDirectory() as tmp:
                _, stats, length = dslib_dag.build_project(code, CONFIG, out_dir=tmp, validate=URBAN_OS is not None,
                                                           urban_os=URBAN_OS, command="prueba")
                self.assertEqual((stats["tareas"], stats["filas de resumen (excluidas)"], length),
                                 (tasks, summary, critical))
                self.assertEqual({k: stats.get(f"relaciones {k}", 0) for k in kinds}, kinds)
                if URBAN_OS:
                    self.assertEqual(engine_critical(tmp), critical)


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="replace")
    unittest.main(verbosity=2)
