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

## DSLIB (proyectos de obra → `dag.csv`)

- **Fuente:** base empírica DSLIB/PSLIB de proyectos reales,
  [repositorio en GitHub](https://github.com/MarioVanhoucke/DSLIB-Dynamic-Scheduling-Empirical-Project-Library),
  release `DSLIB_v3.4`. Cita obligatoria según su README: Batselier, J. y
  Vanhoucke, M. (2015), International Journal of Project Management 33(3),
  697–710, doi:10.1016/j.ijproman.2014.09.004.
- **Licencia:** el repositorio **no declara licencia**. Por eso no se versiona
  nada de DSLIB, ni los derivados.
- **Descarga:** `python -I scripts/data/dslib_dag.py download` lee el zip del
  release por rangos HTTP y guarda solo los Excel de los proyectos de
  `scripts/data/dslib_projects.json` en `data/raw/dslib/DSLIB_v3.4/`, con
  `download.json` (URL, fecha, bytes y SHA-256). Son unos 0.8 MB de 137 MB.
  DSLIB borra el release anterior cuando publica uno nuevo: si la URL deja de
  existir, hay que actualizar la etiqueta en el JSON y revisar las cifras.

## Suministros (catálogo IFRC/ICRC)

`suministros.csv` no tiene descarga cruda: `scripts/data/suministros.json` guarda, por ficha del
catálogo, la URL, el peso, las personas y la cita literal, y `scripts/data/suministros.py` genera
`data/suministros/`. Ver `data/README.md`.
