#pragma once

// Contrato de módulos y registro de algoritmos.
//
// Cada módulo expone `register_<modulo>(Registry&)` en su propio archivo y ahí
// declara sus algoritmos con AlgorithmInfo. El CLI arma menús, valida
// parámetros, carga las entradas declaradas y mide tiempos a partir del
// registro: agregar un algoritmo nunca requiere tocar main.cpp.
//
// Ciclo de una corrida (ver docs/architecture.md):
//   1. El CLI valida los parámetros contra `params` (tipos, requeridos, defaults).
//   2. Carga y valida los archivos de `inputs` -> Dataset (se mide aparte: load_ms).
//   3. Llama `run(ctx)` warmup + N veces; cada llamada se mide completa
//      (construcción de estructuras + algoritmo + armado de la salida).
//   4. Exporta el AlgorithmOutput de la última corrida en un Result.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "urban/core/errors.hpp"
#include "urban/core/json_writer.hpp"
#include "urban/core/loaders.hpp"
#include "urban/core/records.hpp"

namespace urban::core {

// --- Parámetros --------------------------------------------------------------

enum class ParamType { Integer, Real, Text };

const char* to_string(ParamType type) noexcept;  // "entero", "real", "texto"

struct ParamSpec {
    std::string name;  // snake_case en inglés: origin, capacity, lat...
    ParamType type = ParamType::Text;
    std::string description;  // en español, se muestra en menús y en `list`
    bool required = true;
    std::string default_value;         // solo si !required; vacío = sin valor por defecto
    std::vector<std::string> choices;  // si no está vacío, el valor debe ser uno de estos
};

// Valores de parámetros ya validados para una corrida.
class ParamMap {
public:
    void set(std::string name, std::string value);
    bool has(std::string_view name) const noexcept;

    // Lanzan std::logic_error si el parámetro no existe (el algoritmo debe
    // declararlo en `params`; los tipos ya fueron validados por el CLI).
    const std::string& text(std::string_view name) const;
    std::int64_t integer(std::string_view name) const;
    double real(std::string_view name) const;

    const std::vector<std::pair<std::string, std::string>>& entries() const noexcept {
        return entries_;
    }

private:
    std::vector<std::pair<std::string, std::string>> entries_;
};

// Valida un valor individual contra su especificación (tipo).
Status validate_param_value(const ParamSpec& spec, std::string_view value);

// Valida los parámetros dados contra la especificación: desconocidos,
// duplicados, requeridos faltantes y tipos. Aplica valores por defecto.
Expected<ParamMap> resolve_params(const std::vector<ParamSpec>& specs,
                                  const std::vector<std::pair<std::string, std::string>>& given);

// --- Contrato de ejecución ---------------------------------------------------

struct InputSize {
    std::size_t n = 0;  // p. ej. nodos, artículos, puntos, colonias
    std::size_t m = 0;  // p. ej. aristas, capacidad W; 0 si no aplica
};

// Lo que regresa un algoritmo en cada corrida.
struct AlgorithmOutput {
    InputSize input_size;
    std::size_t estimated_bytes = 0;   // memoria de las estructuras propias del algoritmo
    json::Object metrics;              // métricas extra: {"pruned_branches", 1234}, ...
    json::Value solution;              // ruta, aristas, asignación... (estructura libre)
    std::vector<std::string> summary;  // líneas legibles para la consola
};

struct RunContext {
    const Dataset& data;
    const ParamMap& params;
};

using RunFunction = std::function<Expected<AlgorithmOutput>(const RunContext&)>;

struct ModuleInfo {
    std::string key;    // routing, infrastructure, logistics, sectorization
    int number = 0;     // número de módulo en el enunciado del reto
    std::string title;  // "Ruteo de emergencias"
};

struct AlgorithmInfo {
    std::string name;    // identificador único snake_case: dijkstra, knapsack_01...
    std::string module;  // clave del módulo (debe registrarse antes)
    std::string description;
    std::string time_complexity;   // p. ej. "O((V + E) log V)"
    std::string space_complexity;  // p. ej. "O(V + E)"
    std::vector<InputKind> inputs;
    std::vector<ParamSpec> params;
    RunFunction run;
};

class Registry {
public:
    Status add_module(ModuleInfo module);
    Status add(AlgorithmInfo algorithm);

    const AlgorithmInfo* find(std::string_view name) const noexcept;
    const ModuleInfo* find_module(std::string_view key) const noexcept;

    // Módulos ordenados por número; algoritmos en orden de registro.
    std::vector<const ModuleInfo*> modules() const;
    std::vector<const AlgorithmInfo*> algorithms() const;
    std::vector<const AlgorithmInfo*> algorithms_in(std::string_view module) const;

private:
    std::vector<std::unique_ptr<ModuleInfo>> modules_;
    std::vector<std::unique_ptr<AlgorithmInfo>> algorithms_;
};

// true si `name` es snake_case ASCII: [a-z][a-z0-9_]*
bool is_valid_identifier(std::string_view name) noexcept;

// Error estándar que devuelven los stubs.
Error not_implemented(std::string_view algorithm, std::string_view module_title);

// Ayuda para estimar memoria: bytes reservados por un vector (capacidad).
template <typename T>
std::size_t vector_bytes(const std::vector<T>& items) noexcept {
    return items.capacity() * sizeof(T);
}

}  // namespace urban::core
