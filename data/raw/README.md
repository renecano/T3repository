# data/raw — descargas originales (NO se versionan)

Aquí van los archivos **tal como se descargan** de las fuentes públicas, antes de
convertirlos a los esquemas de [`docs/data-contracts.md`](../../docs/data-contracts.md).
Git ignora todo en esta carpeta excepto este README y `.gitkeep`.

Regla: nunca se edita un archivo crudo a mano. Toda transformación se hace con un
script en `scripts/` para que sea reproducible, y el resultado va a `data/large/`
(si es grande) o a un directorio de datos versionable (si pesa menos de 5 MB).

## OpenStreetMap (red vial → `nodos.csv`, `calles.csv`)

- **Fuente:** OpenStreetMap vía [Overpass API](https://overpass-api.de/) o un
  extracto de [Geofabrik](https://download.geofabrik.de/north-america/mexico.html).
- **Licencia:** ODbL 1.0. Atribución obligatoria: *© OpenStreetMap contributors*.
- **Descarga y conversión:** `scripts/data/osm_ingest.py` (ver
  [`data/README.md`](../README.md#openstreetmap--scriptsdataosm_ingestpy)). La descarga
  queda en `data/raw/osm/<área>/map.osm` con `download.json` (consulta, rectángulo,
  fecha, `osm_base`, tamaño y SHA-256).

## INEGI DENUE (estaciones → `estaciones.csv`)

- **Fuente:** [DENUE, descarga masiva](https://www.inegi.org.mx/app/descarga/) o
  [API del DENUE](https://www.inegi.org.mx/servicios/api_denue.html) (requiere token).
- **Licencia:** Términos de libre uso de la información del INEGI. Hay que citar la fuente.
- **Filtrado:** por municipio (Toluca, Estado de México) y por la clase de
  actividad SCIAN de los servicios de emergencia que use el equipo (bomberos,
  hospitales, seguridad pública). Data & QA documenta los códigos exactos.
- **Codificación:** los CSV del DENUE pueden venir en Latin-1. Hay que
  convertirlos a UTF-8: el cargador rechaza texto que no sea UTF-8 válido.

## Obras públicas (dependencias → `dag.csv`)

- Tabla original (tarea, duración en días, predecesoras): se guarda aquí tal
  como se obtenga, con su fuente.
- Un script de `scripts/` la convierte a aristas según la regla de
  `docs/data-contracts.md` (inicio/fin de cada tarea, `INICIO` y `FIN`).

## Otros datos pendientes

`suministros.csv`, `matriz_tsp.csv` y `colonias.csv` (con frecuencias) no tienen
una fuente pública definida todavía. Mientras tanto existen versiones
**sintéticas** solo para pruebas en `data/fixtures/`.
