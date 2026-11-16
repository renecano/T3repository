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
- **Consulta de ejemplo** (vialidades dentro de un rectángulo de Toluca;
  Data & QA debe fijar y documentar el rectángulo definitivo):

  ```
  [out:json][timeout:180];
  way["highway"~"^(motorway|trunk|primary|secondary|tertiary|unclassified|residential|living_street)(_link)?$"]
     (19.22,-99.75,19.35,-99.55);
  (._;>;);
  out body;
  ```

- **Conversión (pendiente, Data & QA):** script en `scripts/` que
  1. tome los nodos OSM usados por las vías como `nodos.csv` (ID de OSM de 64 bits),
  2. parta cada vía en tramos entre nodos consecutivos con distancia haversine en metros,
  3. traduzca `oneway=yes|-1` a `Es_Un_Sentido` (invirtiendo el tramo si es `-1`),
  4. registre fecha de descarga, rectángulo y versión del script.
- Capacidades para `capacidades.csv` (Módulo 3), **método decidido**: carriles
  por sentido (`lanes:forward`/`lanes:backward`, si no `lanes`, si no un valor por
  defecto por tipo de vía) × capacidad por carril según el tipo de `highway`, con
  valores de referencia del Highway Capacity Manual. El contrato completo y la
  tabla a llenar están en `docs/data-contracts.md`.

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
