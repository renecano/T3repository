# SOURCE — colonias `demo`

Generado por `scripts/data/colonias.py`; no se edita a mano.

Colonias cuya mediana de coordenadas de establecimientos cae dentro del área de la red de demo de OSM (osm_areas.json). Tamaño mediano para la demo.

## Fuente y licencia

- **Fuente: INEGI, Directorio Estadístico Nacional de Unidades Económicas (DENUE) 11_2026** (actualización 2026-11-25), columna `NOMB_ASENT`.
- Licencia: Términos de Libre Uso de la Información del INEGI
  (<https://www.inegi.org.mx/inegi/terminos.html>).
- Transformación del equipo T3, no de INEGI ni una postura oficial de INEGI.

**`Frecuencia` = número de establecimientos del DENUE en la colonia.** Es un proxy de
demanda, **no** son incidentes ni búsquedas reales.

## Archivos de entrada

| Archivo | Bytes | SHA-256 |
|---|---:|---|
| `denue_15_1_csv.zip` | 54113828 | `68a11e972d19dfd8bb86daf71af32dbb3fdd5a02cfd40227dc91bcac634c112f` |
| `denue_15_2_csv.zip` | 32313116 | `e0f89f8377988e8d1243e037c064ac6ce2398d7648755a9435670a2c204ba2db` |

## Reglas

1. Nombre: espacios colapsados y mayúsculas; se conservan los acentos.
2. Se excluyen los nombres de relleno ['NINGUNO'] y los que son solo dígitos.
3. Dentro de un municipio, las variantes que solo difieren en acentos se fusionan en la grafía
   con más establecimientos y se suman (tabla abajo).
4. Clave `Colonia (Municipio)`.
5. Orden por bytes UTF-8 de la clave (el de `optimal_bst`).
6. Solo colonias cuya mediana de coordenadas cae en el rectángulo `toluca_metepec_demo` de `osm_areas.json`.

## Conteos

| Medida | Valor |
|---|---:|
| establecimientos con nombre de relleno '2' en Toluca (excluidos) | 4 |
| establecimientos con nombre de relleno 'NINGUNO' en Metepec (excluidos) | 4 |
| establecimientos con nombre de relleno 'NINGUNO' en Toluca (excluidos) | 28 |
| establecimientos en Metepec | 14448 |
| establecimientos en Toluca | 57209 |
| filas leídas | 821567 |
| variantes por acentos fusionadas (grupos, en todo Toluca y Metepec) | 26 |
| colonias en este conjunto | 352 |
| colonias de Metepec | 155 |
| colonias de Toluca | 197 |
| frecuencia mínima / mediana / máxima | 1 / 6 / 2028 |

## Variantes fusionadas (todo Toluca y Metepec)

| Municipio | Grafía que queda (establecimientos) | Variantes fusionadas (establecimientos) |
|---|---|---|
| Metepec | DEL ESPIRITU SANTO (145) | DEL ESPÍRITU SANTO (1) |
| Metepec | EL HIPICO (95) | EL HÍPICO (2) |
| Metepec | RESIDENCIAL LAS AMERICAS (3) | RESIDENCIAL LAS AMÉRICAS (1) |
| Metepec | SAN JERONIMO CHICAHUALCO (1203) | SAN JERÓNIMO CHICAHUALCO (3) |
| Metepec | SAN SEBASTIAN (141) | SAN SEBASTIÁN (1) |
| Toluca | AMÉRICAS (317) | AMERICAS (4) |
| Toluca | BARRIO DE JESUS (13) | BARRIO DE JESÚS (1) |
| Toluca | BENITO JUÁREZ (176) | BENITO JUAREZ (1) |
| Toluca | CIPRÉS (14) | CIPRES (5) |
| Toluca | CUAUHTÉMOC (332) | CUAUHTEMOC (7) |
| Toluca | EL SEMINARIO 1A SECCIÓN (47) | EL SEMINARIO 1A SECCION (1) |
| Toluca | LOS ÁNGELES (186) | LOS ANGELES (2) |
| Toluca | LÁZARO CÁRDENAS (78) | LAZARO CARDENAS (1) |
| Toluca | MORELOS 1A SECCIÓN (276) | MORELOS 1A SECCION (1) |
| Toluca | MORELOS PRIMERA SECCIÓN (345) | MORELOS PRIMERA SECCION (1) |
| Toluca | NIÑOS HEROES (243) | NINOS HEROES (1) |
| Toluca | NUEVA OXTOTITLAN (134) | NUEVA OXTOTITLÁN (1) |
| Toluca | SALVADOR SÁNCHEZ COLÍN (157) | SALVADOR SANCHEZ COLIN (4) |
| Toluca | SAN LORENZO TEPALTITLÁN CENTRO (117) | SAN LORENZO TEPALTITLAN CENTRO (3) |
| Toluca | SAN MATEO OXTOTITLAN (634) | SAN MATEO OXTOTITLÁN (2) |
| Toluca | SAN NICOLAS TOLENTINO (406) | SAN NICOLÁS TOLENTINO (4) |
| Toluca | SAN SEBASTIAN (20) | SAN SEBASTIÁN (2) |
| Toluca | SANTA ANA TLAPALTITLAN (2022) | SANTA ANA TLAPALTITLÁN (6) |
| Toluca | SANTA MARÍA DE LAS ROSAS (198) | SANTA MARIA DE LAS ROSAS (2) |
| Toluca | SOR JUANA INÉS DE LA CRUZ (153) | SOR JUANA INES DE LA CRUZ (2) |
| Toluca | VÉRTICE (101) | VERTICE (7) |

## Generación

- Comando: `python -I scripts/data/colonias.py --urban-os build/release/bin/urban_os.exe`
- Script: commit base `ae817e4`, SHA-256 de `colonias.py` `bea47e57aee9ba19`, de `colonias.json` `ebead583c40842ce`
