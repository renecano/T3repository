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
else()
    message(STATUS "Python 3 no encontrado: se omiten las pruebas qa.data.*")
endif()

# voronoi_locate sobre las estaciones de demo. Código 4 (stub) = Skipped; se activa
# solo cuando Core 2 implemente el algoritmo.
add_test(NAME qa.run.voronoi_locate_demo
    COMMAND urban_os run voronoi_locate --input data/demo --param lat=19.29 --param lon=-99.655
        --repeat 2 --no-export
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(qa.run.voronoi_locate_demo PROPERTIES SKIP_RETURN_CODE 4 TIMEOUT 60)

# Pruebas cruzadas: cada algoritmo implementado contra una referencia de fuerza
# bruta sobre grafos aleatorios con semilla fija.
urban_add_test(urban_qa_tests
    cross_check_test.cpp
)
