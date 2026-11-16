cmake_minimum_required(VERSION 3.20)

project(UrbanOS
    VERSION 0.1.0
    DESCRIPTION "Urban OS: motor algoritmico de consola para una Smart City (TC2038)"
    LANGUAGES CXX)

# --- Estándar y opciones globales -------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Generadores de una sola configuración (Ninja, Makefiles): Release por defecto
# para que las mediciones de tiempo nunca salgan de un binario sin optimizar.
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Tipo de compilacion" FORCE)
endif()

option(URBAN_BUILD_TESTS "Compila las pruebas (GoogleTest via FetchContent)" ON)
option(URBAN_WARNINGS_AS_ERRORS "Trata las advertencias como errores (-Werror o /WX)" OFF)
option(URBAN_SANITIZERS "Compila con AddressSanitizer + UndefinedBehaviorSanitizer" OFF)

# Ejecutables en build/bin (o build/bin/<Config> con Visual Studio).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(UrbanOptions)

add_subdirectory(src)

if(URBAN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
