#!/usr/bin/env python3
"""Pruebas de estrés y benchmarks de Data & QA (Alberto Guillen).

Dos campañas que nunca se mezclan (ni en el CSV ni en las gráficas):

  * Sintética (por defecto): escalamiento de 10³ a 10⁶ con datos de
    scripts/data/generate_synthetic.py (semilla fija), `--repeat 5 --warmup 1`.
  * Real (`--real`): los datasets oficiales del repositorio (OSM, DENUE, DSLIB,
    catálogo IFRC/ICRC), `--repeat 10 --warmup 2` y tope de memoria de 4 GB.
    Si falta la red de estrés de OSM o DSLIB, los descarga con sus scripts.

    .venv/bin/pip install -r requirements-qa.txt          # matplotlib (solo para las gráficas)
    .venv/bin/python scripts/bench.py                     # sintética: compila Release, genera, mide y grafica
    .venv/bin/python scripts/bench.py --only tsp_branch_and_bound,knapsack_01 --max-n 10000
    .venv/bin/python scripts/bench.py --real              # real: mide, grafica y escribe las tablas en docs/

Dijkstra sin heap y el recorrido completo de Dijkstra se miden con urban_qa_bench_dijkstra
(tests/modules/qa/bench_dijkstra.cpp), que llama a la misma run_dijkstra del motor.

Salida (output/ y data/large/ no se versionan):
  output/<campaña>/benchmarks.csv   una fila por (algoritmo, implementación, caso, tamaño)
  output/<campaña>/entorno.json     CPU, RAM, SO, compilador, preset y commit
  output/<campaña>/resumen.md       la misma tabla en Markdown
  output/<campaña>/raw/             JSON y benchmarks.csv del motor
  output/<campaña>/capturas/        salida de terminal de una corrida por algoritmo (--real)
  <plots-dir>/bench_*.png           gráficas con la curva teórica ajustada (docs/img/)
  data/large/bench/                 datasets sintéticos (se reutilizan si ya existen)

Con --real las gráficas son docs/img/real_*.png (una por algoritmo, más capturas) y las
tablas se escriben entre marcadores en docs/stress-tests.md y en la sección 9.3 de
docs/reporte-tecnico.md, generadas desde benchmarks.csv.

memoria_pico_mb es el RSS máximo del proceso completo (lectura de CSV + todas las
repeticiones), medido con wait4; en Windows queda vacío.
"""

import argparse
import csv
import datetime
import json
import math
import os
import platform
import random
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
GENERATOR = REPO / "scripts" / "data" / "generate_synthetic.py"
SEED = 42

GRID_SIZES = [10**3, 3 * 10**3, 10**4, 3 * 10**4, 10**5, 3 * 10**5, 10**6]
NAIVE_GRID_MAX = 10**5  # O(V²): 10^6 tardaría horas
DENSE_SIZES = [250, 500, 1000, 2000, 4000]  # grafo completo: E = V(V-1)/2
KNAPSACK_STEPS = [1000, 2000, 5000, 10000, 20000, 50000]  # n o W; el otro queda en 1000
KNAPSACK_FIXED = 1000
TSP_SIZES = range(10, 16)
VORONOI_SIZES = [10**3, 10**4, 10**5, 10**6]  # estaciones; una consulta por corrida
OBST_SIZES = [125, 250, 500, 1000, 2000]  # O(n³): 2000 tarda ~3 s por corrida
CAMPAIGNS = ("dijkstra", "dijkstra_naive", "dag_shortest_path", "kruskal",
             "max_flow_edmonds_karp", "knapsack_01", "tsp_branch_and_bound", "voronoi_locate", "optimal_bst")

# --- campaña real ------------------------------------------------------------------
REAL_GRAPHS = (("demo", REPO / "data" / "osm" / "toluca_metepec_demo"),
               ("estrés", REPO / "data" / "large" / "toluca_metepec_estres"))
REAL_DAGS = (("demo C2025-27", REPO / "data" / "large" / "dslib" / "C2025-27"),
             ("estrés C2019-22", REPO / "data" / "large" / "dslib" / "C2019-22"))
REAL_STATIONS = REPO / "data" / "denue" / "toluca_metepec"
REAL_COLONIES = (("demo", REPO / "data" / "colonias" / "demo"),
                 ("completo", REPO / "data" / "colonias" / "toluca_metepec"))
REAL_TSP = REPO / "data" / "tsp" / "hospitales_publicos_toluca"
REAL_SUPPLIES = REPO / "data" / "suministros"
REAL_PAIRS = 10  # pares origen-destino al azar (semilla fija) para Dijkstra y Edmonds-Karp
REAL_POINTS = 100  # puntos de emergencia al azar (semilla fija) para voronoi_locate
REAL_TSP_SIZES = range(10, 15)  # recortes de la matriz real de 14 puntos
REAL_MAX_MEMORY_MB = 4096  # cabe en una laptop de 8 GB

FIELDS = ["modulo", "algoritmo", "implementacion", "caso", "n", "m", "repeticiones",
          "tiempo_ms_mediana", "tiempo_ms_desv", "tiempo_ms_min", "tiempo_ms_max",
          "memoria_pico_mb", "memoria_estimada_mb", "metricas", "dataset", "sintetico"]


def exe(bin_dir, name):
    return str(bin_dir / (name + (".exe" if os.name == "nt" else "")))


def run_measured(cmd):
    """Corre cmd y devuelve (código, salida, RSS pico en bytes o None)."""
    with tempfile.TemporaryFile() as out:
        proc = subprocess.Popen(cmd, stdout=out, stderr=subprocess.STDOUT, cwd=REPO)
        if hasattr(os, "wait4"):
            _, status, usage = os.wait4(proc.pid, 0)
            proc.returncode = os.waitstatus_to_exitcode(status)
            peak = usage.ru_maxrss * (1 if sys.platform == "darwin" else 1024)  # macOS: bytes; Linux: KiB
        else:
            proc.wait()
            peak = None
        out.seek(0)
        return proc.returncode, out.read().decode("utf-8", "replace"), peak


def check(code, text, cmd):
    if code != 0:
        sys.exit(f"falló ({code}): {' '.join(map(str, cmd))}\n{text}")


def stats(samples):
    return {"repeticiones": len(samples),
            "tiempo_ms_mediana": statistics.median(samples),
            "tiempo_ms_desv": statistics.stdev(samples) if len(samples) > 1 else 0.0,
            "tiempo_ms_min": min(samples), "tiempo_ms_max": max(samples)}


def rel(path):
    """Ruta relativa al repositorio si está dentro (los procesos corren con cwd=REPO): así la salida
    del motor, que va a las capturas del reporte, no lleva la carpeta personal de quien mide."""
    path = Path(path)
    try:
        return path.resolve().relative_to(REPO).as_posix()
    except ValueError:
        return str(path)


def mb(value):
    return None if value is None else round(value / 2**20, 2)


