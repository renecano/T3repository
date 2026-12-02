// Módulo 5 – Sectorización · optimal_bst.
//
// Responsable: Yael (Lead Algorithm Engineer, Core 2).
// Rama: feature/optimal_bst.
// Revisión e integración: René Cano (Integration Architect).
//
// Gilbert-Moore clásico: O(n³) tiempo y O(n²) espacio.

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <vector>

#include "urban/modules/sectorization.hpp"

namespace urban::modules::sectorization {
namespace {

struct Key {
    std::string_view name;
    double weight;
};

struct Cell {
    double cost = 0.0;
    std::size_t root = 0;
};

core::json::Value build_tree(const std::vector<Key>& keys, const std::vector<Cell>& table,
                             std::size_t width, std::size_t first, std::size_t last) {
    if (first == last) return {};

    const std::size_t root = table[first * width + last].root;
    auto node = core::json::object();
    node.set("colony", keys[root].name);
    node.set("left", build_tree(keys, table, width, first, root));
    node.set("right", build_tree(keys, table, width, root + 1, last));
    return node;
}

double balanced_cost(const std::vector<Key>& keys, std::size_t first, std::size_t last,
                     std::size_t depth) {
    if (first == last) return 0.0;

    const std::size_t root = first + (last - first) / 2;
    return keys[root].weight * static_cast<double>(depth) +
           balanced_cost(keys, first, root, depth + 1) +
           balanced_cost(keys, root + 1, last, depth + 1);
}

}  // namespace

core::Expected<core::AlgorithmOutput> run_optimal_bst(const core::RunContext& ctx) {
    const auto& colonies = ctx.data.colonies();
    const std::size_t n = colonies.size();
    const std::size_t width = n + 1;
    std::vector<Cell> table;
    if (width > table.max_size() / width) {
        return core::make_error(core::ErrorCode::OutOfMemory,
                                "la tabla de ABB excede el tamaño representable");
    }
    table.resize(width * width);

    // Escalar por la frecuencia máxima evita desbordar las sumas. El
    // costo esperado no cambia porque se divide por la suma de los pesos.
    double scale = 0.0;
    for (const auto& colony : colonies) {
        scale = std::max(scale, colony.frequency);
    }
    std::vector<Key> keys;
    keys.reserve(n);
    for (const auto& colony : colonies) {
        keys.push_back({colony.name, scale > 0.0 ? colony.frequency / scale : 0.0});
    }
    std::sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.name < b.name; });

    // Los intervalos son [first, last). La izquierda ya está en esta
    // fila y la derecha en una fila posterior, calculada previamente.
    double total_weight = 0.0;
    for (std::size_t row = n; row > 0; --row) {
        const std::size_t first = row - 1;
        double weight = 0.0;
        for (std::size_t last = first + 1; last <= n; ++last) {
            weight += keys[last - 1].weight;
            // En empate con la mediana se conserva esa raíz.
            std::size_t root = first + (last - first) / 2;
            double best = table[first * width + root].cost + table[(root + 1) * width + last].cost;
            for (std::size_t candidate = first; candidate < last; ++candidate) {
                const double cost = table[first * width + candidate].cost +
                                    table[(candidate + 1) * width + last].cost;
                if (cost < best) {
                    best = cost;
                    root = candidate;
                }
            }
            // Colgar los subárboles de una nueva raíz agrega una
            // comparación a cada búsqueda del intervalo.
            table[first * width + last] = {best + weight, root};
        }
        total_weight = weight;
    }

    double optimal = 0.0;
    double balanced = 0.0;
    if (total_weight > 0.0) {
        optimal = table[n].cost / total_weight;
        balanced = balanced_cost(keys, 0, n, 1) / total_weight;
    }
    const double improvement = balanced > 0.0 ? std::max(0.0, 1.0 - optimal / balanced) : 0.0;

    core::AlgorithmOutput out;
    out.input_size = {n, 0};
    out.estimated_bytes = core::vector_bytes(table) + core::vector_bytes(keys);
    out.metrics = {{"optimal_cost", optimal},
                   {"balanced_cost", balanced},
                   {"relative_improvement", improvement}};
    out.solution = core::json::object();
    out.solution.set("optimal_cost", optimal);
    out.solution.set("balanced_cost", balanced);
    out.solution.set("tree", build_tree(keys, table, width, 0, n));
    out.summary = {"Comparaciones esperadas (óptimo): " + core::json::format_number(optimal),
                   "Comparaciones esperadas (balanceado): " + core::json::format_number(balanced),
                   "Mejora: " + core::json::format_number(100.0 * improvement) + " %"};
    return out;
}

}  // namespace urban::modules::sectorization
