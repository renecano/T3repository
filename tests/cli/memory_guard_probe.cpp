// Prueba de integración del tope de memoria (ctest: cli.memory_guard.*).
//
// No es GoogleTest a propósito: aplica un tope REAL al proceso, igual que
// urban_os, y no se debe limitar al ejecutable con todas las demás pruebas.
//
// Códigos: 0 = pasa, 1 = falla, 77 = se omite (plataforma sin tope o
// compilación con sanitizers, donde el tope se desactiva por diseño).

#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "cli/args.hpp"
#include "cli/runner.hpp"
#include "urban/core/json_writer.hpp"
#include "urban/core/memory_limit.hpp"
#include "urban/core/registry.hpp"
#include "urban/core/result.hpp"

#ifndef URBAN_SOURCE_DIR
#error "URBAN_SOURCE_DIR debe definirse desde CMake"
#endif

namespace {

using namespace urban::core;

constexpr std::uint64_t kLimitMb = 256;
// Si el tope no funcionara, el algoritmo glotón se detiene aquí en lugar de
// agotar la memoria de la máquina del CI.
constexpr std::uint64_t kSafetyStopBytes = 8 * kLimitMb * 1024 * 1024;
// Solución que cabe una vez bajo el tope (160 MB + el resto del proceso < 256 MB)
// pero no dos veces (320 MB). Comprueba que el runner no conserva la solución de
// la corrida anterior mientras calcula la siguiente.
constexpr std::size_t kBigSolutionBytes = std::size_t{160} * 1024 * 1024;

int failures = 0;

void check(bool condition, const std::string& what) {
    std::cout << (condition ? "[ok]    " : "[FALLA] ") << what << '\n';
    if (!condition) {
        ++failures;
    }
}

Expected<AlgorithmOutput> small_run(const RunContext& ctx) {
    AlgorithmOutput output;
    output.input_size = {ctx.data.colonies().size(), 0};
    return output;
}

// Imita una salida que crece sin control (como un camino por vértice).
Expected<AlgorithmOutput> greedy_run(const RunContext&) {
    std::vector<json::Array> chunks;
    std::uint64_t allocated = 0;
    while (allocated < kSafetyStopBytes) {
        json::Array chunk;
        chunk.reserve(32768);
        for (std::int64_t i = 0; i < 32768; ++i) {
            chunk.push_back(i);
        }
        allocated += chunk.capacity() * sizeof(json::Value);
        chunks.push_back(std::move(chunk));
    }
    AlgorithmOutput output;
    output.summary = {"el tope NO se aplicó: se asignaron " + std::to_string(allocated) + " bytes"};
    return output;
}

// Una sola solución grande: un string de 160 MB (una asignación, sin copias).
Expected<AlgorithmOutput> big_solution_run(const RunContext&) {
    AlgorithmOutput output;
    output.solution = json::Value(std::string(kBigSolutionBytes, 'x'));
    output.estimated_bytes = kBigSolutionBytes;
    return output;
}

Registry probe_registry() {
    Registry registry;
    ModuleInfo module;
    module.key = "probe";
    module.number = 9;
    module.title = "Prueba del tope de memoria";
    (void)registry.add_module(module);
    for (const auto& [name, run] :
         {std::pair<const char*, RunFunction>{"probe_small", &small_run},
          std::pair<const char*, RunFunction>{"probe_greedy", &greedy_run},
          std::pair<const char*, RunFunction>{"probe_big_solution", &big_solution_run}}) {
        AlgorithmInfo info;
        info.name = name;
        info.module = "probe";
        info.description = "algoritmo de prueba";
        info.time_complexity = "O(1)";
        info.space_complexity = "O(1)";
        info.inputs = {InputKind::Colonies};
        info.run = run;
        (void)registry.add(info);
    }
    return registry;
}

urban::cli::RunOptions options_for(const std::string& algorithm, const std::string& data_dir) {
    urban::cli::RunOptions options;
    options.algorithm = algorithm;
    options.input_dir = data_dir;
    options.repeat = 1;
    options.export_results = false;
    return options;
}

}  // namespace

