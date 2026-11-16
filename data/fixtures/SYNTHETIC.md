# DATOS SINTÉTICOS

Este archivo es un **marcador**: todo CSV que esté en este mismo directorio se
considera **sintético**. `urban_os` lo detecta y:

- marca el resultado JSON con `"synthetic": true`,
- escribe `synthetic=true` en `output/benchmarks.csv`,
- imprime un aviso en la consola.

Estos datos existen **solo para pruebas unitarias y de humo**. Nunca se deben
reportar como evidencia de resultados, tiempos o conclusiones del reto.

No borres este archivo mientras haya CSV sintéticos en la carpeta.
