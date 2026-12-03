#!/usr/bin/env python3
"""Catálogo IFRC/ICRC -> suministros.csv para knapsack_01 (Data & QA).

Lee scripts/data/suministros.json: una entrada por ficha del Emergency Items
Catalogue de IFRC/ICRC que dice **explícitamente** cuántas personas cubre una
unidad, con la cita literal, la URL y la fecha de la ficha.

  * `Peso_Kg` = peso de envío de la ficha redondeado **hacia arriba** al kg
    siguiente (el contrato pide enteros; así el camión nunca rebasa su carga real).
  * `Valor`   = personas que cubre una unidad, según la cita.
  * `ID` = código del catálogo; `Nombre` = descripción del catálogo, sin cambios.

Escribe en data/suministros/ suministros.csv (contrato), suministros_fuente.csv
(peso original, cita, URL) y SOURCE.md, y termina con `urban_os validate`.

    python -I scripts/data/suministros.py                  # regenera data/suministros/
    python -I scripts/data/suministros.py --check          # falla si lo versionado no coincide
    python -I scripts/data/suministros.py --verify-online  # vuelve a bajar cada ficha y busca peso y cita
"""

import argparse
import html
import json
import re
import subprocess
import sys
import tempfile
from decimal import ROUND_CEILING, Decimal
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import REPO_ROOT, validate_with_engine, write_csv  # noqa: E402

CONFIG_PATH = Path(__file__).resolve().parent / "suministros.json"
DEFAULT_OUT = REPO_ROOT / "data" / "suministros"
MIN_ITEMS = 10  # acordado con René: con menos, se avisa antes de seguir
FILES = ("suministros.csv", "suministros_fuente.csv", "SOURCE.md")
TRACE_HEADER = ["ID", "Nombre", "Peso_Envio_Kg_Ficha", "Peso_Kg", "Personas", "Cita", "Ficha_Actualizada", "URL"]


class SuministrosError(Exception):
    """Error de datos que debe detener el script con un mensaje claro."""


def ceil_kg(weight):
    # Decimal(str()) evita que 8.1 en binario se lea como 8.0999…
    return int(Decimal(str(weight)).to_integral_value(rounding=ROUND_CEILING))


def load(path=CONFIG_PATH):
    with Path(path).open(encoding="utf-8") as f:
        config = json.load(f)
    items, seen = config["articulos"], set()
    for item in items:
        code = item["codigo"]
        if code in seen:
            raise SuministrosError(f"código repetido: {code}")
        seen.add(code)
        if not (isinstance(item["personas"], int) and item["personas"] > 0):
            raise SuministrosError(f"{code}: personas debe ser un entero > 0")
        if not 0 < item["peso_envio_kg"] <= config["peso_max_kg"]:
            raise SuministrosError(f"{code}: peso de envío fuera de (0, {config['peso_max_kg']}] kg")
        if not item.get("cita", "").strip() or not item.get("url", "").startswith("https://"):
            raise SuministrosError(f"{code}: falta la cita literal o la URL de la ficha")
    if len(items) < MIN_ITEMS:
        raise SuministrosError(f"solo {len(items)} artículos con peso y personas (mínimo {MIN_ITEMS}): avisar a René")
    return config


def md(text):
    return str(text).replace("|", "\\|")


