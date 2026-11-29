#pragma once

// Tope de memoria del proceso (protección para "nunca colapsar").
//
// Sin tope, un algoritmo que crece de más (p. ej. una salida O(V²)) agota la
// RAM y el archivo de paginación de TODO el sistema: la máquina se congela y el
// sistema operativo termina el proceso sin que el CLI alcance a reportar nada.
// Con tope, la asignación falla primero dentro del proceso, el CLI atrapa
// std::bad_alloc y responde "memoria insuficiente" (código de salida 7).
//
// Prioridad: --max-memory-mb > URBAN_OS_MAX_MEMORY_MB > kDefaultMemoryPercent
// de la RAM física. 0 = sin tope.
//
// Plataformas:
//   Windows: Job Object con JOB_OBJECT_LIMIT_PROCESS_MEMORY (memoria comprometida).
//   Linux:   setrlimit(RLIMIT_AS) (espacio de direcciones virtual).
//   macOS:   no soportado (el kernel no aplica RLIMIT_AS); se registra como tal.
// Con sanitizers (ASan reserva terabytes de memoria virtual) se desactiva solo.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "urban/core/errors.hpp"

namespace urban::core {

inline constexpr std::uint64_t kDefaultMemoryPercent = 75;
inline constexpr std::uint64_t kMinMemoryLimitMb = 64;          // por debajo no arranca
inline constexpr std::uint64_t kMaxMemoryLimitMb = 1ULL << 30;  // 1 PB: cota de cordura
inline constexpr const char* kMemoryLimitEnvVar = "URBAN_OS_MAX_MEMORY_MB";

enum class MemoryLimitSource {
    NotApplied,   // el proceso nunca intentó aplicar un tope (p. ej. pruebas unitarias)
    Default,      // porcentaje de la RAM física
    Flag,         // --max-memory-mb
    Environment,  // URBAN_OS_MAX_MEMORY_MB
    Disabled,     // el usuario pidió 0
    Sanitizers,   // compilación con ASan/UBSan
    Unsupported,  // plataforma sin mecanismo confiable (macOS)
    Unavailable,  // el sistema rechazó aplicar el tope (o no se conoce la RAM)
};

// Nombre estable para el JSON: "default", "flag", "env", ...
const char* to_string(MemoryLimitSource source) noexcept;

struct MemoryLimit {
    bool active = false;            // true si el tope está vigente en el proceso
    std::uint64_t limit_mb = 0;     // tope en MiB (0 si no hay)
    std::uint64_t physical_mb = 0;  // RAM física detectada en MiB (0 si no se conoce)
    MemoryLimitSource source = MemoryLimitSource::NotApplied;
    std::string detail;  // causa si no se pudo aplicar
};

struct MemoryLimitRequest {
    std::optional<std::uint64_t> flag_mb;  // --max-memory-mb (ya validado por el parser)
    std::optional<std::string> env_value;  // valor crudo de URBAN_OS_MAX_MEMORY_MB
};

// Entero de MiB: 0 o [kMinMemoryLimitMb, kMaxMemoryLimitMb]. nullopt si es inválido.
std::optional<std::uint64_t> parse_memory_limit_mb(std::string_view text) noexcept;

// Decide el tope sin tocar el proceso (función pura, probada en unidad).
// Error InvalidArgument si la variable de entorno trae un valor inválido.
Expected<MemoryLimit> plan_memory_limit(const MemoryLimitRequest& request,
                                        std::uint64_t physical_mb, bool sanitizers,
                                        bool platform_supported);

// Aplica el plan al proceso actual (una sola vez por proceso). Si el sistema lo
// rechaza, regresa el plan degradado a Unavailable con la causa en `detail`.
const MemoryLimit& apply_memory_limit(const MemoryLimit& plan);

// Tope vigente (NotApplied si nunca se llamó apply_memory_limit).
const MemoryLimit& current_memory_limit() noexcept;

// Valor de URBAN_OS_MAX_MEMORY_MB, si está definida.
std::optional<std::string> memory_limit_env_value();

// RAM física en MiB (0 si no se puede detectar).
std::uint64_t physical_memory_mb() noexcept;

// true si se compiló con AddressSanitizer / UBSan.
bool sanitizers_enabled() noexcept;

// true si la plataforma tiene un mecanismo de tope soportado.
bool memory_limit_supported() noexcept;

// Descripción corta en español: "512 MB (--max-memory-mb)", "sin tope (desactivado con 0)"...
std::string describe(const MemoryLimit& limit);

}  // namespace urban::core
