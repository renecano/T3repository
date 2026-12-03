#!/usr/bin/env python3
"""Capturas de la demo para el reporte (sección 8.7), de la salida real de scripts/demo.py.

Corre la demo con el binario compilado y convierte su salida de terminal en imágenes con
el mismo `render_capture` de scripts/bench.py: el texto va tal cual lo imprimió la corrida,
solo se parten las líneas largas. La demo corre desde la raíz del repo con rutas
relativas, para que la salida no lleve carpetas personales.

    python scripts/demo_capturas.py                      # docs/img/demo_algoritmos.png y demo_robustez.png
    python scripts/demo_capturas.py --ci-run <id>        # además docs/img/demo_ci.png (requiere gh)

Con --ci-run toma, de cada job de esa corrida de GitHub Actions, sus líneas de
`demo.integration_check` y `demo.points_rule` y el total de `ctest`, y la conclusión
del job. Requiere matplotlib (requirements-qa.txt).
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "scripts"))
from bench import render_capture  # noqa: E402

IMG = REPO / "docs" / "img"
SPLIT = "2) Robustez"


def run_demo(binary: str | None) -> str:
    cmd = [sys.executable, "scripts/demo.py", "--scenarios", "scripts/demo_scenarios.json", "--out", "output/demo"]
    if binary:
        cmd += ["--bin", binary]
    done = subprocess.run(cmd, cwd=REPO, capture_output=True, text=True, encoding="utf-8",
                          env={**__import__("os").environ, "PYTHONIOENCODING": "utf-8"})
    if done.returncode != 0:
        sys.exit(f"la demo terminó con {done.returncode}:\n{done.stdout}\n{done.stderr}")
    return done.stdout


def ci_lines(run_id: str) -> str:
    def gh(*args: str) -> str:
        return subprocess.run(["gh", *args], cwd=REPO, capture_output=True, text=True, encoding="utf-8",
                              check=True).stdout

    info = json.loads(gh("run", "view", run_id, "--json", "headSha,displayTitle,jobs,url"))
    log = gh("run", "view", run_id, "--log")
    wanted = re.compile(r"Test +#\d+: demo\.(integration_check|points_rule)|tests passed|tests failed")
    out = [f"$ gh run view {run_id}   # commit {info['headSha'][:7]} · {info['displayTitle']}", ""]
    for job in info["jobs"]:
        out.append(f"== {job['name']}: {job['conclusion']}")
        for line in log.splitlines():
            parts = line.split("\t", 2)
            if len(parts) == 3 and parts[0] == job["name"] and wanted.search(parts[2]):
                out.append("   " + re.sub(r"^\S+Z ", "", parts[2]).strip())
        out.append("")
    return "\n".join(out)


def main(argv: list[str] | None = None) -> int:
    sys.stdout.reconfigure(errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--bin", help="ejecutable urban_os (por defecto el que encuentra demo.py)")
    parser.add_argument("--ci-run", help="id de una corrida de GitHub Actions para la captura del CI")
    parser.add_argument("--out", type=Path, default=IMG, help="carpeta de las imágenes")
    args = parser.parse_args(argv)

    text = run_demo(args.bin)
    if SPLIT not in text:
        sys.exit("no encontré la parte de robustez en la salida de la demo")
    head, tail = text.split(SPLIT, 1)
    args.out.mkdir(parents=True, exist_ok=True)
    title = "Salida de python scripts/demo.py · sin editar"
    render_capture(head, args.out / "demo_algoritmos.png", title)
    render_capture(SPLIT + tail, args.out / "demo_robustez.png", title)
    print(f"capturas: {args.out / 'demo_algoritmos.png'}, {args.out / 'demo_robustez.png'}")
    if args.ci_run:
        render_capture(ci_lines(args.ci_run), args.out / "demo_ci.png",
                       "CI de GitHub Actions · líneas de la demo en cada job · sin editar")
        print(f"captura del CI: {args.out / 'demo_ci.png'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
