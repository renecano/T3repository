#!/usr/bin/env python3
"""Demo de integración de Urban OS: corre el binario real con escenarios de un JSON.

Uso:
    python scripts/demo.py                    # demo completa (tablas)
    python scripts/demo.py --check            # verificación para ctest/CI (código != 0 si algo falla)
    python scripts/demo.py --bin <ruta>       # binario urban_os explícito
    python scripts/demo.py --out <dir>        # salidas (por defecto output/demo)

Parte 1: cada escenario de scripts/demo_scenarios.json, en orden por módulo:
resultado clave, mediana, estado (OK / PENDIENTE si el algoritmo es stub,
código 4 / ERROR) y si los datos son reales, de demo o sintéticos.
Parte 2 (robustez): casos inválidos con su mensaje y su código de salida. Los
archivos inválidos se generan en una carpeta temporal y se borran al terminar.

Un escenario puede declarar `prefer`: otra versión del escenario (con datos
reales que no se versionan, p. ej. DSLIB) que se usa solo si existe el archivo de
su `requires`; si no, se usa el escenario base. La salida dice cuál se usó.

Solo biblioteca estándar; funciona igual en Windows y Linux. El script no tiene
datos propios: todo sale del JSON de escenarios.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
DEFAULT_SCENARIOS = REPO / "scripts" / "demo_scenarios.json"
DEFAULT_OUT = REPO / "output" / "demo"

# Contrato de códigos de salida de urban_os (README, docs/data-contracts.md).
EXIT_OK = 0
EXIT_NOT_IMPLEMENTED = 4
NOT_IMPLEMENTED_TEXT = "no implementado"

STATUS_OK = "OK"
STATUS_PENDING = "PENDIENTE"
STATUS_ERROR = "ERROR"
DATA_TEXT = {"real": "REAL", "demo": "DEMO (de datos reales)", "synthetic": "SINTÉTICO"}


# --- Utilidades ---------------------------------------------------------------


def find_binary(explicit: str | None) -> Path | None:
    """Ruta de urban_os: --bin, URBAN_OS o build/<preset>/bin (release primero)."""
    if explicit:
        return Path(explicit)
    if os.environ.get("URBAN_OS"):
        return Path(os.environ["URBAN_OS"])
    exe = "urban_os.exe" if os.name == "nt" else "urban_os"
    build = REPO / "build"
    for candidate in (build / "release" / "bin" / exe, build / "debug" / "bin" / exe,
                      build / "msvc" / "bin" / "Release" / exe, build / "asan" / "bin" / exe):
        if candidate.exists():
            return candidate
    found = sorted(build.glob(f"*/bin/**/{exe}"))
    return found[0] if found else None


def run(binary: Path, args: list[str], timeout: int = 900) -> tuple[int, str, str]:
    """Corre urban_os desde la raíz del repo (las rutas de los escenarios son relativas a ella)."""
    proc = subprocess.run([str(binary), *args], cwd=REPO, capture_output=True, text=True,
                          encoding="utf-8", errors="replace", timeout=timeout)
    return proc.returncode, proc.stdout, proc.stderr


def get_path(document, dotted: str):
    """Valor en un JSON por ruta con puntos ("solution.destinations.0.cost"); KeyError si no existe."""
    value = document
    for part in dotted.split("."):
        if isinstance(value, list):
            value = value[int(part)]
        else:
            value = value[part]
    return value


def format_value(value, join: str | None = None) -> str:
    if isinstance(value, bool):
        return "sí" if value else "no"
    if isinstance(value, float):
        return str(int(value)) if value.is_integer() else f"{value:.2f}"
    if isinstance(value, list) and join is not None:
        return join.join(format_value(item) for item in value)
    return str(value)


def same_value(actual, expected) -> bool:
    if isinstance(expected, bool) or isinstance(actual, bool):
        return actual is expected
    if isinstance(expected, (int, float)) and isinstance(actual, (int, float)):
        return math.isclose(float(actual), float(expected), rel_tol=1e-9, abs_tol=1e-9)
    if isinstance(expected, list) and isinstance(actual, list):
        return len(actual) == len(expected) and all(same_value(a, e) for a, e in zip(actual, expected))
    return actual == expected


def first_message(stdout: str, stderr: str) -> str:
    for line in (stderr.splitlines() + stdout.splitlines()):
        if line.strip():
            return line.strip()
    return "(sin mensaje)"


def registered(binary: Path) -> tuple[list[str], dict[int, str]]:
    """Algoritmos y títulos de módulo tal como los reporta `urban_os list`."""
    code, out, err = run(binary, ["list"])
    if code != EXIT_OK:
        raise SystemExit(f"ERROR: `urban_os list` falló (código {code}): {first_message(out, err)}")
    algorithms = re.findall(r"^  ([a-z][a-z0-9_]*) — ", out, flags=re.MULTILINE)
    titles = {int(n): t for n, t in re.findall(r"^Módulo (\d+) – (.+?)  \[", out, flags=re.MULTILINE)}
    return algorithms, titles


def table(headers: list[str], rows: list[list[str]]) -> str:
    widths = [max(len(h), *(len(r[i]) for r in rows)) if rows else len(h) for i, h in enumerate(headers)]
    def line(cells):
        return "| " + " | ".join(c.ljust(w) for c, w in zip(cells, widths)) + " |"
    sep = "|" + "|".join("-" * (w + 2) for w in widths) + "|"
    return "\n".join([line(headers), sep, *(line(r) for r in rows)])


def shorten(text: str, limit: int) -> str:
    return text if len(text) <= limit else text[: limit - 3] + "..."


# --- Parte 1: escenarios ------------------------------------------------------


def resolve_scenario(scenario: dict) -> dict:
    """Aplica `prefer` si existe su archivo `requires` (ruta relativa a la raíz del repo)."""
    prefer = scenario.get("prefer")
    base = {k: v for k, v in scenario.items() if k != "prefer"}
    if prefer and (REPO / prefer["requires"]).is_file():
        chosen = {**base, **{k: v for k, v in prefer.items() if k != "requires"}}
        chosen["choice"] = f"preferido ({prefer['requires']} existe)"
        return chosen
    if prefer:
        base["choice"] = f"base ({prefer['requires']} no existe)"
    return base


def run_scenario(binary: Path, scenario: dict, repeat: int, warmup: int, out_dir: Path) -> dict:
    algorithm = scenario["algorithm"]
    args = ["run", algorithm, "--input", scenario["input"]]
    for kind, path in scenario.get("files", {}).items():
        args += ["--file", f"{kind}={path}"]
    for name, value in scenario.get("params", {}).items():
        args += ["--param", f"{name}={value}"]
    args += ["--repeat", str(repeat), "--warmup", str(warmup), "--out", str(out_dir)]

    before = set(out_dir.glob(f"{algorithm}_*.json"))
    code, out, err = run(binary, args)
    created = sorted(set(out_dir.glob(f"{algorithm}_*.json")) - before)

    result = {"scenario": scenario, "code": code, "message": first_message(out, err),
              "document": None, "problems": [], "json": None}
    if code == EXIT_OK and created:
        result["json"] = created[-1]
        result["document"] = json.loads(created[-1].read_text(encoding="utf-8"))
        result["status"] = STATUS_OK
    elif code == EXIT_NOT_IMPLEMENTED:
        result["status"] = STATUS_PENDING
        if NOT_IMPLEMENTED_TEXT not in err:
            result["problems"].append("código 4 sin el mensaje 'no implementado'")
    else:
        result["status"] = STATUS_ERROR
        result["problems"].append(f"código {code}: {result['message']}")
        return result

    document = result["document"]
    if document is not None:
        synthetic = bool(document["dataset"]["synthetic"])
        if synthetic != (scenario["data"] == "synthetic"):
            result["problems"].append(
                f"el escenario declara datos '{scenario['data']}' pero el JSON dice synthetic={synthetic}")
        for path, expected in scenario.get("expect", {}).items():
            try:
                actual = get_path(document, path)
            except (KeyError, IndexError, ValueError, TypeError):
                result["problems"].append(f"falta {path} en la salida")
                continue
            if not same_value(actual, expected):
                result["problems"].append(f"{path} = {format_value(actual)}, se esperaba {format_value(expected)}")
    if result["problems"] and result["status"] == STATUS_OK:
        result["status"] = STATUS_ERROR
    return result


def key_result(result: dict) -> str:
    document = result["document"]
    if document is None:
        return "-" if result["status"] == STATUS_PENDING else shorten(result["message"], 60)
    parts = []
    for field in result["scenario"].get("result", []):
        try:
            value = get_path(document, field["path"])
        except (KeyError, IndexError, ValueError, TypeError):
            continue
        text = str(len(value)) if field.get("count") else format_value(value, field.get("join"))
        unit = f" {field['unit']}" if field.get("unit") else ""
        parts.append(f"{field['label']} {text}{unit}")
    if not parts and document.get("summary"):
        parts.append(document["summary"][0])  # algoritmo recién implementado sin campos declarados
    return "; ".join(parts) if parts else "(ver JSON)"


# --- Parte 2: robustez --------------------------------------------------------


def materialize(case: dict, tmp: Path) -> None:
    for relative, lines in case.get("files", {}).items():
        target = tmp / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    generate = case.get("generate")
    if generate:
        if generate["kind"] != "dag_chain":
            raise SystemExit(f"ERROR: generador desconocido '{generate['kind']}' en {case['name']}")
        target = tmp / generate["dir"] / "dag.csv"
        target.parent.mkdir(parents=True, exist_ok=True)
        with target.open("w", encoding="utf-8", newline="\n") as handle:
            handle.write("Origen_ID,Destino_ID,Peso\n")
            for i in range(int(generate["vertices"]) - 1):
                handle.write(f"{i},{i + 1},1\n")


def memory_limit_works(binary: Path, scenarios: list[dict], probe_mb: str, tmp: Path) -> tuple[bool, str]:
    """¿Esta compilación aplica --max-memory-mb? (no con sanitizers ni en macOS)."""
    for result in scenarios:
        if result["status"] != STATUS_OK:
            continue
        sc = result["scenario"]
        args = ["--max-memory-mb", probe_mb, "run", sc["algorithm"], "--input", sc["input"]]
        for kind, path in sc.get("files", {}).items():
            args += ["--file", f"{kind}={path}"]
        for name, value in sc.get("params", {}).items():
            args += ["--param", f"{name}={value}"]
        probe_dir = tmp / "probe_memory"
        code, out, err = run(binary, args + ["--repeat", "1", "--out", str(probe_dir)])
        files = sorted(probe_dir.glob("*.json"))
        if code != EXIT_OK or not files:
            return False, f"la sonda con --max-memory-mb {probe_mb} falló: {first_message(out, err)}"
        limit = json.loads(files[-1].read_text(encoding="utf-8"))["memory_limit"]
        if limit["active"]:
            return True, ""
        return False, f"esta compilación no aplica el tope (memory_limit.source = {limit['source']})"
    return False, "no hay ningún algoritmo implementado para sondear el tope"


def run_invalid(binary: Path, cases: list[dict], status_of: dict[str, str], scenarios: list[dict]) -> list[dict]:
    results = []
    tmp = Path(tempfile.mkdtemp(prefix="urban_demo_"))
    memory_probe: tuple[bool, str] | None = None
    try:
        for case in cases:
            expected = case["expected_exit"]
            expect_message = case.get("expect_message")
            note = ""
            required = case.get("requires")
            if required and status_of.get(required) == STATUS_PENDING:
                expected, expect_message = EXIT_NOT_IMPLEMENTED, NOT_IMPLEMENTED_TEXT
                note = f"{required} sigue como stub: se espera el código 4"
            entry = {"case": case, "expected": expected, "note": note, "code": None, "message": "",
                     "args": [a.replace("{tmp}", "<tmp>") for a in case["args"]]}
            if required and status_of.get(required) not in (STATUS_OK, STATUS_PENDING):
                entry.update(status="OMITIDO", note=f"{required} no corrió bien en la parte 1")
                results.append(entry)
                continue
            if case.get("needs_memory_limit"):
                if memory_probe is None:
                    probe_mb = case["args"][case["args"].index("--max-memory-mb") + 1]
                    memory_probe = memory_limit_works(binary, scenarios, probe_mb, tmp)
                if not memory_probe[0]:
                    entry.update(status="OMITIDO", note=memory_probe[1])
                    results.append(entry)
                    continue
            materialize(case, tmp)
            args = [a.replace("{tmp}", tmp.as_posix()) for a in case["args"]]
            code, out, err = run(binary, args + (["--no-export"] if "run" in args else []))
            message = first_message(out, err).replace(tmp.as_posix(), "<tmp>")
            ok = code == expected and (expect_message is None or expect_message in (err + out))
            entry.update(code=code, message=message, status="OK" if ok else "FALLA")
            results.append(entry)
            generated = case.get("generate")
            if generated:
                shutil.rmtree(tmp / generated["dir"], ignore_errors=True)  # libera disco ya
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return results


# --- Programa principal -------------------------------------------------------


def main(argv: list[str] | None = None) -> int:
    # UTF-8 siempre (consola, tubería de ctest o archivo), igual que urban_os.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--check", action="store_true", help="verificación para ctest/CI")
    parser.add_argument("--bin", help="ruta del ejecutable urban_os")
    parser.add_argument("--scenarios", default=str(DEFAULT_SCENARIOS), help="JSON de escenarios")
    parser.add_argument("--out", default=str(DEFAULT_OUT), help="directorio de salidas (JSON y benchmarks.csv)")
    args = parser.parse_args(argv)

    binary = find_binary(args.bin)
    if binary is None or not binary.exists():
        print("ERROR: no encontré urban_os. Compila (cmake --build --preset release) o usa --bin <ruta>.",
              file=sys.stderr)
        return 2
    config = json.loads(Path(args.scenarios).read_text(encoding="utf-8"))
    out_dir = Path(args.out).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    algorithms, titles = registered(binary)
    scenarios = sorted((resolve_scenario(s) for s in config["scenarios"]), key=lambda s: s["module"])
    _, version, _ = run(binary, ["--version"])

    problems: list[str] = []
    declared = [s["algorithm"] for s in scenarios]
    for name in algorithms:
        if name not in declared:
            problems.append(f"{name} está registrado pero no tiene escenario en {Path(args.scenarios).name}")
    for name in declared:
        if name not in algorithms:
            problems.append(f"el escenario {name} no corresponde a ningún algoritmo registrado")

    if not args.check:
        print("Urban OS: demo de integración")
        print(f"Binario:    {binary}  ({version.strip()})")
        print(f"Escenarios: {args.scenarios}  ·  {config['repeat']} repeticiones + "
              f"{config['warmup']} de calentamiento")
        print("\n1) Algoritmos, en orden por módulo\n")

    results = [run_scenario(binary, s, config["repeat"], config["warmup"], out_dir) for s in scenarios]
    status_of = {r["scenario"]["algorithm"]: r["status"] for r in results}
    for r in results:
        problems += [f"{r['scenario']['algorithm']}: {p}" for p in r["problems"]]

    if not args.check:
        rows = []
        for r in results:
            sc = r["scenario"]
            median = f"{r['document']['timing']['median']:.4f}" if r["document"] else "-"
            rows.append([f"{sc['module']} {titles.get(sc['module'], '')}".strip(), sc["algorithm"],
                         shorten(key_result(r), 58), median, r["status"], DATA_TEXT[sc["data"]]])
        print(table(["Módulo", "Algoritmo", "Resultado clave", "Mediana (ms)", "Estado", "Datos"], rows))
        print("\nFuente de datos por escenario:")
        for r in results:
            choice = f" [{r['scenario']['choice']}]" if r["scenario"].get("choice") else ""
            print(f"  - {r['scenario']['algorithm']}: {r['scenario']['data_note']}{choice}")
        print("\n2) Robustez: casos inválidos (mensaje y código de salida)\n")

    invalid = run_invalid(binary, config["invalid_cases"], status_of, results)
    for entry in invalid:
        if entry["status"] == "FALLA":
            problems.append(f"caso '{entry['case']['name']}': código {entry['code']} "
                            f"(esperado {entry['expected']}): {entry['message']}")

    if not args.check:
        for entry in invalid:
            print(f"[{entry['status']}] {entry['case']['name']}")
            print(f"    $ urban_os {' '.join(entry['args'])}")
            if entry["code"] is None:
                print(f"    omitido: {entry['note']}")
            else:
                print(f"    código {entry['code']} (esperado {entry['expected']}): {entry['message']}")
                if entry["note"]:
                    print(f"    nota: {entry['note']}")
        json_files = [r["json"] for r in results if r["json"]]
        print(f"\nSalidas de esta corrida en {out_dir}:")
        for path in json_files:
            print(f"  - {path.name}")
        print(f"  - benchmarks.csv (acumulativo, {len(json_files)} filas nuevas)")

    counts = {s: sum(1 for r in results if r["status"] == s) for s in (STATUS_OK, STATUS_PENDING, STATUS_ERROR)}
    robust = {s: sum(1 for e in invalid if e["status"] == s) for s in ("OK", "FALLA", "OMITIDO")}
    summary = (f"Algoritmos: {counts[STATUS_OK]} OK, {counts[STATUS_PENDING]} PENDIENTE, {counts[STATUS_ERROR]} ERROR"
               f"  ·  Robustez: {robust['OK']} OK, {robust['FALLA']} FALLA, {robust['OMITIDO']} OMITIDO")
    if args.check:
        for r in results:
            choice = f" · datos: {r['scenario']['data_note']} [{r['scenario']['choice']}]"                 if r["scenario"].get("choice") else ""
            print(f"[{'ok' if not r['problems'] else 'FALLA'}] {r['scenario']['algorithm']}: {r['status']} "
                  f"(código {r['code']}){choice}")
        for entry in invalid:
            detail = f"código {entry['code']}, esperado {entry['expected']}" if entry["code"] is not None else entry["note"]
            print(f"[{entry['status'].lower() if entry['status'] != 'FALLA' else 'FALLA'}] {entry['case']['name']}: {detail}")
    print(("\n" if not args.check else "") + summary)
    if problems:
        print("\nProblemas:", file=sys.stderr)
        for p in problems:
            print(f"  - {p}", file=sys.stderr)
        return 1
    if not args.check:
        print("Todo coincide con lo esperado.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
