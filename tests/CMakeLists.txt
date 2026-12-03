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
    core/memory_limit_test.cpp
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

# --- Tope de memoria ---------------------------------------------------------
# Ejecutable aparte (no GoogleTest): aplica un tope REAL de 256 MB a su propio
# proceso, rebasa el tope a propósito y verifica el código 7 y el registro en el
# Result. También repite una solución de 160 MB bajo el tope de 256 MB: pasa solo
# si el runner libera la solución anterior antes de cada corrida.
# 77 = se omite (sanitizers o macOS, donde el tope se desactiva por diseño).
add_executable(urban_memory_guard_probe cli/memory_guard_probe.cpp)
target_link_libraries(urban_memory_guard_probe PRIVATE urban::cli)
target_compile_definitions(urban_memory_guard_probe PRIVATE URBAN_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME cli.memory_guard.out_of_memory COMMAND urban_memory_guard_probe)
set_tests_properties(cli.memory_guard.out_of_memory PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

# El ejecutable real informa el tope que aplicó (flag, variable de entorno, 0).
if(URBAN_SANITIZERS OR APPLE)
    set(_urban_flag_regex "Tope memoria: +sin tope")
    set(_urban_env_regex "Tope memoria: +sin tope")
else()
    set(_urban_flag_regex "Tope memoria: +256 MB \\(--max-memory-mb\\)")
    set(_urban_env_regex "Tope memoria: +300 MB \\(URBAN_OS_MAX_MEMORY_MB\\)")
endif()
add_test(NAME cli.memory_guard.flag
    COMMAND urban_os run dijkstra --max-memory-mb 256 --param origin=1 --param destination=5
        --repeat 1 --no-export
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(cli.memory_guard.flag PROPERTIES PASS_REGULAR_EXPRESSION "${_urban_flag_regex}")

add_test(NAME cli.memory_guard.env
    COMMAND urban_os run dijkstra --param origin=1 --param destination=5 --repeat 1 --no-export
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(cli.memory_guard.env PROPERTIES
    ENVIRONMENT "URBAN_OS_MAX_MEMORY_MB=300"
    PASS_REGULAR_EXPRESSION "${_urban_env_regex}")

add_test(NAME cli.memory_guard.disabled
    COMMAND urban_os run dijkstra --max-memory-mb 0 --param origin=1 --param destination=5
        --repeat 1 --no-export
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(cli.memory_guard.disabled PROPERTIES
    PASS_REGULAR_EXPRESSION "Tope memoria: +sin tope")

# Valor inválido en la variable de entorno: uso incorrecto (código 2), nunca se ignora.
add_test(NAME cli.memory_guard.invalid_env
    COMMAND urban_os run dijkstra --param origin=1 --param destination=5 --no-export
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_tests_properties(cli.memory_guard.invalid_env PROPERTIES
    ENVIRONMENT "URBAN_OS_MAX_MEMORY_MB=mucho"
    WILL_FAIL TRUE)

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

# --- Demo de integración (scripts/demo.py --check) --------------------------
# Corre el binario recién compilado con los escenarios de scripts/demo_scenarios.json:
# cada algoritmo implementado sale con 0 y su resultado esperado, cada stub con 4,
# y cada caso inválido con su código. Las salidas van a la carpeta de build.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME demo.integration_check
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/scripts/demo.py" --check
            --bin "$<TARGET_FILE:urban_os>" --out "${CMAKE_CURRENT_BINARY_DIR}/demo_output")
    set_tests_properties(demo.integration_check PROPERTIES TIMEOUT 300)

    # Los puntos de la demo (nodos y coordenadas) salen de coordenadas citables con la regla de
    # scripts/demo_points.py, no se eligen a mano.
    add_test(NAME demo.points_rule
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/scripts/demo_points.py" --check)
    set_tests_properties(demo.points_rule PROPERTIES TIMEOUT 120)
else()
    message(STATUS "Python 3 no encontrado: se omite demo.integration_check")
endif()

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
