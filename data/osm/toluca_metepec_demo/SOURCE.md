# SOURCE — red vial de OpenStreetMap

Generado por `scripts/data/osm_ingest.py`; no se edita a mano.

## Fuente y licencia

- **Datos:** © OpenStreetMap contributors, disponibles bajo la Open Database
  License (ODbL) 1.0: <https://www.openstreetmap.org/copyright>.
- Estos CSV son una **base de datos derivada** de OpenStreetMap: se distribuyen
  bajo la misma ODbL 1.0 (no bajo la licencia MIT del código del repositorio).

## Descarga

- Instantánea de OSM (`osm_base`): 2026-12-02T23:52:02Z
- Descargado (UTC): 2026-12-02T23:53:16Z
- Servidor: https://overpass-api.de/api/interpreter
- Rectángulo (sur, oeste, norte, este): [19.245, -99.675, 19.305, -99.595]
- Archivo crudo: `map.osm`, 3856215 bytes, SHA-256 `66f803dcd56b30706fe49e851aa6b2ba73d6197e7e946c900f81a34a89952901`

Consulta de Overpass:

```
[out:xml][timeout:300];
way["highway"~"^(living_street|motorway|motorway_link|primary|primary_link|residential|secondary|secondary_link|tertiary|tertiary_link|trunk|trunk_link|unclassified)$"](19.245,-99.675,19.305,-99.595);
(._;>;);
out body;
```

## Generación

- Comando: `python -I scripts/data/osm_ingest.py build --area toluca_metepec_demo --urban-os build/release/bin/urban_os.exe`
- Script: commit base `16b9f7d`, SHA-256 de `osm_ingest.py` `4af4cd6d4214fa7b`, de `osm_capacity_table.json` `a4adab2172de1593`
- Reglas: cabecera de `scripts/data/osm_ingest.py`; tabla de capacidades y sus fuentes:
  `docs/data-contracts.md`, sección *capacities*.

## Resultado

| Archivo | Filas |
|---|---:|
| `nodos.csv` | 9543 |
| `calles.csv` | 12713 |
| `capacidades.csv` | 20072 |

Longitud total de los tramos: 964.0 km.

| `highway` | Tramos |
|---|---:|
| `living_street` | 80 |
| `primary` | 201 |
| `primary_link` | 26 |
| `residential` | 8984 |
| `secondary` | 2313 |
| `secondary_link` | 97 |
| `tertiary` | 460 |
| `tertiary_link` | 16 |
| `trunk` | 362 |
| `trunk_link` | 116 |
| `unclassified` | 58 |

## Conteos de cada regla

| Regla | Conteo |
|---|---:|
| capacidad: living_street valor de la tabla | 80 |
| capacidad: primary valor de la tabla | 201 |
| capacidad: primary_link valor de la tabla | 26 |
| capacidad: residential valor de la tabla | 8984 |
| capacidad: secondary valor de la tabla | 2313 |
| capacidad: secondary_link valor de la tabla | 97 |
| capacidad: tertiary valor de la tabla | 460 |
| capacidad: tertiary_link valor de la tabla | 16 |
| capacidad: trunk con fórmula de maxspeed | 56 |
| capacidad: trunk con semáforo -> fila primary | 20 |
| capacidad: trunk valor de la tabla | 286 |
| capacidad: trunk_link valor de la tabla | 116 |
| capacidad: unclassified valor de la tabla | 58 |
| carriles: lanes (vía de un sentido) | 3893 |
| carriles: lanes / 2 (doble sentido) | 1722 |
| carriles: lanes:forward/backward | 149 |
| carriles: valor por defecto del tipo de vía | 14308 |
| componentes débilmente conexas | 22 |
| sentido: implícito: junction=roundabout | 12 |
| sentido: oneway=no | 2 |
| sentido: oneway=yes | 2778 |
| sentido: sin oneway (doble sentido) | 4010 |
| tramos fuera de la componente principal (descartados) | 85 |
| tramos partidos: paralelo a otro tramo | 4 |
| trunk: tramos con semáforo (fila primary, 855) | 20 |
| trunk: tramos sin semáforo (2 200 o fórmula de maxspeed) | 342 |
| vías descartadas: access=no | 2 |
| vías descartadas: access=private | 1034 |
| vías usadas | 6802 |
