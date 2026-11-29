## Algoritmo

<!-- Nombre registrado (p. ej. dijkstra) y módulo. Una sola rama/PR por algoritmo: feature/<algoritmo>. -->

- **Algoritmo:** 
- **Módulo:** 
- **Issue / tarea:** 

## Qué cambia

<!-- Resumen breve: estructuras nuevas, archivos tocados, decisiones de diseño. -->

## Complejidad

| | Cota | Justificación |
|---|---|---|
| Tiempo | O( ) | <!-- por qué: operaciones dominantes, cuántas veces ocurren --> |
| Espacio | O( ) | <!-- qué estructuras ocupan memoria y de qué tamaño --> |

<!-- Si la complejidad difiere de la declarada en el registro, actualiza time_complexity/space_complexity. -->

## Cómo se probó

<!-- Pruebas nuevas en tests/modules/<modulo>/, casos borde cubiertos, comandos ejecutados. -->

```sh
ctest --test-dir build/release --output-on-failure
```

## Evidencia de tiempos

<!-- Corridas en Release. Pega la salida de urban_os run y adjunta las filas de output/benchmarks.csv.
     Indica la máquina (CPU, RAM, SO). Los datos de data/fixtures son SINTÉTICOS: no cuentan como evidencia. -->

```sh
urban_os run <algoritmo> --input <dir> --param ... --repeat 10 --warmup 2
```

| Dataset | n | m | Mediana (ms) | Mín (ms) | Máx (ms) | Memoria est. (bytes) |
|---|---|---|---|---|---|---|
| | | | | | | |

## Checklist

- [ ] El algoritmo y sus estructuras están implementados por mí (sin STL para lo que el reto pide implementar).
- [ ] Pruebas nuevas en `tests/modules/<modulo>/` (casos normales, borde y errores).
- [ ] Sin datos hardcodeados: todo se lee de archivos o parámetros.
- [ ] `AlgorithmOutput` completo: `input_size`, `estimated_bytes`, `solution`, `summary` (y métricas obligatorias si aplica).
- [ ] Complejidad temporal y espacial justificada arriba y consistente con el registro.
- [ ] Sin advertencias del compilador (`-Wall -Wextra -Wpedantic` / `/W4`).
- [ ] `python scripts/format.py --check` pasa.
- [ ] CI en verde (los 5 jobs).
- [ ] Commits semánticos (`feat:`, `fix:`, `test:`, ...).
- [ ] Solo toqué archivos de mi módulo (y docs si aplica).