int run_probe() {
    // La ruta llega como literal UTF-8 desde CMake (igual que en las pruebas de
    // GoogleTest), no por argv: en Windows argv viene en la página de códigos
    // del sistema y una ruta con acentos (p. ej. C:\Users\René\...) no es UTF-8.
    const std::string data_dir = std::string(URBAN_SOURCE_DIR) + "/data/fixtures";
    if (sanitizers_enabled() || !memory_limit_supported()) {
        std::cout << "se omite: el tope de memoria está desactivado en esta compilación o "
                     "plataforma (sanitizers o macOS)\n";
        return 77;
    }

    auto plan = plan_memory_limit(MemoryLimitRequest{kLimitMb, std::nullopt}, physical_memory_mb(),
                                  sanitizers_enabled(), memory_limit_supported());
    check(plan.has_value() && plan->active, "el plan con --max-memory-mb 256 queda activo");
    if (!plan) {
        return 1;
    }
    const MemoryLimit& applied = apply_memory_limit(*plan);
    check(applied.active, "el sistema aplicó el tope (" + describe(applied) + ")");
    if (!applied.active) {
        return 1;
    }
    check(applied.limit_mb == kLimitMb, "el tope aplicado es de 256 MB");

    const Registry registry = probe_registry();

    // 1) Una corrida normal registra el tope en el resultado y en el JSON.
    auto small = urban::cli::execute_run(registry, options_for("probe_small", data_dir));
    check(small.has_value(), "una corrida pequeña termina bien bajo el tope");
    if (small) {
        check(small->memory_limit.active && small->memory_limit.limit_mb == kLimitMb,
              "Result.memory_limit registra 256 MB");
        const std::string text = json::to_string(to_json(*small), 0);
        check(text.find("\"limit_mb\":256") != std::string::npos &&
                  text.find("\"source\":\"flag\"") != std::string::npos,
              "el JSON incluye memory_limit con limit_mb=256 y source=flag");
    }

    // 2) Repetir una salida grande no duplica el pico: la solución anterior se
    //    libera antes de cada corrida, así que 1 + 3 corridas caben bajo el tope.
    {
        urban::cli::RunOptions repeated = options_for("probe_big_solution", data_dir);
        repeated.warmup = 1;
        repeated.repeat = 3;
        auto big = urban::cli::execute_run(registry, repeated);
        check(big.has_value(), "4 corridas con una solución de 160 MB caben bajo 256 MB" +
                                   (big ? std::string() : " (" + format_error(big.error()) + ")"));
        if (big) {
            check(big->solution.as_string().size() == kBigSolutionBytes,
                  "el resultado conserva la solución completa de la última corrida");
        }
    }

    // 3) Un algoritmo que se pasa termina con el código 7 y un mensaje claro.
    std::ostringstream out;
    std::ostringstream err;
    const int code =
        urban::cli::command_run(registry, options_for("probe_greedy", data_dir), out, err);
    check(code == urban::cli::kExitOutOfMemory,
          "rebasar el tope regresa el código 7 (se obtuvo " + std::to_string(code) + ")");
    check(err.str().find("memoria insuficiente") != std::string::npos,
          "el mensaje dice 'memoria insuficiente'");
    check(err.str().find("256 MB") != std::string::npos, "el mensaje incluye el tope usado");
    std::cout << "  mensaje: " << err.str();

    std::cout << (failures == 0 ? "PASA" : "FALLA") << '\n';
    return failures == 0 ? 0 : 1;
}

int main() {
    // Una excepción inesperada es una falla de la prueba con mensaje, nunca un
    // std::terminate (que en Windows aparece como 0xC0000409 sin explicación).
    try {
        return run_probe();
    } catch (const std::exception& ex) {
        std::cout << "[FALLA] excepción no controlada: " << ex.what() << '\n';
    } catch (...) {
        std::cout << "[FALLA] excepción desconocida\n";
    }
    return 1;
}
