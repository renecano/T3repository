# data/large — datasets derivados grandes (NO se versionan)

Aquí van los CSV **ya convertidos** a los esquemas de
[`docs/data-contracts.md`](../../docs/data-contracts.md) que pesan demasiado para
git (más de 5 MB), por ejemplo la red vial completa de Toluca extraída de
OpenStreetMap. Git ignora todo en esta carpeta excepto este README y `.gitkeep`.

Organización sugerida, un directorio por dataset (así funciona `--input`):

```
data/large/
  toluca_osm_2026-11/
    nodos.csv
    calles.csv
    SOURCE.md     <- fuente, fecha, rectángulo, comando y versión del script
```

Uso:

```sh
urban_os validate --input data/large/toluca_osm_2026-11
urban_os run dijkstra --input data/large/toluca_osm_2026-11 --param origin=<id> --param destination=<id> --repeat 10 --warmup 2
```

Cómo obtener los archivos: ver [`data/raw/README.md`](../raw/README.md). Cada
dataset se regenera con un script de `scripts/`; nunca se edita a mano.

Memoria: la ingesta es por streaming (línea por línea), así que leer el CSV no
carga el archivo completo. Lo que sí ocupa RAM son los registros validados y las
estructuras de cada algoritmo; cada módulo reporta su estimación en
`estimated_bytes`.