def render_source(config):
    items, vehicles = config["articulos"], config["vehiculos"]
    lines = [
        "# SOURCE — `suministros.csv` (catálogo IFRC/ICRC)",
        "",
        "Generado por `scripts/data/suministros.py` desde `scripts/data/suministros.json`; no se edita a mano.",
        "",
        "## Fuente y licencia",
        "",
        f"- **Fuente: {config['fuente']}**, <{config['sitio']}>. Una ficha por artículo (URL en la tabla).",
        f"- Fecha de consulta: **{config['fecha_consulta']}**. El sitio dice \"NO LONGER UPDATED / New edition in",
        "  preparation\": cada ficha trae su propia fecha de actualización.",
        f"- Licencia (<{config['licencia_url']}>): \"{config['licencia_cita']}\"",
        "- `ID` (código) y `Nombre` (descripción) se copian sin cambios.",
        "- **`Peso_Kg` es una columna derivada** (redondeo hacia arriba, regla 2). El peso de envío de la ficha se",
        "  conserva **sin modificar** en la columna `Peso_Envio_Kg_Ficha` de `suministros_fuente.csv` y en la tabla",
        "  de artículos. Selección y redondeo son del equipo T3, no de la Cruz Roja.",
        "",
        "## Reglas",
        "",
        "1. **`Valor` = personas que cubre una unidad**, solo si la ficha lo dice explícitamente (cita literal abajo).",
        "   \"Familia\" se convierte en personas solo si la ficha da el tamaño.",
        "2. **`Peso_Kg` = peso de envío de la ficha (\"Ship. weight\") redondeado hacia arriba** al kg siguiente: el",
        "   contrato pide enteros y así la carga elegida nunca rebasa la capacidad real del vehículo.",
        "3. Solo artículos que se entregan a personas, familias o a quien las atiende (clínicas, puntos de agua). Se",
        "   excluyen los kits de registro y distribución y el equipo administrativo del personal.",
        f"4. Solo artículos de **{config['peso_max_kg']} kg o menos**: la carga de la pick-up de la demo; lo más",
        "   pesado no cabe en ella.",
        "5. Se excluyen las fichas con dos cifras o un rango, las que cuentan otra cosa (tratamientos, cuerpos), las",
        "   que dicen \"familia\" sin tamaño y las que dan 0 kg.",
        "",
        "Cada excluido aparece abajo con su motivo.",
        "",
        "## Límites",
        "",
        "- Las personas cubiertas no tienen la misma duración: un kit puede ser por 3 días, 1 mes o 3 meses, y",
        "  varias cifras son máximos (\"up to\"). `Valor` suma personas, no personas-día.",
        "- Mezcla artículos para familias (5 personas) con juegos médicos y grifos colectivos (50 a 10 000 personas):",
        "  la mochila prefiere los segundos porque cubren más personas por kg.",
        "- Con los camiones de 8 y 16 t caben los 15 artículos; esas capacidades solo sirven para medir tiempos.",
        "- Pesos y cifras de un catálogo internacional, no de inventarios de Toluca o Metepec.",
        "",
        "## Capacidades de vehículo (parámetro `capacity`, del mismo catálogo)",
        "",
        "| Código | Vehículo | `capacity` (kg) | Cita | Ficha actualizada | URL |",
        "|---|---|---:|---|---|---|",
        *[f"| `{v['codigo']}` | {md(v['descripcion'])} | {v['capacidad_kg']} | \"{md(v['cita'])}\" | "
          f"{v['ficha_actualizada']} | <{v['url']}> |" for v in vehicles],
        "",
        f"## Artículos ({len(items)})",
        "",
        "| `ID` | `Nombre` | Peso ficha (kg) | `Peso_Kg` | `Valor` (personas) | Cita | Ficha actualizada | URL |",
        "|---|---|---:|---:|---:|---|---|---|",
        *[f"| `{i['codigo']}` | {md(i['descripcion'])} | {i['peso_envio_kg']:g} | {ceil_kg(i['peso_envio_kg'])} | "
          f"{i['personas']} | \"{md(i['cita'])}\" | {i['ficha_actualizada']} | <{i['url']}> |" for i in items],
        "",
        f"## Excluidos ({len(config['excluidos'])})",
        "",
        "| Código | Motivo | URL |",
        "|---|---|---|",
        *[f"| `{e['codigo']}` | {md(e['motivo'])} | <{e['url']}> |" for e in config["excluidos"]],
        "",
        "## Generación",
        "",
        "- Comando: `python -I scripts/data/suministros.py`",
        "- Comprobar que las fichas siguen diciendo lo mismo: `python -I scripts/data/suministros.py --verify-online`",
        "",
    ]
    return "\n".join(lines)


