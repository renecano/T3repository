#!/usr/bin/env python3
"""Aplica o verifica clang-format en todo el código C++ del repositorio.

Uso:
    python scripts/format.py           # formatea en sitio
    python scripts/format.py --check   # solo verifica (lo que corre el CI)

Exige la versión fijada de clang-format (la misma del CI) para que el
resultado no dependa de la máquina:  pip install clang-format==18.1.8
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys

REQUIRED_VERSION = "18.1.8"
ROOTS = ("include", "src", "tests")
EXTENSIONS = (".cpp", ".hpp")


def find_sources(repo: str) -> list[str]:
    files = []
    for root in ROOTS:
        base = os.path.join(repo, root)
        for current, _dirs, names in os.walk(base):
            for name in names:
                if name.endswith(EXTENSIONS):
                    files.append(os.path.relpath(os.path.join(current, name), repo))
    return sorted(files)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="solo verificar, no modificar")
    parser.add_argument("--binary", default="clang-format", help="ejecutable de clang-format")
    args = parser.parse_args()

    binary = shutil.which(args.binary)
    if binary is None:
        print(f"error: no se encontró '{args.binary}'. Instala: pip install clang-format=={REQUIRED_VERSION}",
              file=sys.stderr)
        return 2
    version_text = subprocess.run([binary, "--version"], capture_output=True, text=True).stdout
    match = re.search(r"(\d+\.\d+\.\d+)", version_text)
    if not match or match.group(1) != REQUIRED_VERSION:
        print(f"error: se requiere clang-format {REQUIRED_VERSION} y se encontró: {version_text.strip()}",
              file=sys.stderr)
        return 2

    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    files = find_sources(repo)
    command = [binary, "--style=file"]
    command += ["--dry-run", "--Werror"] if args.check else ["-i"]
    result = subprocess.run(command + files, cwd=repo)
    if result.returncode != 0:
        if args.check:
            print("\nFormato incorrecto. Ejecuta: python scripts/format.py", file=sys.stderr)
        return 1
    print(f"{'Verificados' if args.check else 'Formateados'} {len(files)} archivos con clang-format {REQUIRED_VERSION}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
