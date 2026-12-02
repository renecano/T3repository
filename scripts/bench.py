#!/usr/bin/env python3
"""Pruebas de estrés y benchmarks de Data & QA (Alberto Guillen). Datos SINTÉTICOS.

    .venv/bin/pip install -r requirements-qa.txt          # matplotlib (solo para las gráficas)
    .venv/bin/python scripts/bench.py                     # compila Release, genera, mide y grafica
    .venv/bin/python scripts/bench.py --only tsp,knapsack_01 --max-n 10000

Pasos: compila con el preset `release`, genera los datos con
scripts/data/generate_synthetic.py (semilla fija, validados por `urban_os validate`)
y mide cada algoritmo implementado con `urban_os run --repeat 5 --warmup 1`.
Dijkstra sin heap y el peor caso de Dijkstra se miden con urban_qa_bench_dijkstra
(tests/modules/qa/bench_dijkstra.cpp). voronoi_locate y optimal_bst se omiten con
un aviso mientras sean stub.

Salida (output/ y data/large/ no se versionan):
  output/<campaña>/benchmarks.csv   una fila por (algoritmo, implementación, caso, tamaño)
  output/<campaña>/entorno.json     CPU, RAM, SO, compilador, preset y commit
  output/<campaña>/resumen.md       la misma tabla en Markdown
  output/<campaña>/raw/             JSON y benchmarks.csv del motor
  <plots-dir>/bench_*.png           gráficas con la curva teórica ajustada (docs/img/)
  data/large/bench/                 datasets sintéticos (se reutilizan si ya existen)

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
STUBS = {"voronoi_locate": ["--param", "lat=19.29", "--param", "lon=-99.655"], "optimal_bst": []}
CAMPAIGNS = ("dijkstra", "dijkstra_naive", "dag_shortest_path", "kruskal",
             "max_flow_edmonds_karp", "knapsack_01", "tsp_branch_and_bound")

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
        cmd = [exe(self.bin, "urban_os"), "run", algorithm, "--input", str(data_dir),
               "--repeat", str(self.args.repeat), "--warmup", "1", "--out", str(self.raw)]
        for key, value in params:
            cmd += ["--param", f"{key}={value}"]
        code, text, peak = run_measured(cmd)
        check(code, text, cmd)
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

    def qa_dijkstra(self, impl, case, source):
        cmd = [exe(self.bin, "urban_qa_bench_dijkstra"), "--impl", impl, *source,
               "--repeat", str(self.args.repeat), "--warmup", "1"]
        code, text, peak = run_measured(cmd)
        check(code, text, cmd)
        _, n, m, samples = text.strip().splitlines()[-1].split(",")
        name = Path(source[1]).name if source[0] == "--input" else f"denso_{source[-1]}_n{source[1]}"
        return self.add({"modulo": "routing", "algoritmo": "dijkstra",
                         "implementacion": {"heap": "heap", "naive": "sin_heap", "build": "solo_grafo"}[impl],
                         "caso": case, "n": int(n), "m": int(m),
                         **stats([float(s) for s in samples.split(";")]),
                         "memoria_pico_mb": mb(peak), "memoria_estimada_mb": None,
                         "metricas": {}, "dataset": name, "sintetico": True})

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

    def warn_stubs(self):
        for algorithm, params in STUBS.items():
            cmd = [exe(self.bin, "urban_os"), "run", algorithm, "--input", "data/fixtures",
                   "--repeat", "1", "--no-export", *params]
            code, _, _ = run_measured(cmd)
            state = "stub, se omite" if code == 4 else "ya responde: falta agregar su campaña aquí"
            print(f"AVISO: {algorithm}: {state}")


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
    lines = ["Datos **sintéticos** (`generate_synthetic.py`, semilla 42): muestran el escalamiento, "
             "no son evidencia sobre la ciudad.", "",
             " · ".join(f"**{k}:** {v}" for k, v in env.items()), "",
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
            row["metricas"] = json.loads(row["metricas"])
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


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--campaign", default="bench-" + datetime.date.today().isoformat(), help="nombre de la campaña")
    p.add_argument("--out", type=Path, help="directorio de salida (por defecto output/<campaña>)")
    p.add_argument("--data-dir", type=Path, default=REPO / "data" / "large" / "bench", help="datasets generados")
    p.add_argument("--bin-dir", type=Path, default=REPO / "build" / "release" / "bin", help="urban_os y urban_qa_bench_dijkstra")
    p.add_argument("--skip-build", action="store_true", help="no compilar (usa lo que haya en --bin-dir)")
    p.add_argument("--repeat", type=int, default=5, help="repeticiones medidas por tamaño (5)")
    p.add_argument("--max-n", type=int, default=10**6, help="tope de tamaño para grafos y mochila")
    p.add_argument("--tsp-max", type=int, default=15, help="tope de puntos para el TSP (10-15)")
    p.add_argument("--only", default=",".join(CAMPAIGNS), help="campañas separadas por coma: " + ", ".join(CAMPAIGNS))
    p.add_argument("--plots-dir", type=Path, default=REPO / "docs" / "img", help="dónde guardar las gráficas")
    p.add_argument("--no-plots", action="store_true", help="no graficar (no requiere matplotlib)")
    p.add_argument("--replot", type=Path, help="solo regrafica desde un output/<campaña> existente")
    args = p.parse_args()

    if args.replot:
        env = json.loads((args.replot / "entorno.json").read_text(encoding="utf-8"))
        plot(read_rows(args.replot / "benchmarks.csv"), env, args.plots_dir)
        return

    assert preset_name(REPO / "build" / "msvc" / "bin" / "Release") == "msvc"
    assert preset_name(REPO / "build" / "release" / "bin") == "release"

    args.out = args.out or REPO / "output" / args.campaign
    unknown = set(args.only.split(",")) - set(CAMPAIGNS)
    if unknown:
        p.error(f"campañas desconocidas: {', '.join(sorted(unknown))}")
    if not args.skip_build:
        for cmd in (["cmake", "--preset", "release"], ["cmake", "--build", "--preset", "release"]):
            check(*run_measured(cmd)[:2], cmd)

    bench = Bench(args)
    bench.warn_stubs()
    for name in CAMPAIGNS:
        if name in args.only.split(","):
            print(f"== {name}", flush=True)
            getattr(bench, name)()
    env = environment(bench.environment, preset_name(args.bin_dir))
    write_outputs(args.out, bench.rows, env)
    print(f"resultados: {args.out / 'benchmarks.csv'}")
    if env["build_type"] and env["build_type"] != "Release":
        print("AVISO: binarios en modo", env["build_type"], "- los tiempos no son evidencia")
    if not args.no_plots and bench.rows:
        plot(bench.rows, env, args.plots_dir)


if __name__ == "__main__":
    main()