def build(out_dir, config):
    items = config["articulos"]
    out_dir = Path(out_dir)
    write_csv(out_dir / "suministros.csv", ["ID", "Nombre", "Peso_Kg", "Valor"],
              ([i["codigo"], i["descripcion"], ceil_kg(i["peso_envio_kg"]), i["personas"]] for i in items))
    write_csv(out_dir / "suministros_fuente.csv", TRACE_HEADER,
              ([i["codigo"], i["descripcion"], f"{i['peso_envio_kg']:g}", ceil_kg(i["peso_envio_kg"]), i["personas"],
                i["cita"], i["ficha_actualizada"], i["url"]] for i in items))
    (out_dir / "SOURCE.md").write_text(render_source(config), encoding="utf-8", newline="\n")
    return out_dir


def page_text(url):
    # curl y no urllib: el Python de python.org en macOS no trae certificados raíz.
    raw = subprocess.run(["curl", "-sfL", "--max-time", "120", "-A", "Mozilla/5.0", url],
                         capture_output=True, check=True).stdout.decode("utf-8", "replace")
    raw = re.sub(r"(?s)<script.*?</script>|<style.*?</style>|<[^>]+>", " ", raw)
    return " ".join(html.unescape(raw).split())


def verify_online(config):
    """Vuelve a bajar cada ficha y comprueba que siguen ahí el peso de envío y la cita."""
    failed = 0
    for entry in config["articulos"] + config["vehiculos"]:
        try:
            text = page_text(entry["url"])
        except (OSError, subprocess.CalledProcessError) as err:
            print(f"  [ERROR] {entry['codigo']}: no se pudo bajar ({err})")
            failed += 1
            continue
        checks = [" ".join(entry["cita"].split()) in text]
        if "peso_envio_kg" in entry:
            weight = f"{entry['peso_envio_kg']:g}"
            checks.append(re.search(rf"{re.escape(entry['codigo'])} .{{0,200}}?\b{re.escape(weight)} ?kg", text) is not None)
        ok = all(checks)
        failed += not ok
        print(f"  [{'ok' if ok else 'CAMBIÓ'}] {entry['codigo']}")
    if failed:
        sys.exit(f"ERROR: {failed} fichas ya no coinciden con suministros.json")


def main(argv=None):
    sys.stdout.reconfigure(errors="replace")
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--config", type=Path, default=CONFIG_PATH)
    p.add_argument("--out", type=Path, default=DEFAULT_OUT)
    p.add_argument("--check", action="store_true", help="no escribe; falla si --out no coincide")
    p.add_argument("--verify-online", action="store_true", help="baja cada ficha y comprueba peso y cita (lento)")
    p.add_argument("--urban-os", help="ejecutable para validar")
    p.add_argument("--no-validate", action="store_true")
    args = p.parse_args(argv)
    try:
        config = load(args.config)
    except (SuministrosError, KeyError, json.JSONDecodeError) as err:
        sys.exit(f"ERROR: {err}")
    if args.verify_online:
        verify_online(config)
    if args.check:
        with tempfile.TemporaryDirectory() as tmp:
            build(tmp, config)
            stale = [n for n in FILES if not (args.out / n).exists()
                     or (args.out / n).read_bytes() != (Path(tmp) / n).read_bytes()]
        if stale:
            sys.exit(f"ERROR: {args.out} está desactualizado ({', '.join(stale)}); corre suministros.py sin --check")
        print(f"{args.out} está al día")
    else:
        build(args.out, config)
        print(f"{len(config['articulos'])} artículos -> {args.out / 'suministros.csv'}")
    if not args.no_validate:
        validate_with_engine(args.out, args.urban_os)
    return 0


if __name__ == "__main__":
    sys.exit(main())
