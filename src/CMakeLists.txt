# --- urban_core: núcleo compartido (ingesta, JSON, tiempos, registro) -------
add_library(urban_core STATIC
    core/csv.cpp
    core/errors.cpp
    core/json_writer.cpp
    core/loaders.cpp
    core/memory_limit.cpp
    core/platform.cpp
    core/records.cpp
    core/registry.cpp
    core/result.cpp
    core/text.cpp
    core/timer.cpp
)
add_library(urban::core ALIAS urban_core)
target_include_directories(urban_core PUBLIC "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(urban_core PUBLIC urban::project_options)
# Metadatos de la compilación que viajan a cada resultado JSON como evidencia.
target_compile_definitions(urban_core PRIVATE
    URBAN_VERSION="${PROJECT_VERSION}"
    URBAN_BUILD_TYPE="$<CONFIG>")

# --- urban_modules: algoritmos (cada módulo agrega sus fuentes) -------------
# Cada carpeta de módulo tiene su propio CMakeLists.txt con target_sources().
# Agregar un algoritmo = tocar solo la carpeta de su módulo.
add_library(urban_modules STATIC modules/register_all.cpp)
add_library(urban::modules ALIAS urban_modules)
target_link_libraries(urban_modules PUBLIC urban::core)

add_subdirectory(modules/graph)
add_subdirectory(modules/routing)
add_subdirectory(modules/infrastructure)
add_subdirectory(modules/logistics)
add_subdirectory(modules/sectorization)

# --- urban_cli: lógica de la interfaz (biblioteca para poder probarla) ------
add_library(urban_cli STATIC
    cli/app.cpp
    cli/args.cpp
    cli/menu.cpp
    cli/runner.cpp
)
add_library(urban::cli ALIAS urban_cli)
target_include_directories(urban_cli PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(urban_cli PUBLIC urban::modules)

# --- urban_os: ejecutable ----------------------------------------------------
add_executable(urban_os cli/main.cpp)
target_link_libraries(urban_os PRIVATE urban::cli)
if(WIN32)
    # CommandLineToArgvW (argumentos en UTF-8 aunque la ruta tenga acentos).
    target_link_libraries(urban_os PRIVATE shell32)
endif()
