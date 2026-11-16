# Pruebas: GoogleTest (única dependencia externa, solo para pruebas).
include(FetchContent)

# Extrae con la fecha de descarga (evita reconstrucciones espurias, CMake >= 3.24).
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
)
# MSVC: usa el mismo runtime (/MD) que el proyecto.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

# --- Función común para cualquier ejecutable de pruebas ---------------------
# urban_add_test(<nombre> <fuentes...>)
#   - enlaza el CLI, módulos y núcleo, más GoogleTest
#   - URBAN_SOURCE_DIR apunta a la raíz del repo (para leer data/ en pruebas)
function(urban_add_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE urban::cli GTest::gtest_main)
    target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_compile_definitions(${name} PRIVATE URBAN_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    gtest_discover_tests(${name}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        DISCOVERY_MODE PRE_TEST
        PROPERTIES TIMEOUT 60)
endfunction()

# --- Núcleo ------------------------------------------------------------------
urban_add_test(urban_core_tests
    core/csv_reader_test.cpp
    core/errors_test.cpp
    core/json_writer_test.cpp
    core/loaders_test.cpp
    core/platform_test.cpp
    core/registry_test.cpp
    core/result_test.cpp
    core/text_test.cpp
    core/timer_test.cpp
)

# --- CLI ---------------------------------------------------------------------
urban_add_test(urban_cli_tests
    cli/app_test.cpp
    cli/args_test.cpp
    cli/menu_test.cpp
    cli/runner_test.cpp
)

# --- Módulos -----------------------------------------------------------------
# Cada carpeta tests/modules/<modulo>/ con su propio CMakeLists.txt se agrega
# sola (ver tests/modules/README.md). Así cada ingeniero toca solo su carpeta.
file(GLOB _urban_module_test_dirs LIST_DIRECTORIES true "${CMAKE_CURRENT_SOURCE_DIR}/modules/*")
foreach(_dir IN LISTS _urban_module_test_dirs)
    if(IS_DIRECTORY "${_dir}" AND EXISTS "${_dir}/CMakeLists.txt")
        add_subdirectory("${_dir}")
    endif()
endforeach()

# --- Humo del ejecutable (procesos reales) ----------------------------------
# Códigos: 0 = ok, 4 = no implementado -> la prueba se marca como SKIPPED
# (visible en ctest) en lugar de fallar mientras el algoritmo sea un stub.
add_test(NAME cli.smoke.help COMMAND urban_os help)
set_tests_properties(cli.smoke.help PROPERTIES PASS_REGULAR_EXPRESSION "Uso:")

add_test(NAME cli.smoke.list COMMAND urban_os list)
set_tests_properties(cli.smoke.list PROPERTIES
    PASS_REGULAR_EXPRESSION "Algoritmos registrados: 8")

add_test(NAME cli.smoke.validate_sample COMMAND urban_os validate --input data/sample
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

add_test(NAME cli.smoke.validate_fixtures COMMAND urban_os validate --input data/fixtures
    --file nodes=data/sample/nodos.csv WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

add_test(NAME cli.smoke.unknown_algorithm COMMAND urban_os run no_existe --no-export)
set_tests_properties(cli.smoke.unknown_algorithm PROPERTIES WILL_FAIL TRUE)

add_test(NAME cli.smoke.missing_file
    COMMAND urban_os run knapsack_01 --input data/sample --param capacity=10 --no-export
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(cli.smoke.missing_file PROPERTIES
    PASS_REGULAR_EXPRESSION "archivo faltante")

# Una corrida por algoritmo registrado, con los datos que su contrato requiere.
function(urban_add_run_smoke algorithm)
    add_test(NAME cli.run.${algorithm}
        COMMAND urban_os run ${algorithm} ${ARGN} --repeat 2 --no-export
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    set_tests_properties(cli.run.${algorithm} PROPERTIES SKIP_RETURN_CODE 4)
endfunction()

urban_add_run_smoke(dijkstra --input data/sample --param origin=1 --param destination=5)
urban_add_run_smoke(dag_shortest_path --input data/fixtures --param source=1)
urban_add_run_smoke(kruskal --input data/sample)
urban_add_run_smoke(max_flow_edmonds_karp --input data/sample
    --file capacities=data/fixtures/capacidades.csv --param source=1 --param sink=9)
urban_add_run_smoke(knapsack_01 --input data/fixtures --param capacity=50)
urban_add_run_smoke(tsp_branch_and_bound --input data/fixtures)
urban_add_run_smoke(voronoi_locate --input data/fixtures --param lat=19.29 --param lon=-99.655)
urban_add_run_smoke(optimal_bst --input data/fixtures)