class Bench:
    def __init__(self, args):
        self.args = args
        self.bin = args.bin_dir
        self.out = args.out
        self.raw = self.out / "raw"
        self.raw.mkdir(parents=True, exist_ok=True)
        self.rows = []
        self.environment = None
        self.notes = {}  # datos de la campaña real que no caben en una fila (pares, componentes)
        self.captured = set()

    # --- datos ---------------------------------------------------------------
    def dataset(self, name, n, kinds, extra=()):
        out = self.args.data_dir / f"{name}_s{SEED}"
        if not (out / "SYNTHETIC.md").exists():
            cmd = [sys.executable, "-I", str(GENERATOR), "--n", str(n), "--seed", str(SEED),
                   "--kinds", kinds, "--out", str(out), "--urban-os", exe(self.bin, "urban_os"), *extra]
            print(f"  generando {out.name} ...", flush=True)
            check(*run_measured(cmd)[:2], cmd)
        return out

    def grid(self, n):
        return self.dataset(f"grid_n{n}", n, "nodes,streets,capacities,dag")

    # --- corridas --------------------------------------------------------------
    def engine(self, algorithm, data_dir, params=(), case=""):
        before = set(self.raw.glob("*.json"))
        cmd = [exe(self.bin, "urban_os"), "run", algorithm, "--input", rel(data_dir),
               "--repeat", str(self.args.repeat), "--warmup", str(self.args.warmup), "--out", rel(self.raw)]
        if self.args.max_memory_mb:
            cmd += ["--max-memory-mb", str(self.args.max_memory_mb)]
        for key, value in params:
            cmd += ["--param", f"{key}={value}"]
        code, text, peak = run_measured(cmd)
        check(code, text, cmd)
        self.capture(algorithm, cmd, text)
        (path,) = set(self.raw.glob("*.json")) - before
        result = json.loads(path.read_text(encoding="utf-8"))
        self.environment = self.environment or result["environment"]
        row = {"modulo": result["module"], "algoritmo": algorithm, "implementacion": "motor",
               "caso": case, "n": result["input_size"]["n"], "m": result["input_size"]["m"],
               **stats(result["timing"]["samples"]), "memoria_pico_mb": mb(peak),
               "memoria_estimada_mb": mb(result["estimated_bytes"]),
               "metricas": dict(result.get("metrics", {})),
               "dataset": data_dir.name, "sintetico": result["dataset"]["synthetic"]}
        return self.add(row)

    def qa_dijkstra(self, impl, case, source, synthetic=True):
        cmd = [exe(self.bin, "urban_qa_bench_dijkstra"), "--impl", impl, *source,
               "--repeat", str(self.args.repeat), "--warmup", str(self.args.warmup)]
        code, text, peak = run_measured(cmd)
        check(code, text, cmd)
        _, n, m, samples = text.strip().splitlines()[-1].split(",")
        name = Path(source[1]).name if source[0] == "--input" else f"denso_{source[-1]}_n{source[1]}"
        return self.add({"modulo": "routing", "algoritmo": "dijkstra",
                         "implementacion": {"heap": "heap", "naive": "sin_heap", "build": "solo_grafo"}[impl],
                         "caso": case, "n": int(n), "m": int(m),
                         **stats([float(s) for s in samples.split(";")]),
                         "memoria_pico_mb": mb(peak), "memoria_estimada_mb": None,
                         "metricas": {}, "dataset": name, "sintetico": synthetic})

    def capture(self, algorithm, cmd, text):
        """Guarda la salida de terminal de la primera corrida de cada algoritmo (capturas del reporte)."""
        if not self.args.real or algorithm in self.captured:
            return
        self.captured.add(algorithm)
        shown = " ".join([rel(cmd[0]), *cmd[1:]])  # el ejecutable va absoluto: Windows no lo busca en cwd
        folder = self.out / "capturas"
        folder.mkdir(exist_ok=True)
        (folder / f"{algorithm}.txt").write_text(f"$ {shown}\n{text}", encoding="utf-8")

    def add(self, row):
        self.rows.append(row)
        print(f"  {row['algoritmo']:<22} {row['implementacion']:<8} {row['caso']:<26} "
              f"n={row['n']:<9} m={row['m']:<9} mediana={row['tiempo_ms_mediana']:.3f} ms", flush=True)
        return row

    # --- campañas -------------------------------------------------------------
    def sizes(self, values):
        return [v for v in values if v <= self.args.max_n]

    def dijkstra(self):
        for n in self.sizes(GRID_SIZES):
            data = self.grid(n)
            self.engine("dijkstra", data, [("origin", 1), ("destination", n)], "retícula, esquina a esquina")
            self.qa_dijkstra("heap", "retícula, inalcanzable", ["--input", str(data)])

    def dijkstra_naive(self):
        for n in self.sizes(GRID_SIZES):
            if n <= NAIVE_GRID_MAX:
                self.qa_dijkstra("naive", "retícula, inalcanzable", ["--input", str(self.grid(n))])
            self.qa_dijkstra("build", "retícula, inalcanzable", ["--input", str(self.grid(n))])
        # Denso al azar: pocas relajaciones mejoran algo. Adversarial: todas mejoran (Θ(V²) pushes).
        for weights, case in (("random", "denso al azar, inalcanzable"), ("adversarial", "denso adversarial, inalcanzable")):
            for n in self.sizes(DENSE_SIZES):
                for impl in ("heap", "naive", "build"):
                    self.qa_dijkstra(impl, case, ["--dense", str(n), "--seed", str(SEED), "--weights", weights])

    def dag_shortest_path(self):
        for n in self.sizes(GRID_SIZES):
            self.engine("dag_shortest_path", self.grid(n), [("source", 0), ("target", n - 1)], "0 a n-1")

    def kruskal(self):
        for n in self.sizes(GRID_SIZES):
            self.engine("kruskal", self.grid(n), case="retícula")

    def max_flow_edmonds_karp(self):
        for n in self.sizes(GRID_SIZES):
            self.engine("max_flow_edmonds_karp", self.grid(n), [("source", 1), ("sink", n)],
                        "retícula, esquina a esquina")

    def knapsack_01(self):
        fixed = self.dataset(f"supplies_n{KNAPSACK_FIXED}", KNAPSACK_FIXED, "supplies")
        for n in self.sizes(KNAPSACK_STEPS):
            data = self.dataset(f"supplies_n{n}", n, "supplies")
            self.engine("knapsack_01", data, [("capacity", KNAPSACK_FIXED)], f"varía n, W={KNAPSACK_FIXED}")
        for w in self.sizes(KNAPSACK_STEPS):
            self.engine("knapsack_01", fixed, [("capacity", w)], f"varía W, n={KNAPSACK_FIXED}")

    def tsp_branch_and_bound(self):
        for k in TSP_SIZES:
            if k > self.args.tsp_max:
                continue
            data = self.dataset(f"tsp_k{k}", k, "tsp_matrix", ["--tsp-size", str(k)])
            row = self.engine("tsp_branch_and_bound", data, case="puntos al azar en 10 km")
            explored = row["metricas"]["explored_nodes"]
            full_tree = sum(math.perm(k - 1, depth) for depth in range(k))
            row["metricas"].update({
                "rutas_completas": math.factorial(k - 1), "nodos_arbol_completo": full_tree,
                "ahorro_vs_rutas_pct": round(100 * (1 - explored / math.factorial(k - 1)), 4),
                "ahorro_vs_arbol_pct": round(100 * (1 - explored / full_tree), 4)})

    def voronoi_locate(self):
        for k in self.sizes(VORONOI_SIZES):
            data = self.dataset(f"stations_n{k}", k, "stations")
            self.engine("voronoi_locate", data, [("lat", 19.2925), ("lon", -99.6569)], "una consulta")

    def optimal_bst(self):
        for n in self.sizes(OBST_SIZES):
            self.engine("optimal_bst", self.dataset(f"colonies_n{n}", n, "colonies"), case="frecuencias al azar")

    # --- campaña con datos reales -----------------------------------------------------
    def ensure_real_data(self):
        """Regenera lo que no se versiona (red de estrés de OSM y DSLIB) si falta."""
        if not (REAL_GRAPHS[1][1] / "calles.csv").exists():
            cmd = [sys.executable, "-I", str(REPO / "scripts" / "data" / "osm_ingest.py"), "all",
                   "--area", "toluca_metepec_estres", "--urban-os", exe(self.bin, "urban_os")]
            print("  generando la red de estrés de OSM ...", flush=True)
            check(*run_measured(cmd)[:2], cmd)
        if not all((d / "dag.csv").exists() for _, d in REAL_DAGS):
            cmd = [sys.executable, "-I", str(REPO / "scripts" / "data" / "dslib_dag.py"), "all",
                   "--urban-os", exe(self.bin, "urban_os")]
            print("  descargando DSLIB ...", flush=True)
            check(*run_measured(cmd)[:2], cmd)

    def real_graphs(self):
        for label, data in REAL_GRAPHS:
            pairs, info = city_pairs(data, REAL_PAIRS)
            self.notes[f"red {label}"] = {**info, "pares": [f"{a}→{b}" for a, b in pairs]}
            for i, (a, b) in enumerate(pairs, 1):
                self.engine("dijkstra", data, [("origin", a), ("destination", b)], f"{label}: par {i}")
            # Recorrido completo (destino inalcanzable): con heap contra búsqueda lineal del mínimo.
            for impl in ("heap", "naive", "build"):
                self.qa_dijkstra(impl, f"{label}: recorrido completo", ["--input", rel(data)], synthetic=False)
            self.engine("kruskal", data, case=f"{label}: red completa")
            for i, (a, b) in enumerate(pairs, 1):
                self.engine("max_flow_edmonds_karp", data, [("source", a), ("sink", b)], f"{label}: par {i}")

    def real_dags(self):
        for label, data in REAL_DAGS:
            self.engine("dag_shortest_path", data, [("source", 0), ("target", 1), ("mode", "critical")],
                        f"{label}: camino crítico INICIO → FIN")

    def real_voronoi(self):
        with (REPO / "scripts" / "data" / "osm_areas.json").open(encoding="utf-8") as f:
            south, west, north, east = json.load(f)["toluca_metepec_estres"]["bbox"]
        rng = random.Random(f"{SEED}:puntos_emergencia")
        for i in range(1, REAL_POINTS + 1):
            lat, lon = round(rng.uniform(south, north), 6), round(rng.uniform(west, east), 6)
            self.engine("voronoi_locate", REAL_STATIONS, [("lat", lat), ("lon", lon)], f"punto {i}")

    def real_obst(self):
        for label, data in REAL_COLONIES:
            self.engine("optimal_bst", data, case=f"colonias {label}")

    def real_tsp(self):
        with (REAL_TSP / "matriz_tsp.csv").open(encoding="utf-8") as f:
            matrix = list(csv.reader(f))
        for k in REAL_TSP_SIZES:
            out = self.args.data_dir.parent / "bench_real" / f"tsp_k{k}"
            out.mkdir(parents=True, exist_ok=True)
            # Recorte: las primeras k etiquetas (el origen, bomberos de Toluca, siempre es la primera).
            with (out / "matriz_tsp.csv").open("w", encoding="utf-8", newline="") as f:
                csv.writer(f, lineterminator="\n").writerows(row[: k + 1] for row in matrix[: k + 1])
            row = self.engine("tsp_branch_and_bound", out, case=f"recorte de {k} puntos")
            explored = row["metricas"]["explored_nodes"]
            full_tree = sum(math.perm(k - 1, depth) for depth in range(k))
            row["metricas"].update({
                "rutas_completas": math.factorial(k - 1), "nodos_arbol_completo": full_tree,
                "ahorro_vs_rutas_pct": round(100 * (1 - explored / math.factorial(k - 1)), 4),
                "ahorro_vs_arbol_pct": round(100 * (1 - explored / full_tree), 4)})

    def real_knapsack(self):
        with (REPO / "scripts" / "data" / "suministros.json").open(encoding="utf-8") as f:
            vehicles = json.load(f)["vehiculos"]
        for v in vehicles:
            row = self.engine("knapsack_01", REAL_SUPPLIES, [("capacity", v["capacidad_kg"])],
                              f"{v['codigo']}: {v['capacidad_kg']} kg")
            row["metricas"]["subconjuntos_fuerza_bruta"] = 2 ** row["n"]

    def real(self):
        self.ensure_real_data()
        for name in ("real_graphs", "real_dags", "real_voronoi", "real_obst", "real_tsp", "real_knapsack"):
            print(f"== {name}", flush=True)
            getattr(self, name)()


