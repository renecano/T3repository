#pragma once

// Detalles dependientes de la plataforma, aislados en un solo lugar:
// rutas UTF-8 (Windows usa UTF-16 internamente), marcas de tiempo UTC sin
// funciones no reentrantes (gmtime) y metadatos de la compilación que se
// anexan a cada resultado como evidencia reproducible.

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>

namespace urban::core {

// Todas las cadenas del motor son UTF-8. Estas funciones convierten a/desde
// std::filesystem::path sin depender de la página de códigos de Windows.
std::filesystem::path path_from_utf8(std::string_view utf8);
std::string path_to_utf8(const std::filesystem::path& path);

struct UtcTimestamp {
    std::string iso8601;  // 2026-11-16T20:53:07.123Z
    std::string compact;  // 20261116T205307123Z (apto para nombres de archivo)
};

UtcTimestamp format_utc(std::chrono::system_clock::time_point time);
UtcTimestamp utc_now();

struct BuildInfo {
    std::string version;     // versión del proyecto (CMake)
    std::string build_type;  // Release, Debug, RelWithDebInfo...
    std::string compiler;    // p. ej. "GCC 13.2.0" o "MSVC 194134123"
    std::string platform;    // windows, linux, macos
};

const BuildInfo& build_info();

}  // namespace urban::core
