#!/usr/bin/env python3
"""Pruebas de scripts/data/tsp_matrix.py (Data & QA). Las corre ctest (qa.data.tsp_matrix_unit).

    python -I tests/modules/qa/tsp_matrix_test.py [--urban-os <ruta>]

  Las distancias las calcula el motor (`urban_os run dijkstra`), así que todo lo que arma
  una matriz requiere --urban-os (ctest siempre lo pasa):
  * Red sintética escrita a mano: sentidos, componente fuertemente conexa, ajuste al nodo y
    valores exactos de la matriz (asimétrica).
  * Datos versionados (data/tsp/hospitales_publicos_toluca): se regeneran idénticos, con
    una corrida del motor por par (182) y sin un Dijkstra propio en el script.
  * El recorrido de `tsp_branch_and_bound` igual al óptimo exacto de Held–Karp (14 puntos)
    y de la fuerza bruta (recorte de 10 puntos).
"""

import csv
import itertools
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "scripts" / "data"))
import tsp_matrix  # noqa: E402

# Se lee antes de definir las clases: skipUnless se evalúa al definirlas.
URBAN_OS = None
if "--urban-os" in sys.argv:
    _i = sys.argv.index("--urban-os")
    URBAN_OS = str(Path(sys.argv[_i + 1]).resolve())
    del sys.argv[_i : _i + 2]
REAL = REPO / "data" / "tsp" / "hospitales_publicos_toluca"


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


def read_matrix(path):
    with Path(path).open(encoding="utf-8") as f:
        rows = list(csv.reader(f))
    labels = rows[0][1:]
    return labels, [[float(x) for x in r[1:]] for r in rows[1:]]


def tour_cost(m, order):
    return sum(m[a][b] for a, b in zip(order, order[1:] + order[:1]))


def held_karp(m):
    """Óptimo exacto del TSP dirigido con origen 0 (programación dinámica sobre subconjuntos)."""
    n = len(m)
    best = {(1 << j, j): m[0][j] for j in range(1, n)}
    for size in range(2, n):
        for subset in itertools.combinations(range(1, n), size):
            mask = sum(1 << j for j in subset)
            for j in subset:
                prev = mask & ~(1 << j)
                best[(mask, j)] = min(best[(prev, k)] + m[k][j] for k in subset if k != j)
    full = (1 << n) - 2
    return min(best[(full, j)] + m[j][0] for j in range(1, n))


def run_tsp(matrix_dir):
    with tempfile.TemporaryDirectory() as out:
        done = subprocess.run([URBAN_OS, "run", "tsp_branch_and_bound", "--input", str(matrix_dir), "--repeat", "1",
                               "--out", out], capture_output=True)
        assert done.returncode == 0, done.stderr.decode("utf-8", "replace")
        return json.loads(sorted(Path(out).glob("*.json"))[-1].read_text(encoding="utf-8"))["solution"]


