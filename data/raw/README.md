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

- **Fuente:** INEGI, Directorio Estadístico Nacional de Unidades Económicas
  (DENUE), [descarga masiva](https://www.inegi.org.mx/app/descarga/?ti=6). No
  requiere token.
- **Licencia:** [Términos de Libre Uso de la Información del
  INEGI](https://www.inegi.org.mx/inegi/terminos.html): hay que dar crédito a
  INEGI, avisar de las transformaciones y no alterar los metadatos al copiar.
- **Cómo se descarga (a mano, en el navegador):** en la página de descarga
  masiva, filtrar *Área geográfica: México* y *Formato: CSV* y bajar los archivos
  del DENUE del Estado de México. La edición 11/2026 viene en dos partes,
  `denue_15_1_csv.zip` y `denue_15_2_csv.zip`. Se guardan **sin descomprimir** en
  `data/raw/denue/`. La página arma la lista con JavaScript y protege la ruta de
  descarga, así que no se automatiza; la dirección antigua
  `…/contenidos/masiva/denue/denue_15_csv.zip` ya no existe.
- **Conversión:** `scripts/data/denue_ingest.py` (ver
  [`data/README.md`](../README.md#inegi-denue--scriptsdatadenue_ingestpy)). El
  CSV viene en Latin-1 y el script lo convierte a UTF-8.

## Obras públicas (dependencias → `dag.csv`)

- Tabla original (tarea, duración en días, predecesoras): se guarda aquí tal
  como se obtenga, con su fuente.
- Un script de `scripts/` la convierte a aristas según la regla de
  `docs/data-contracts.md` (inicio/fin de cada tarea, `INICIO` y `FIN`).

## Otros datos pendientes

`suministros.csv`, `matriz_tsp.csv` y `colonias.csv` (con frecuencias) no tienen
una fuente pública definida todavía. Mientras tanto existen versiones
**sintéticas** solo para pruebas en `data/fixtures/`.