def city_pairs(data_dir, k):
    """k pares (origen, destino) distintos al azar, con semilla fija, de la componente
    débilmente conexa más grande de calles.csv (sin sentido): así casi siempre hay ruta."""
    adjacency = {}
    with (data_dir / "calles.csv").open(encoding="utf-8") as f:
        for row in csv.DictReader(f):
            a, b = int(row["Origen_ID"]), int(row["Destino_ID"])
            adjacency.setdefault(a, []).append(b)
            adjacency.setdefault(b, []).append(a)
    seen, giant, components = set(), [], 0
    for start in adjacency:
        if start in seen:
            continue
        components += 1
        component, stack = [], [start]
        seen.add(start)
        while stack:
            u = stack.pop()
            component.append(u)
            for v in adjacency[u]:
                if v not in seen:
                    seen.add(v)
                    stack.append(v)
        if len(component) > len(giant):
            giant = component
    rng = random.Random(f"{SEED}:pares")
    giant.sort()
    info = {"nodos_con_calles": len(adjacency), "componentes": components, "mayor_componente": len(giant)}
    return [tuple(rng.sample(giant, 2)) for _ in range(k)], info


# --- entorno y salidas ----------------------------------------------------------
def command(*cmd):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return None


def preset_name(bin_dir):
    """build/<preset>/bin[/<config>] -> <preset>; MSVC deja el binario en bin/Release."""
    try:
        first = bin_dir.resolve().relative_to((REPO / "build").resolve()).parts[0]
    except (ValueError, IndexError):
        return str(bin_dir)
    return "sin preset (build/)" if first == "bin" else first


def environment(engine_env, preset):
    cpu = ram = None
    if sys.platform == "darwin":
        cpu = command("sysctl", "-n", "machdep.cpu.brand_string")
        ram = int(command("sysctl", "-n", "hw.memsize") or 0) or None
    elif sys.platform.startswith("linux"):
        info = Path("/proc/cpuinfo").read_text()
        cpu = next((l.split(":", 1)[1].strip() for l in info.splitlines() if l.startswith("model name")), None)
        ram = int(Path("/proc/meminfo").read_text().split()[1]) * 1024
    else:
        cpu = platform.processor() or None  # shortcut: sin RAM en Windows; agregar si se mide allá
    commit = command("git", "-C", str(REPO), "rev-parse", "--short", "HEAD")
    dirty = bool(command("git", "-C", str(REPO), "status", "--porcelain", "--", "src", "include", "tests"))
    return {"fecha_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
            "cpu": cpu, "nucleos_logicos": os.cpu_count(), "ram_gb": round(ram / 2**30, 1) if ram else None,
            "so": platform.platform(), "compilador": (engine_env or {}).get("compiler"),
            "build_type": (engine_env or {}).get("build_type"), "preset": preset,
            "commit": f"{commit}{' (con cambios locales)' if dirty else ''}",
            "python": platform.python_version(), "semilla": SEED}