@unittest.skipUnless(URBAN_OS, "requiere --urban-os: las distancias las calcula el motor")
class SyntheticNetworkTests(unittest.TestCase):
    """Red de 6 nodos en línea (lat 19.0, lon -99.000 ... -99.005, ~105 m entre vecinos).

    1-2-3 doble sentido; 3->4->5->1 un sentido (vuelta larga); 6 solo recibe desde 5
    (sin salida, fuera de la componente fuertemente conexa).
    """

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        net, st = self.tmp / "red", self.tmp / "estaciones"
        write(net / "nodos.csv", "ID,Latitud,Longitud,Nombre\n" + "".join(
            f"{i},19.0,{-99.0 - 0.001 * (i - 1):.3f},n{i}\n" for i in range(1, 7)))
        write(net / "calles.csv", "Origen_ID,Destino_ID,Distancia_Metros,Es_Un_Sentido\n"
              "1,2,100,False\n2,3,100,False\n3,4,100,True\n4,5,100,True\n5,1,500,True\n5,6,100,True\n")
        stations = [("10", "base", "bomberos", "931412", -99.0), ("11", "a", "hospital", "622112", -99.001),
                    ("12", "b", "hospital", "622312", -99.003), ("13", "c", "hospital", "622312", -99.0049),
                    ("14", "fuera", "hospital", "622312", -99.0051), ("15", "privado", "hospital", "622111", -99.002)]
        write(st / "estaciones.csv", "ID,Nombre,Tipo,Latitud,Longitud\n" + "".join(
            f"{i},{n},{t},19.0,{lon}\n" for i, n, t, _, lon in stations))
        write(st / "estaciones_fuente.csv", "ID,Tipo,CODIGO_ACT,NOMBRE_ACT,CVE_MUN,MUNICIPIO\n" + "".join(
            f"{i},{t},{c},x,106,Toluca\n" for i, _, t, c, _ in stations))
        self.config = self.tmp / "puntos.json"
        self.config.write_text(json.dumps({"conjuntos": {"prueba": {
            "estaciones": str(st), "red": str(net), "bbox": [18.9, -99.00505, 19.1, -98.9], "origen": "10",
            "clases": ["622112", "622312"], "out": str(self.tmp / "out"), "descripcion": "prueba"}}}),
            encoding="utf-8")

    def build(self):
        old = tsp_matrix.MIN_POINTS
        tsp_matrix.MIN_POINTS = 2  # la red sintética es pequeña; el rango 10–15 se prueba aparte
        try:
            return tsp_matrix.build("prueba", validate=False, urban_os=URBAN_OS, config_path=self.config)
        finally:
            tsp_matrix.MIN_POINTS = old

    def test_matrix_respects_one_way_streets(self):
        labels, matrix, snapped, stats = self.build()
        self.assertEqual(labels, ["10", "11", "12", "13"])  # 14 fuera del rectángulo, 15 es privado
        self.assertEqual([s[3] for s in snapped], [1, 2, 4, 5])  # 13 está junto a 6, pero 6 no tiene salida
        # 1->4: 1-2-3-4 = 300; 4->1: 4-5-1 = 600 (no puede volver por 3->4, es de un sentido).
        self.assertEqual(matrix, [[0, 100, 300, 400], [100, 0, 200, 300], [600, 700, 0, 100], [500, 600, 800, 0]])
        self.assertEqual(stats["pares con ida distinta de la vuelta"], "5 de 6")  # solo 10<->11 es simétrico
        self.assertEqual(stats["nodos en la componente fuertemente conexa más grande"], 5)

    def test_csv_and_range(self):
        self.build()
        labels, matrix = read_matrix(self.tmp / "out" / "matriz_tsp.csv")
        self.assertEqual(matrix[2][0], 600.0)
        with self.assertRaises(tsp_matrix.TspDataError):
            tsp_matrix.build("prueba", validate=False, urban_os=URBAN_OS, config_path=self.config)  # 4 < 10


class RealDataTests(unittest.TestCase):
    def test_script_has_no_dijkstra_of_its_own(self):
        source = (REPO / "scripts" / "data" / "tsp_matrix.py").read_text(encoding="utf-8")
        self.assertNotIn("heapq", source)
        self.assertFalse(hasattr(tsp_matrix, "dijkstra"))

    @unittest.skipUnless(URBAN_OS, "requiere --urban-os: las distancias las calcula el motor")
    def test_versioned_matrix_is_reproducible_with_the_engine(self):
        with tempfile.TemporaryDirectory() as tmp:
            _, _, _, stats = tsp_matrix.build(out_dir=tmp, validate=False, urban_os=URBAN_OS)
            self.assertEqual(stats["corridas de `urban_os run dijkstra`"], 14 * 13)
            for name in ("matriz_tsp.csv", "puntos.csv"):
                self.assertEqual((Path(tmp) / name).read_bytes(), (REAL / name).read_bytes(), name)

    @unittest.skipUnless(URBAN_OS, "requiere --urban-os")
    def test_branch_and_bound_is_optimal_on_real_asymmetric_matrix(self):
        labels, m = read_matrix(REAL / "matriz_tsp.csv")
        self.assertTrue(any(m[i][j] != m[j][i] for i in range(len(m)) for j in range(i)))
        solution = run_tsp(REAL)
        order = [labels.index(x) for x in solution["tour"][:-1]]
        self.assertAlmostEqual(tour_cost(m, order), solution["cost"], places=6)
        self.assertAlmostEqual(solution["cost"], held_karp(m), places=6)

    @unittest.skipUnless(URBAN_OS, "requiere --urban-os")
    def test_branch_and_bound_matches_brute_force_on_ten_points(self):
        with (REAL / "matriz_tsp.csv").open(encoding="utf-8") as f:
            rows = list(csv.reader(f))
        with tempfile.TemporaryDirectory() as tmp:
            with (Path(tmp) / "matriz_tsp.csv").open("w", encoding="utf-8", newline="") as f:
                csv.writer(f, lineterminator="\n").writerows(r[:11] for r in rows[:11])
            labels, m = read_matrix(Path(tmp) / "matriz_tsp.csv")
            solution = run_tsp(tmp)
        brute = min(tour_cost(m, [0, *p]) for p in itertools.permutations(range(1, 10)))
        self.assertAlmostEqual(solution["cost"], brute, places=6)


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="replace")
    unittest.main(verbosity=2)
