"""Lector mínimo de .xlsx con la biblioteca estándar (zip + XML), solo para leer celdas.

Lo usan los scripts de datos para no depender de openpyxl. Devuelve el texto de cada
celda tal como está guardado (cadenas compartidas, en línea o el valor crudo de números
y fechas); no evalúa fórmulas ni aplica formatos.
"""

import re
import zipfile
import xml.etree.ElementTree as ET

NS = {"m": "http://schemas.openxmlformats.org/spreadsheetml/2006/main",
      "r": "http://schemas.openxmlformats.org/officeDocument/2006/relationships"}
_COLUMN = re.compile(r"[A-Z]+")


def _shared_strings(archive):
    if "xl/sharedStrings.xml" not in archive.namelist():
        return []
    root = ET.fromstring(archive.read("xl/sharedStrings.xml"))
    return ["".join(t.text or "" for t in si.iter("{%s}t" % NS["m"])) for si in root.findall("m:si", NS)]


def sheet_names(path):
    with zipfile.ZipFile(path) as archive:
        workbook = ET.fromstring(archive.read("xl/workbook.xml"))
        return [s.get("name") for s in workbook.find("m:sheets", NS)]


def read_sheet(path, name):
    """Filas de la hoja `name` como diccionarios {columna: texto}; las celdas vacías no aparecen."""
    with zipfile.ZipFile(path) as archive:
        shared = _shared_strings(archive)
        workbook = ET.fromstring(archive.read("xl/workbook.xml"))
        rels = ET.fromstring(archive.read("xl/_rels/workbook.xml.rels"))
        target = {r.get("Id"): r.get("Target") for r in rels}
        for sheet in workbook.find("m:sheets", NS):
            if sheet.get("name") != name:
                continue
            part = target[sheet.get("{%s}id" % NS["r"])].lstrip("/")
            part = part if part.startswith("xl/") else "xl/" + part
            rows = []
            for row in ET.fromstring(archive.read(part)).iter("{%s}row" % NS["m"]):
                cells = {}
                for c in row.findall("m:c", NS):
                    column = _COLUMN.match(c.get("r")).group()
                    value = c.find("m:v", NS)
                    if c.get("t") == "s" and value is not None:
                        cells[column] = shared[int(value.text)]
                    elif c.get("t") == "inlineStr":
                        cells[column] = "".join(t.text or "" for t in c.iter("{%s}t" % NS["m"]))
                    elif value is not None and value.text is not None:
                        cells[column] = value.text
                rows.append(cells)
            return rows
    raise KeyError(f"{path}: no existe la hoja '{name}'")
