// Módulo 4 - Logística operativa · knapsack_01.
//
// Responsable: Yael (Lead Algorithm Engineer, Core 2).
// Rama: feature/knapsack_01.
// Revisión e integración: René Cano (Integration Architect).
//
// Tiempo y espacio O(n · W): una celda por (cantidad de artículos, capacidad).
// Es pseudo-polinomial porque W es la capacidad numérica en kg.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "urban/modules/logistics.hpp"

namespace urban::modules::logistics {

core::Expected<core::AlgorithmOutput> run_knapsack_01(const core::RunContext& ctx) {
    const auto& supplies = ctx.data.supplies();
    const std::int64_t capacity = ctx.params.integer("capacity");
    if (capacity <= 0) {
        return core::make_error(core::ErrorCode::InvalidArgument, "capacity debe ser mayor que 0");
    }

    // Comprueba las dimensiones antes de convertir y multiplicar. El tope del
    // CLI controla la memoria disponible de las asignaciones representables.
    const std::size_t rows = supplies.size() + 1;
    std::vector<double> table;
    if (static_cast<std::uint64_t>(capacity) >= table.max_size() / rows) {
        return core::make_error(core::ErrorCode::OutOfMemory,
                                "la tabla de mochila excede el tamaño representable");
    }
    const std::size_t width = static_cast<std::size_t>(capacity);
    const std::size_t columns = width + 1;
    table.resize(rows * columns, 0.0);

    // La fila i solo consulta la fila i - 1, así cada suministro se usa una vez.
    for (std::size_t i = 1; i < rows; ++i) {
        const auto& item = supplies[i - 1];
        const double* previous = table.data() + (i - 1) * columns;
        double* current = table.data() + i * columns;
        std::copy_n(previous, columns, current);
        if (item.weight_kg > capacity) continue;

        const std::size_t weight = static_cast<std::size_t>(item.weight_kg);
        for (std::size_t remaining = weight; remaining <= width; ++remaining) {
            current[remaining] =
                std::max(previous[remaining], item.value + previous[remaining - weight]);
        }
    }

    const double best_value = table.back();
    if (!std::isfinite(best_value)) {
        return core::make_error(core::ErrorCode::AlgorithmError,
                                "el valor máximo excede el rango numérico");
    }

    // Si las dos filas empatan, conservamos la solución sin el artículo actual.
    std::size_t remaining = width;
    core::json::Array selected;
    for (std::size_t i = rows - 1; i > 0; --i) {
        if (table[i * columns + remaining] > table[(i - 1) * columns + remaining]) {
            const auto& item = supplies[i - 1];
            selected.emplace_back(item.id);
            remaining -= static_cast<std::size_t>(item.weight_kg);
        }
    }
    std::reverse(selected.begin(), selected.end());
    const std::size_t used_weight = width - remaining;

    core::AlgorithmOutput out;
    out.input_size = {supplies.size(), width};
    out.estimated_bytes = core::vector_bytes(table);
    out.summary = {
        "Valor máximo: " + core::json::format_number(best_value),
        "Peso usado: " + std::to_string(used_weight) + " de " + std::to_string(width) + " kg",
        "Suministros elegidos: " + std::to_string(selected.size())};
    out.solution = core::json::object();
    out.solution.set("max_value", best_value);
    out.solution.set("used_weight_kg", used_weight);
    out.solution.set("selected_ids", std::move(selected));
    return out;
}

}  // namespace urban::modules::logistics
