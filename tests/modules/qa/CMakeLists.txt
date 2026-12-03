# Pruebas de Data & QA (Alberto Guillen). tests/CMakeLists.txt agrega esta carpeta sola.

# Contrato de datos: lo que generan los scripts de scripts/data/ debe pasar
# `urban_os validate` (los mismos cargadores del motor). Sin Python se omite.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME qa.data.synthetic_passes_contract
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/scripts/data/generate_synthetic.py"
            --n 1000 --seed 42 --out "${CMAKE_CURRENT_BINARY_DIR}/synthetic_n1000"
            --urban-os "$<TARGET_FILE:urban_os>")
    set_tests_properties(qa.data.synthetic_passes_contract PROPERTIES TIMEOUT 120)

    # data/demo/estaciones.csv versionado == lo que deriva el script de data/sample/nodos.csv.
    add_test(NAME qa.data.demo_stations_up_to_date
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/scripts/data/make_demo_stations.py"
            --check --urban-os "$<TARGET_FILE:urban_os>")
    set_tests_properties(qa.data.demo_stations_up_to_date PROPERTIES TIMEOUT 60)

    # scripts/bench.py de punta a punta con tamaños mínimos (sin gráficas ni matplotlib),
    # en carpetas con acentos: en Windows argv llega en la página ANSI si no se convierte.
    add_test(NAME qa.bench.smoke
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/scripts/bench.py"
            --skip-build --bin-dir "$<TARGET_FILE_DIR:urban_os>" --max-n 1000 --tsp-max 10
            --repeat 1 --no-plots --out "${CMAKE_CURRENT_BINARY_DIR}/bench_smoke_estrés_ñ"
            --data-dir "${CMAKE_CURRENT_BINARY_DIR}/bench_smoke_datos_estrés_ñ")
    set_tests_properties(qa.bench.smoke PROPERTIES TIMEOUT 120)

    # scripts/bench.py --real: tablas generadas, marcadores y pares origen-destino, con filas
    # escritas a mano (sin datos grandes ni matplotlib).
    add_test(NAME qa.bench.real_unit
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/bench_real_test.py")
    set_tests_properties(qa.bench.real_unit PROPERTIES TIMEOUT 60)

    # scripts/data/osm_ingest.py: reglas con XML escritos a mano y un extracto real de OSM
    # (fixtures/osm_centro_toluca, ODbL) de punta a punta con `urban_os validate`. También
    # falla si osm_capacity_table.json deja de coincidir con docs/data-contracts.md.
    add_test(NAME qa.data.osm_ingest_unit
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/osm_ingest_test.py"
            --urban-os "$<TARGET_FILE:urban_os>")
    set_tests_properties(qa.data.osm_ingest_unit PROPERTIES TIMEOUT 120)

    # scripts/data/denue_ingest.py: extracto real del DENUE (fixtures/denue_extracto, 21 filas)
    # y casos escritos a mano; la salida pasa `urban_os validate`.
    add_test(NAME qa.data.denue_ingest_unit
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/denue_ingest_test.py"
            --urban-os "$<TARGET_FILE:urban_os>")
    set_tests_properties(qa.data.denue_ingest_unit PROPERTIES TIMEOUT 120)

    # scripts/data/tsp_matrix.py: red sintética escrita a mano, regeneración idéntica de
    # data/tsp, cada par igual a `urban_os run dijkstra` y el TSP igual al óptimo exacto
    # (Held–Karp con 14 puntos; fuerza bruta con un recorte de 10).
    add_test(NAME qa.data.tsp_matrix_unit
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tsp_matrix_test.py"
            --urban-os "$<TARGET_FILE:urban_os>")
    set_tests_properties(qa.data.tsp_matrix_unit PROPERTIES TIMEOUT 600)

    # scripts/data/colonias.py: reglas con casos escritos a mano, extracto real del DENUE y
    # optimal_bst sobre la demo real contra una programación dinámica O(n³) independiente.
    add_test(NAME qa.data.colonias_unit
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/colonias_test.py"
            --urban-os "$<TARGET_FILE:urban_os>")
    set_tests_properties(qa.data.colonias_unit PROPERTIES TIMEOUT 300)

    # scripts/data/dslib_dag.py: Excel sintéticos (DSLIB no tiene licencia; no se versiona ni un
    # extracto) y camino crítico del motor igual al calculado a mano. Si DSLIB está descargado
    # en data/raw/dslib, también los dos proyectos reales; si no, esa parte se omite.
    add_test(NAME qa.data.dslib_dag_unit
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/dslib_dag_test.py"
            --urban-os "$<TARGET_FILE:urban_os>")
    set_tests_properties(qa.data.dslib_dag_unit PROPERTIES TIMEOUT 300)

    # scripts/data/suministros.py: reglas con tablas escritas a mano, data/suministros al día
    # con suministros.json y knapsack_01 sobre el catálogo real contra una DP independiente.
    add_test(NAME qa.data.suministros_unit
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/suministros_test.py"
            --urban-os "$<TARGET_FILE:urban_os>")
    set_tests_properties(qa.data.suministros_unit PROPERTIES TIMEOUT 120)
else()
    message(STATUS "Python 3 no encontrado: se omiten las pruebas qa.data.*")
endif()

# La red vial de OSM versionada (data/osm/) cumple el contrato con el motor real.
add_test(NAME qa.data.osm_demo_valid
    COMMAND urban_os validate --input data/osm/toluca_metepec_demo
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(qa.data.osm_demo_valid PROPERTIES TIMEOUT 60)

# Estaciones reales del DENUE (data/denue/): contrato y voronoi_locate sobre ellas.
add_test(NAME qa.data.denue_stations_valid
    COMMAND urban_os validate --input data/denue/toluca_metepec
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(qa.data.denue_stations_valid PROPERTIES TIMEOUT 60)
add_test(NAME qa.run.voronoi_locate_denue
    COMMAND urban_os run voronoi_locate --input data/denue/toluca_metepec --param lat=19.2925
        --param lon=-99.6569 --repeat 2 --no-export
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(qa.run.voronoi_locate_denue PROPERTIES TIMEOUT 60)

# Matriz del TSP real (data/tsp/): contrato.
add_test(NAME qa.data.tsp_matrix_valid
    COMMAND urban_os validate --input data/tsp/hospitales_publicos_toluca
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(qa.data.tsp_matrix_valid PROPERTIES TIMEOUT 60)

# Colonias reales del DENUE (data/colonias/): contrato de los dos conjuntos.
foreach(colonias_set demo toluca_metepec)
    add_test(NAME qa.data.colonias_${colonias_set}_valid
        COMMAND urban_os validate --input data/colonias/${colonias_set}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    set_tests_properties(qa.data.colonias_${colonias_set}_valid PROPERTIES TIMEOUT 60)
endforeach()

# voronoi_locate sobre las estaciones de demo. SKIP_RETURN_CODE 4 quedó de cuando era
# stub; ya está implementado y la prueba corre siempre.
add_test(NAME qa.run.voronoi_locate_demo
    COMMAND urban_os run voronoi_locate --input data/demo --param lat=19.29 --param lon=-99.655
        --repeat 2 --no-export
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(qa.run.voronoi_locate_demo PROPERTIES SKIP_RETURN_CODE 4 TIMEOUT 60)

# Pruebas cruzadas: cada algoritmo implementado contra una referencia de fuerza
# bruta sobre grafos aleatorios con semilla fija.
urban_add_test(urban_qa_tests
    cross_check_test.cpp
    naive_dijkstra_test.cpp
    sectorization_cross_check_test.cpp
)

# Benchmark de Dijkstra con heap (motor) contra sin heap (naive_dijkstra.hpp, solo
# referencia de QA). No es prueba: lo corre scripts/bench.py.
add_executable(urban_qa_bench_dijkstra bench_dijkstra.cpp)
target_link_libraries(urban_qa_bench_dijkstra PRIVATE urban::cli)
if(WIN32)
    target_link_libraries(urban_qa_bench_dijkstra PRIVATE shell32)  # CommandLineToArgvW
endif()

# El benchmark con una ruta con acentos (copia de los datos del profesor en
# estrés_ñ_ω/): falla si argv o la ruta no se tratan como UTF-8 en Windows. La ω
# no existe en cp1252, así que también falla con MSVC si se pierde la conversión.
set(_qa_accented_dir "${CMAKE_CURRENT_BINARY_DIR}/estrés_ñ_ω")
file(COPY "${PROJECT_SOURCE_DIR}/data/sample/nodos.csv" "${PROJECT_SOURCE_DIR}/data/sample/calles.csv"
    DESTINATION "${_qa_accented_dir}")
add_test(NAME qa.bench.dijkstra_accented_path
    COMMAND urban_qa_bench_dijkstra --impl heap --input "${_qa_accented_dir}" --repeat 1 --warmup 0)
set_tests_properties(qa.bench.dijkstra_accented_path PROPERTIES
    PASS_REGULAR_EXPRESSION "^heap,16,22," TIMEOUT 60)
