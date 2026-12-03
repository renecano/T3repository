# SOURCE — estaciones de emergencia del DENUE

Generado por `scripts/data/denue_ingest.py`; no se edita a mano.

## Fuente y licencia

- **Fuente: INEGI, Directorio Estadístico Nacional de Unidades Económicas (DENUE) 11_2026** (actualización 2026-11-25).
- Licencia: Términos de Libre Uso de la Información del INEGI http://www.inegi.org.mx/inegi/terminos.html.
- Este archivo es una **transformación del equipo T3**, no de INEGI: se eligieron
  establecimientos por municipio, clase SCIAN y (para bomberos) nombre, se convirtió
  el texto de Latin-1 a UTF-8, se normalizaron los espacios del nombre y se
  renombraron las columnas al contrato (`ID`, `Nombre`, `Tipo`, `Latitud`, `Longitud`).
  No representa una postura oficial de INEGI.

## Archivos de entrada

| Archivo | Bytes | SHA-256 |
|---|---:|---|
| `denue_15_1_csv.zip` | 54113828 | `68a11e972d19dfd8bb86daf71af32dbb3fdd5a02cfd40227dc91bcac634c112f` |
| `denue_15_2_csv.zip` | 32313116 | `e0f89f8377988e8d1243e037c064ac6ce2398d7648755a9435670a2c204ba2db` |

## Selección

Municipios: Toluca (15106), Metepec (15054).

| `Tipo` | Clases SCIAN | Además, el nombre contiene |
|---|---|---|
| `hospital` | 622111, 622112, 622211, 622212, 622311, 622312 | — |
| `ambulancia` | 621910 | — |
| `bomberos` | 931412 | bomber |

Códigos y fuentes: `data/README.md`, sección *INEGI DENUE*.

## Generación

- Comando: `python -I scripts/data/denue_ingest.py --urban-os build/release/bin/urban_os.exe`
- Script: commit base `9378367`, SHA-256 de `denue_ingest.py` `b9bdf89160f7659f`, de `denue_stations.json` `10c160e54cd44904`

## Conteos

| Regla | Conteo |
|---|---:|
| ambulancia: Metepec | 1 |
| ambulancia: Toluca | 2 |
| bomberos: Metepec | 2 |
| bomberos: Toluca | 3 |
| bomberos: clase 931412 sin bomber en el nombre (descartado) | 102 |
| establecimientos en Metepec | 14448 |
| establecimientos en Toluca | 57209 |
| estaciones que comparten coordenada con otra | 0 |
| filas leídas | 821567 |
| hospital: Metepec | 15 |
| hospital: Toluca | 47 |
