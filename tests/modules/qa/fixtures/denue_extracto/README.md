# Extracto del DENUE para pruebas

`denue_extracto_csv.zip` tiene la misma estructura que la descarga masiva de
INEGI (`conjunto_de_datos/`, `metadatos/`, `diccionario_de_datos/`) con 21
filas reales del DENUE 11/2026 del Estado de México, en Latin-1 como el
original. Los metadatos y el diccionario se copian sin modificar.

**Fuente: INEGI, Directorio Estadístico Nacional de Unidades Económicas (DENUE)
11_2026**, bajo los [Términos de Libre Uso de la Información del
INEGI](https://www.inegi.org.mx/inegi/terminos.html). Es un extracto hecho por
el equipo T3 para probar `scripts/data/denue_ingest.py`, no un producto de INEGI.

Filas elegidas (por `ID` del DENUE) para cubrir cada regla:

| Caso | IDs |
|---|---|
| Bomberos (931412 con "bomber" en el nombre) | 8683866, 2498804, 2519325, 11143186, 9795402 |
| 931412 sin "bomber" (se descartan) | 2394164, 2511346, 2398628 |
| "bomber" en el nombre con otra clase (se descartan) | 9790607, 7313936, 11531819 |
| Hospitales (uno con ñ) | 2440396, 8747774, 8761427, 2435888 |
| Ambulancias | 6871870 |
| Hospital y ambulancia de otro municipio (se descartan) | 7075520, 10073834 |
| Otras actividades (se descartan) | 9730915, 10494785, 7109481 |