def write_outputs(out, rows, env):
    with (out / "benchmarks.csv").open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, FIELDS, lineterminator="\n")
        writer.writeheader()
        for row in rows:
            writer.writerow({**row, "metricas": json.dumps(row["metricas"], ensure_ascii=False)})
    (out / "entorno.json").write_text(json.dumps(env, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    real = any(not r["sintetico"] for r in rows)
    lines = ["Datos **reales** (OSM, DENUE, DSLIB, catálogo IFRC/ICRC; fuentes en cada `SOURCE.md`)." if real else
             "Datos **sintéticos** (`generate_synthetic.py`, semilla 42): muestran el escalamiento, "
             "no son evidencia sobre la ciudad.", "",
             " · ".join(f"**{k}:** {v}" for k, v in env.items() if not isinstance(v, dict)), "",
             "| Algoritmo | Impl. | Caso | n | m | Mediana (ms) | Desv. (ms) | Pico (MB) | Métricas |",
             "|---|---|---|---:|---:|---:|---:|---:|---|"]
    for r in rows:
        metrics = ", ".join(f"{k}={v}" for k, v in r["metricas"].items())
        lines.append(f"| {r['algoritmo']} | {r['implementacion']} | {r['caso']} | {r['n']} | {r['m']} | "
                     f"{r['tiempo_ms_mediana']:.4f} | {r['tiempo_ms_desv']:.4f} | "
                     f"{r['memoria_pico_mb'] if r['memoria_pico_mb'] is not None else '—'} | {metrics} |")
    (out / "resumen.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


def read_rows(path):
    rows = []
    with path.open(encoding="utf-8") as f:
        for row in csv.DictReader(f):
            for key in ("n", "m"):
                row[key] = int(row[key])
            for key in ("tiempo_ms_mediana", "tiempo_ms_desv", "tiempo_ms_min", "tiempo_ms_max"):
                row[key] = float(row[key])
            for key in ("memoria_pico_mb", "memoria_estimada_mb"):
                row[key] = float(row[key]) if row[key] else None
            row["metricas"] = json.loads(row["metricas"])
            row["sintetico"] = row["sintetico"] == "True"
            rows.append(row)
    return rows


# --- gráficas --------------------------------------------------------------------
def fit(xs, ts, f):
    """Constante c de t ≈ c·f(x) por media geométrica de t/f (cada punto pesa igual en log-log)."""
    c = math.exp(statistics.fmean(math.log(t / f(x)) for x, t in zip(xs, ts)))
    return [c * f(x) for x in xs]


def plot(rows, env, out_dir):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    import matplotlib.ticker

    out_dir.mkdir(parents=True, exist_ok=True)
    footer = f"{env['cpu']} · {env['ram_gb']} GB · {env['compilador']} · preset {env['preset']} · mediana de {rows[0]['repeticiones']}"
    log2 = math.log2

    def pick(algorithm, impl=None, case=None):
        sel = [r for r in rows if r["algoritmo"] == algorithm and (impl is None or r["implementacion"] == impl)
               and (case is None or r["caso"].startswith(case))]
        return sorted(sel, key=lambda r: (r["n"], r["m"]))

    def series(ax, sel, label, x=lambda r: r["n"], theory=None, theory_label=None, style="o-"):
        if not sel:
            return
        xs = [x(r) for r in sel]
        ts = [r["tiempo_ms_mediana"] for r in sel]
        if style != "none":  # "none": solo la curva teórica sobre estos puntos
            ax.errorbar(xs, ts, yerr=[r["tiempo_ms_desv"] for r in sel], fmt=style, capsize=3, label=label)
        if theory:
            ax.plot(xs, fit(sel, ts, theory), "--", alpha=0.7, label=theory_label)

    def finish(fig, axes, name, title):
        if not any(ax.has_data() for ax in axes):  # campaña parcial (--only): no pisar la gráfica anterior
            plt.close(fig)
            return
        for ax in axes:
            ax.set_xscale("log")
            ax.set_yscale("log")
            ax.xaxis.set_minor_formatter(matplotlib.ticker.NullFormatter())  # evita etiquetas encimadas
            ax.set_ylabel("tiempo (ms, mediana ± desv.)")
            ax.grid(True, which="both", alpha=0.3)
            ax.legend(fontsize=8)
        fig.suptitle(f"{title}\nDATOS SINTÉTICOS (no son evidencia sobre la ciudad)", fontsize=11)
        fig.text(0.5, 0.01, footer, ha="center", fontsize=7, alpha=0.8)
        fig.tight_layout(rect=(0, 0.03, 1, 1))
        fig.savefig(out_dir / f"{name}.png", dpi=130)
        plt.close(fig)
        print(f"  gráfica {out_dir / name}.png")

    heap_cost = lambda r: (r["n"] + r["m"]) * log2(r["n"])  # noqa: E731

    fig, ax = plt.subplots(figsize=(7, 5))
    series(ax, pick("dijkstra", "motor"), "urban_os run: esquina a esquina")
    series(ax, pick("dijkstra", "heap", "retícula"), "peor caso: destino inalcanzable", theory=heap_cost,
           theory_label="c·(V+E)·log V (ajustada al peor caso)")
    ax.set_xlabel("V (esquinas de la retícula)")
    finish(fig, [ax], "bench_dijkstra", "Dijkstra con min-heap · retícula ~2V calles")

    fig, axes = plt.subplots(1, 3, figsize=(17, 5))
    for ax, case, title in ((axes[0], "retícula", "rala: retícula, E ≈ 2V"),
                            (axes[1], "denso al azar", "completa, pesos al azar"),
                            (axes[2], "denso adversarial", "completa, toda relajación mejora")):
        series(ax, pick("dijkstra", "heap", case), "con heap", theory=heap_cost, theory_label="c·(V+E)·log V")
        series(ax, pick("dijkstra", "sin_heap", case), "sin heap (búsqueda lineal)", style="s-",
               theory=lambda r: r["n"] ** 2, theory_label="c·V²")
        series(ax, pick("dijkstra", "solo_grafo", case), "solo armar el grafo, O(V+E)", style="^:")
        ax.set_xlabel("V (esquinas)")
        ax.set_title(f"destino inalcanzable · {title}", fontsize=9)
    finish(fig, axes, "bench_dijkstra_heap_vs_naive", "Dijkstra con heap O((V+E) log V) vs. sin heap O(V²)")

    fig, ax = plt.subplots(figsize=(7, 5))
    series(ax, pick("dag_shortest_path"), "camino mínimo 0 → n-1", theory=lambda r: r["n"] + r["m"],
           theory_label="c·(V+E)")
    ax.set_xlabel("V (vértices del DAG, E ≈ 2V)")
    finish(fig, [ax], "bench_dag_shortest_path", "Camino mínimo en DAG (orden topológico)")

    fig, ax = plt.subplots(figsize=(7, 5))
    series(ax, pick("kruskal"), "MST de la retícula", x=lambda r: r["m"],
           theory=lambda r: r["m"] * log2(r["m"]), theory_label="c·E·log E")
    ax.set_xlabel("E (calles)")
    finish(fig, [ax], "bench_kruskal", "Kruskal + Union-Find")

    sel = pick("max_flow_edmonds_karp")
    fig, ax = plt.subplots(figsize=(7, 5))
    series(ax, sel, "flujo máximo esquina a esquina", theory=lambda r: r["n"] * r["m"] ** 2,
           theory_label="c·V·E² (cota teórica)")
    series(ax, sel, "_", theory=lambda r: max(1, r["metricas"]["augmenting_paths"]) * (r["n"] + r["m"]),
           theory_label="c·k·(V+E), k = caminos aumentantes medidos", style="none")
    for r in sel:
        ax.annotate(f"k={r['metricas']['augmenting_paths']}", (r["n"], r["tiempo_ms_mediana"]),
                    textcoords="offset points", xytext=(4, -10), fontsize=7)
    ax.set_xlabel("V (esquinas; E ≈ 3.4V arcos dirigidos)")
    finish(fig, [ax], "bench_edmonds_karp", "Edmonds-Karp (BFS sobre la red residual)")

    fig, axes = plt.subplots(1, 2, figsize=(12, 5))
    nw = lambda r: r["n"] * r["m"]  # noqa: E731  (m = W en knapsack_01)
    series(axes[0], pick("knapsack_01", case="varía n"), f"W = {KNAPSACK_FIXED} kg", theory=nw, theory_label="c·n·W")
    axes[0].set_xlabel("n (artículos)")
    series(axes[1], pick("knapsack_01", case="varía W"), f"n = {KNAPSACK_FIXED} artículos",
           x=lambda r: r["m"], theory=nw, theory_label="c·n·W")
    axes[1].set_xlabel("W (capacidad en kg)")
    finish(fig, axes, "bench_knapsack", "Mochila 0/1: O(n·W), pseudo-polinomial (lineal en W, exponencial en sus bits)")

    fig, ax = plt.subplots(figsize=(7, 5))
    series(ax, pick("voronoi_locate"), "una consulta", theory=lambda r: r["n"], theory_label="c·k")
    ax.set_xlabel("k (estaciones)")
    finish(fig, [ax], "bench_voronoi", "Voronoi: estación más cercana por recorrido lineal, O(k) por consulta")

    fig, ax = plt.subplots(figsize=(7, 5))
    series(ax, pick("optimal_bst"), "ABB óptimo (Gilbert y Moore)", theory=lambda r: r["n"] ** 3,
           theory_label="c·n³")
    ax.set_xlabel("n (colonias)")
    finish(fig, [ax], "bench_optimal_bst", "ABB óptimo: programación dinámica O(n³)")

    sel = pick("tsp_branch_and_bound")
    if sel:
        fig, axes = plt.subplots(1, 2, figsize=(12, 5))
        ns = [r["n"] for r in sel]
        axes[0].plot(ns, [r["metricas"]["nodos_arbol_completo"] for r in sel], "k--", label="árbol completo (sin poda)")
        axes[0].plot(ns, [r["metricas"]["rutas_completas"] for r in sel], "k:", label="(n−1)! rutas completas")
        axes[0].plot(ns, [r["metricas"]["explored_nodes"] for r in sel], "o-", label="nodos explorados")
        axes[0].plot(ns, [r["metricas"]["pruned_branches"] for r in sel], "s-", label="ramas podadas")
        for r in sel:
            axes[0].annotate(f"{r['metricas']['ahorro_vs_rutas_pct']:.2f} %", (r["n"], r["metricas"]["explored_nodes"]),
                             textcoords="offset points", xytext=(4, -12), fontsize=7)
        axes[0].set_ylabel("nodos del árbol de búsqueda")
        axes[0].set_title("ahorro frente a (n−1)! anotado en cada punto", fontsize=9)
        series(axes[1], sel, "tiempo medido", theory=lambda r: math.factorial(r["n"] - 1),
               theory_label="c·(n−1)! (sin poda)")
        axes[1].set_ylabel("tiempo (ms, mediana ± desv.)")
        for ax in axes:
            ax.set_yscale("log")
            ax.set_xlabel("n (puntos)")
            ax.grid(True, which="both", alpha=0.3)
            ax.legend(fontsize=8)
        fig.suptitle("TSP por ramificación y poda\nDATOS SINTÉTICOS (no son evidencia sobre la ciudad)", fontsize=11)
        fig.text(0.5, 0.01, footer, ha="center", fontsize=7, alpha=0.8)
        fig.tight_layout(rect=(0, 0.03, 1, 1))
        fig.savefig(out_dir / "bench_tsp.png", dpi=130)
        plt.close(fig)
        print(f"  gráfica {out_dir / 'bench_tsp'}.png")


# --- campaña real: gráficas, capturas y tablas ------------------------------------
DOCS_STRESS = REPO / "docs" / "stress-tests.md"
DOCS_REPORT = REPO / "docs" / "reporte-tecnico.md"
SOURCES = {"dijkstra": "OSM (ODbL)", "kruskal": "OSM (ODbL)", "max_flow_edmonds_karp": "OSM + tabla HCM/MATSim",
           "dag_shortest_path": "DSLIB", "voronoi_locate": "INEGI DENUE", "optimal_bst": "INEGI DENUE",
           "tsp_branch_and_bound": "OSM + DENUE", "knapsack_01": "IFRC/ICRC"}


def group_of(row):
    """Grupo de filas que se resume junto: el dataset de cada par o punto, o la fila sola."""
    case = row["caso"]
    if row["algoritmo"] == "voronoi_locate":
        return "100 puntos al azar"
    return case.split(": par ")[0] if ": par " in case else case


def fmt(x, nd=3):
    if x is None:
        return "—"
    if isinstance(x, int) or float(x).is_integer() and abs(x) >= 1000:
        return f"{int(x):,}".replace(",", " ")
    if abs(x) < 0.1:
        return f"{x:.2g}"  # p. ej. voronoi: microsegundos
    return f"{x:,.{nd}f}".replace(",", " ")


def real_tables(rows, env):
    """Tablas Markdown de la campaña real, todas calculadas desde las filas de benchmarks.csv."""
    groups = {}
    for r in rows:
        groups.setdefault((r["algoritmo"], r["implementacion"], group_of(r)), []).append(r)

    def med(sel):
        return statistics.median(r["tiempo_ms_mediana"] for r in sel)

    head = (f"Campaña `{env['campana']}` · {env['cpu']}, {env['ram_gb']} GB, {env['so']} · {env['compilador']}, "
            f"preset `{env['preset']}` · commit `{env['commit']}` · {env['fecha_utc']} · "
            f"`--repeat {env['repeticiones']} --warmup {env['calentamiento']}` · tope de memoria "
            f"{env['tope_memoria_mb']} MB (en macOS el motor no lo aplica; ver pico medido).")
    out = [head, "", "**Resumen.** Una fila por dataset; si hay varias corridas (pares o puntos), la mediana es la "
           "mediana de sus medianas y el rango va de la menor a la mayor.", "",
           "| Algoritmo | Impl. | Datos | Fuente | n | m | Corridas | Mediana (ms) | Rango (ms) | Pico RSS (MB) |",
           "|---|---|---|---|---:|---:|---:|---:|---|---:|"]
    for (alg, impl, grp), sel in groups.items():
        meds = [r["tiempo_ms_mediana"] for r in sel]
        peak = max((r["memoria_pico_mb"] or 0) for r in sel) or None
        rng = f"{fmt(min(meds))} – {fmt(max(meds))}" if len(sel) > 1 else "—"
        out.append(f"| `{alg}` | {impl} | {grp} | {SOURCES[alg]} | {fmt(sel[0]['n'])} | {fmt(sel[0]['m'])} | "
                   f"{len(sel)} | {fmt(med(sel))} | {rng} | {fmt(peak, 1)} |")

    # Contra la teoría: de un dataset al siguiente, cuánto creció el tiempo y cuánto la cota.
    log2 = math.log2
    theory = {
        ("dijkstra", "heap"): ("(V+E)·log V", lambda r: (r["n"] + r["m"]) * log2(r["n"])),
        ("dijkstra", "sin_heap"): ("V²", lambda r: r["n"] ** 2),
        ("kruskal", "motor"): ("E·log E", lambda r: r["m"] * log2(r["m"])),
        ("dag_shortest_path", "motor"): ("V+E", lambda r: r["n"] + r["m"]),
        ("optimal_bst", "motor"): ("n³", lambda r: r["n"] ** 3),
        ("knapsack_01", "motor"): ("n·W", lambda r: r["n"] * r["m"]),
        ("tsp_branch_and_bound", "motor"): ("(n−1)!", lambda r: math.factorial(r["n"] - 1)),
    }
    out += ["", "**Contra la complejidad teórica.** Cociente entre filas consecutivas: si el tiempo crece como la "
            "cota, las dos últimas columnas se parecen.", "",
            "| Algoritmo | Impl. | De → a | n | m | Tiempo × | Cota | Cota × |", "|---|---|---|---|---|---:|---|---:|"]
    for (alg, impl), (label, f) in theory.items():
        sel = [(grp, statistics.median(r["tiempo_ms_mediana"] for r in g), g[0])
               for (a, i, grp), g in groups.items() if a == alg and i == impl]
        for (g1, t1, r1), (g2, t2, r2) in zip(sel, sel[1:]):
            out.append(f"| `{alg}` | {impl} | {g1} → {g2} | {fmt(r1['n'])} → {fmt(r2['n'])} | "
                       f"{fmt(r1['m'])} → {fmt(r2['m'])} | {t2 / t1:.2f} | {label} | {f(r2) / f(r1):.2f} |")
    ek = [r for r in rows if r["algoritmo"] == "max_flow_edmonds_karp"]
    if ek:
        out += ["", "**Edmonds-Karp.** La cota O(V·E²) supone muchos caminos aumentantes; en la red vial hay pocos "
                "(k = caminos medidos). Cada camino cuesta una búsqueda en anchura O(V+E), y armar la red residual "
                "otra O(V+E). Las columnas permiten ver cuál de los dos domina: si los ns por (V+E) se parecen con "
                "k distinta, domina armar la red; si crecen con k, dominan los caminos.", "",
                "| Datos | Par | k | Tiempo (ms) | ns por (V+E) | ns por k·(V+E) |", "|---|---|---:|---:|---:|---:|"]
        for r in ek:
            k = r["metricas"].get("augmenting_paths", 0)
            per = r["tiempo_ms_mediana"] * 1e6 / (r["n"] + r["m"])
            grp, pair = r["caso"].split(": ")
            out.append(f"| {grp} | {pair} | {k} | {fmt(r['tiempo_ms_mediana'])} | {per:.1f} | {per / max(1, k):.1f} |")

    out += ["", "**Contra la alternativa simple.**", "",
            "| Algoritmo | Datos | Alternativa | Medido | Alternativa | Ventaja |", "|---|---|---|---:|---:|---:|"]
    for (alg, impl, grp), sel in groups.items():
        if alg == "dijkstra" and impl == "heap":
            naive = groups.get((alg, "sin_heap", grp))
            if naive:
                out.append(f"| `dijkstra` (recorrido completo) | {grp.split(':')[0]} | mínimo por búsqueda lineal, O(V²) | "
                           f"{fmt(med(sel))} ms | {fmt(med(naive))} ms | {med(naive) / med(sel):.0f}× más rápido |")
        if alg == "tsp_branch_and_bound":
            m = sel[0]["metricas"]
            out.append(f"| `tsp_branch_and_bound` | {grp} | fuerza bruta: {fmt(m['rutas_completas'])} rutas | "
                       f"{fmt(m['explored_nodes'])} nodos ({fmt(m['pruned_branches'])} ramas podadas) | "
                       f"{fmt(m['nodos_arbol_completo'])} nodos | {m['ahorro_vs_arbol_pct']:.2f} % menos nodos |")
        if alg == "optimal_bst":
            m = sel[0]["metricas"]
            out.append(f"| `optimal_bst` | {grp} | ABB balanceado | {m['optimal_cost']:.3f} comparaciones | "
                       f"{m['balanced_cost']:.3f} comparaciones | {100 * m['relative_improvement']:.1f} % menos |")
        if alg == "knapsack_01":
            r = sel[0]
            dp, brute = r["n"] * (r["m"] + 1), r["metricas"]["subconjuntos_fuerza_bruta"] * r["n"]
            out.append(f"| `knapsack_01` | {grp} | fuerza bruta: 2ⁿ subconjuntos × n sumas | {fmt(dp)} celdas n·(W+1) | "
                       f"{fmt(brute)} sumas | {'DP' if dp < brute else 'fuerza bruta'} hace {max(dp, brute) / min(dp, brute):.1f}× "
                       f"menos operaciones |")
    vor = [r for r in rows if r["algoritmo"] == "voronoi_locate"]
    if vor:
        out += ["", f"**Voronoi.** {len(vor)} puntos al azar (semilla {SEED}) en el rectángulo de estrés, "
                f"{vor[0]['n']} estaciones del DENUE. Mediana por consulta: "
                f"{statistics.median(r['tiempo_ms_mediana'] for r in vor) * 1000:.2f} µs. Ya es la alternativa simple "
                f"(recorrido lineal, O(k))."]
    return "\n".join(out)


def replace_marked(path, tag, text):
    """Sustituye el texto entre <!-- tag:inicio --> y <!-- tag:fin --> (los marcadores se quedan)."""
    begin, end = f"<!-- {tag}:inicio -->", f"<!-- {tag}:fin -->"
    content = path.read_text(encoding="utf-8")
    if content.count(begin) != 1 or content.count(end) != 1:
        print(f"AVISO: {path.name} no tiene los marcadores {tag}; no se escribió la tabla")
        return
    head, rest = content.split(begin)
    _, tail = rest.split(end)
    path.write_text(f"{head}{begin}\n<!-- Generado por scripts/bench.py --real desde benchmarks.csv: no editar. -->\n\n"
                    f"{text}\n\n{end}{tail}", encoding="utf-8", newline="\n")
    print(f"  tablas en {rel(path)}")


def render_capture(text, path, title):
    """Imagen de la salida de terminal tal cual la imprimió la corrida (sin editar)."""
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    import textwrap
    lines = [part for line in text.rstrip("\n").splitlines()
             for part in (textwrap.wrap(line, 150, subsequent_indent="    ") or [""])]
    fig = plt.figure(figsize=(11, 0.22 * len(lines) + 0.6))
    fig.patch.set_facecolor("#1e1e1e")
    fig.text(0.01, 1 - 0.12 / (0.22 * len(lines) + 0.6), title, color="#9cdcfe", fontsize=8, family="monospace", va="top")
    fig.text(0.01, 1 - 0.45 / (0.22 * len(lines) + 0.6), "\n".join(lines), color="#d4d4d4", fontsize=8,
             family="monospace", va="top", linespacing=1.35)
    fig.savefig(path, dpi=130, facecolor=fig.get_facecolor())
    plt.close(fig)


def plot_real(rows, env, out_dir, campaign_dir):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    out_dir.mkdir(parents=True, exist_ok=True)
    footer = (f"{env['cpu']} · {env['ram_gb']} GB · {env['compilador']} · preset {env['preset']} · "
              f"mediana de {env['repeticiones']} (+{env['calentamiento']} de calentamiento)")

    def pick(alg, impl="motor", prefix=""):
        return [r for r in rows if r["algoritmo"] == alg and r["implementacion"] == impl and r["caso"].startswith(prefix)]

    def save(fig, name, title, source):
        fig.suptitle(f"{title}\nDATOS REALES: {source}", fontsize=11)
        fig.text(0.5, 0.01, footer, ha="center", fontsize=7, alpha=0.8)
        fig.tight_layout(rect=(0, 0.03, 1, 1))
        fig.savefig(out_dir / f"{name}.png", dpi=130)
        plt.close(fig)
        print(f"  gráfica {out_dir / name}.png")

    labels = [label for label, _ in REAL_GRAPHS]
    # Dijkstra: por par y recorrido completo con heap vs sin heap.
    fig, axes = plt.subplots(1, 2, figsize=(12, 5))
    for i, label in enumerate(labels):
        sel = pick("dijkstra", prefix=f"{label}: par")
        axes[0].errorbar([r["metricas"]["extractions"] for r in sel], [r["tiempo_ms_mediana"] for r in sel],
                         yerr=[r["tiempo_ms_desv"] for r in sel], fmt="os"[i], capsize=3,
                         label=f"red {label} (V = {sel[0]['n']:,})".replace(",", " "))
    axes[0].set_xlabel("extracciones del heap (esquinas exploradas hasta el destino)")
    axes[0].set_ylabel("tiempo (ms, mediana ± desv.)")
    axes[0].set_title(f"{REAL_PAIRS} pares origen–destino al azar por red", fontsize=9)
    width = 0.27
    for j, (impl, name) in enumerate((("heap", "con heap"), ("sin_heap", "sin heap, O(V²)"), ("solo_grafo", "solo armar el grafo"))):
        vals = [statistics.median(r["tiempo_ms_mediana"] for r in pick("dijkstra", impl, f"{label}: recorrido"))
                for label in labels]
        bars = axes[1].bar([x + (j - 1) * width for x in range(len(labels))], vals, width, label=name)
        axes[1].bar_label(bars, labels=[f"{v:.1f}" for v in vals], fontsize=7)
    axes[1].set_xticks(range(len(labels)), [f"red {label}" for label in labels])
    axes[1].set_yscale("log")
    axes[1].set_ylabel("tiempo (ms, escala log)")
    axes[1].set_title("recorrido completo (destino inalcanzable)", fontsize=9)
    for ax in axes:
        ax.grid(True, which="both", alpha=0.3)
        ax.legend(fontsize=8)
    save(fig, "real_dijkstra", "Dijkstra sobre la red vial de Toluca y Metepec", "© OpenStreetMap contributors (ODbL)")

    # Kruskal, Edmonds-Karp y DAG.
    fig, axes = plt.subplots(1, 3, figsize=(17, 5))
    kr = [pick("kruskal", prefix=label)[0] for label in labels]
    xs = [r["m"] for r in kr]
    axes[0].errorbar(xs, [r["tiempo_ms_mediana"] for r in kr], yerr=[r["tiempo_ms_desv"] for r in kr], fmt="o", capsize=3,
                     label="red completa (demo, estrés)")
    axes[0].plot(xs, fit(kr, [r["tiempo_ms_mediana"] for r in kr], lambda r: r["m"] * math.log2(r["m"])), "--",
                 label="c·E·log E")
    axes[0].set_xlabel("E (calles)")
    axes[0].set_title("Kruskal + Union-Find", fontsize=9)
    for i, label in enumerate(labels):
        sel = pick("max_flow_edmonds_karp", prefix=f"{label}: par")
        axes[1].errorbar([max(1, r["metricas"]["augmenting_paths"]) * (r["n"] + r["m"]) for r in sel],
                         [r["tiempo_ms_mediana"] for r in sel], yerr=[r["tiempo_ms_desv"] for r in sel],
                         fmt="os"[i], capsize=3, label=f"red {label}, un par por punto")
    axes[1].set_xlabel("k·(V+E), k = caminos aumentantes medidos")
    axes[1].set_title("Edmonds-Karp", fontsize=9)
    dag = pick("dag_shortest_path")
    axes[2].errorbar([r["n"] + r["m"] for r in dag], [r["tiempo_ms_mediana"] for r in dag],
                     yerr=[r["tiempo_ms_desv"] for r in dag], fmt="o", capsize=3, label="DSLIB: C2025-27, C2019-22")
    axes[2].plot([r["n"] + r["m"] for r in dag], fit(dag, [r["tiempo_ms_mediana"] for r in dag], lambda r: r["n"] + r["m"]),
                 "--", label="c·(V+E)")
    axes[2].set_xlabel("V + E (eventos + relaciones)")
    axes[2].set_title("Camino crítico en DAG", fontsize=9)
    for ax in axes:
        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_ylabel("tiempo (ms, mediana ± desv.)")
        ax.grid(True, which="both", alpha=0.3)
        ax.legend(fontsize=8)
    save(fig, "real_grafos", "Infraestructura y obras", "OSM (ODbL), capacidades HCM/MATSim, DSLIB")

    # Sectorización: Voronoi y ABB óptimo.
    fig, axes = plt.subplots(1, 2, figsize=(12, 5))
    vor = pick("voronoi_locate")
    axes[0].hist([r["tiempo_ms_mediana"] * 1000 for r in vor], bins=20)
    axes[0].set_xlabel("tiempo por consulta (µs, mediana de cada punto)")
    axes[0].set_ylabel("puntos")
    axes[0].set_title(f"Voronoi: {len(vor)} puntos al azar, k = {vor[0]['n']} estaciones", fontsize=9)
    ob = pick("optimal_bst")
    x = range(len(ob))
    b1 = axes[1].bar([i - 0.2 for i in x], [r["metricas"]["optimal_cost"] for r in ob], 0.4, label="ABB óptimo")
    b2 = axes[1].bar([i + 0.2 for i in x], [r["metricas"]["balanced_cost"] for r in ob], 0.4, label="ABB balanceado")
    axes[1].bar_label(b1, fmt="%.2f", fontsize=7)
    axes[1].bar_label(b2, fmt="%.2f", fontsize=7)
    axes[1].set_xticks(list(x), [f"{r['caso']}\nn = {r['n']}, {r['tiempo_ms_mediana']:.1f} ms" for r in ob], fontsize=8)
    axes[1].set_ylabel("comparaciones esperadas por búsqueda")
    axes[1].set_title("ABB óptimo (O(n³)) contra balanceado", fontsize=9)
    for ax in axes:
        ax.grid(True, alpha=0.3)
        ax.legend(fontsize=8) if ax is axes[1] else None
    save(fig, "real_sectorizacion", "Sectorización", "INEGI DENUE 11_2026")

    # TSP con recortes de la matriz real.
    sel = sorted(pick("tsp_branch_and_bound"), key=lambda r: r["n"])
    fig, axes = plt.subplots(1, 2, figsize=(12, 5))
    ns = [r["n"] for r in sel]
    axes[0].plot(ns, [r["metricas"]["nodos_arbol_completo"] for r in sel], "k--", label="árbol completo (sin poda)")
    axes[0].plot(ns, [r["metricas"]["rutas_completas"] for r in sel], "k:", label="(n−1)! rutas completas")
    axes[0].plot(ns, [r["metricas"]["explored_nodes"] for r in sel], "o-", label="nodos explorados")
    axes[0].plot(ns, [r["metricas"]["pruned_branches"] for r in sel], "s-", label="ramas podadas")
    axes[0].set_ylabel("nodos del árbol de búsqueda")
    axes[1].errorbar(ns, [r["tiempo_ms_mediana"] for r in sel], yerr=[r["tiempo_ms_desv"] for r in sel], fmt="o-",
                     capsize=3, label="tiempo medido")
    axes[1].plot(ns, fit(sel, [r["tiempo_ms_mediana"] for r in sel], lambda r: math.factorial(r["n"] - 1)), "--",
                 label="c·(n−1)! (sin poda)")
    axes[1].set_ylabel("tiempo (ms, mediana ± desv.)")
    for ax in axes:
        ax.set_yscale("log")
        ax.set_xlabel("n (puntos: bomberos de Toluca + hospitales públicos)")
        ax.grid(True, which="both", alpha=0.3)
        ax.legend(fontsize=8)
    save(fig, "real_tsp", "TSP por ramificación y poda, recortes de la matriz real", "OSM (ODbL) + INEGI DENUE")

    # Mochila con las capacidades de vehículos del catálogo.
    sel = sorted(pick("knapsack_01"), key=lambda r: r["m"])
    fig, ax = plt.subplots(figsize=(7, 5))
    ax.errorbar([r["m"] for r in sel], [r["tiempo_ms_mediana"] for r in sel], yerr=[r["tiempo_ms_desv"] for r in sel],
                fmt="o-", capsize=3, label=f"n = {sel[0]['n']} artículos")
    ax.plot([r["m"] for r in sel], fit(sel, [r["tiempo_ms_mediana"] for r in sel], lambda r: r["n"] * r["m"]), "--",
            label="c·n·W")
    for r in sel:
        ax.annotate(r["caso"].split(":")[0], (r["m"], r["tiempo_ms_mediana"]), textcoords="offset points",
                    xytext=(4, -12), fontsize=7)
    ax.set_xscale("log")
    ax.set_yscale("log")
    ax.set_xlabel("W (capacidad del vehículo, kg)")
    ax.set_ylabel("tiempo (ms, mediana ± desv.)")
    ax.grid(True, which="both", alpha=0.3)
    ax.legend(fontsize=8)
    save(fig, "real_knapsack", "Mochila 0/1 con la carga de vehículos del catálogo", "catálogo IFRC/ICRC")

    for txt in sorted((campaign_dir / "capturas").glob("*.txt")):
        render_capture(txt.read_text(encoding="utf-8"), out_dir / f"real_captura_{txt.stem}.png",
                       f"Captura de la corrida ({env['campana']}, {env['fecha_utc']}) · salida sin editar")
        print(f"  captura {out_dir / ('real_captura_' + txt.stem)}.png")

    tables = real_tables(rows, env)
    (campaign_dir / "tablas.md").write_text(tables + "\n", encoding="utf-8")
    replace_marked(DOCS_STRESS, "bench-real", tables)
    replace_marked(DOCS_REPORT, "bench-real", tables)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--campaign", default="bench-" + datetime.date.today().isoformat(), help="nombre de la campaña")
    p.add_argument("--out", type=Path, help="directorio de salida (por defecto output/<campaña>)")
    p.add_argument("--data-dir", type=Path, default=REPO / "data" / "large" / "bench", help="datasets generados")
    p.add_argument("--bin-dir", type=Path, default=REPO / "build" / "release" / "bin", help="urban_os y urban_qa_bench_dijkstra")
    p.add_argument("--skip-build", action="store_true", help="no compilar (usa lo que haya en --bin-dir)")
    p.add_argument("--real", action="store_true", help="campaña con datos REALES (nunca se mezcla con la sintética)")
    p.add_argument("--repeat", type=int, help="repeticiones medidas (5 sintética, 10 real)")
    p.add_argument("--warmup", type=int, help="corridas de calentamiento (1 sintética, 2 real)")
    p.add_argument("--max-memory-mb", type=int, help=f"tope de memoria de urban_os (real: {REAL_MAX_MEMORY_MB})")
    p.add_argument("--max-n", type=int, default=10**6, help="tope de tamaño para grafos y mochila")
    p.add_argument("--tsp-max", type=int, default=15, help="tope de puntos para el TSP (10-15)")
    p.add_argument("--only", default=",".join(CAMPAIGNS), help="campañas separadas por coma: " + ", ".join(CAMPAIGNS))
    p.add_argument("--plots-dir", type=Path, default=REPO / "docs" / "img", help="dónde guardar las gráficas")
    p.add_argument("--no-plots", action="store_true", help="no graficar (no requiere matplotlib)")
    p.add_argument("--replot", type=Path, help="solo regrafica desde un output/<campaña> existente")
    args = p.parse_args()

    if args.replot:
        env = json.loads((args.replot / "entorno.json").read_text(encoding="utf-8"))
        rows = read_rows(args.replot / "benchmarks.csv")
        if any(not r["sintetico"] for r in rows):
            plot_real(rows, env, args.plots_dir, args.replot)
        else:
            plot(rows, env, args.plots_dir)
        return

    assert preset_name(REPO / "build" / "msvc" / "bin" / "Release") == "msvc"
    assert preset_name(REPO / "build" / "release" / "bin") == "release"

    args.repeat = args.repeat or (10 if args.real else 5)
    args.warmup = args.warmup if args.warmup is not None else (2 if args.real else 1)
    args.max_memory_mb = args.max_memory_mb or (REAL_MAX_MEMORY_MB if args.real else None)
    if args.real and args.campaign.startswith("bench-"):
        args.campaign = "real-" + args.campaign[len("bench-"):]
    args.out = args.out or REPO / "output" / args.campaign
    unknown = set(args.only.split(",")) - set(CAMPAIGNS)
    if unknown:
        p.error(f"campañas desconocidas: {', '.join(sorted(unknown))}")
    if not args.skip_build:
        for cmd in (["cmake", "--preset", "release"], ["cmake", "--build", "--preset", "release"]):
            check(*run_measured(cmd)[:2], cmd)

    bench = Bench(args)
    if args.real:
        bench.real()
    else:
        for name in CAMPAIGNS:
            if name in args.only.split(","):
                print(f"== {name}", flush=True)
                getattr(bench, name)()
    env = environment(bench.environment, preset_name(args.bin_dir))
    env.update({"repeticiones": args.repeat, "calentamiento": args.warmup, "tope_memoria_mb": args.max_memory_mb,
                "campana": args.campaign, **({"datos_reales": bench.notes} if args.real else {})})
    write_outputs(args.out, bench.rows, env)
    print(f"resultados: {args.out / 'benchmarks.csv'}")
    if env["build_type"] and env["build_type"] != "Release":
        print("AVISO: binarios en modo", env["build_type"], "- los tiempos no son evidencia")
    if not args.no_plots and bench.rows:
        if args.real:
            plot_real(read_rows(args.out / "benchmarks.csv"), env, args.plots_dir, args.out)
        else:
            plot(bench.rows, env, args.plots_dir)


if __name__ == "__main__":
    main()
