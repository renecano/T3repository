// Módulo 4 - Logística operativa · tsp_branch_and_bound.
//
// Responsable: Yael (Lead Algorithm Engineer, Core 2).
// Rama: feature/tsp_branch_and_bound.
// Revisión e integración: René Cano (Integration Architect).
//
// Con el origen fijo se exploran como máximo O((n - 1)!) estados.
// Evaluar cada estado cuesta O(n), para un total O(n!). La matriz y el orden de destinos
// ocupan O(n²); la ruta y la pila de búsqueda ocupan O(n).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>

#include "urban/modules/logistics.hpp"

namespace urban::modules::logistics {
namespace {

constexpr std::size_t kMinPoints = 10;
constexpr std::size_t kMaxPoints = 15;
constexpr double kInfinity = std::numeric_limits<double>::infinity();

constexpr unsigned bit(std::size_t point) {
    return 1u << point;
}

class TourSearch {
public:
    explicit TourSearch(const core::TspMatrix& matrix) : matrix_(matrix), size_(matrix.size()) {
        // Ordenar los destinos ayuda tanto a la ruta inicial como al orden de búsqueda.
        for (std::size_t from = 0; from < size_; ++from) {
            auto& destinations = ordered_[from];
            for (std::size_t to = 0; to < size_; ++to) {
                destinations[to] = to;
            }
            std::sort(destinations.data(), destinations.data() + size_,
                      [&](std::size_t a, std::size_t b) {
                          const double first = matrix_.at(from, a);
                          const double second = matrix_.at(from, b);
                          return first < second || (first == second && a < b);
                      });
            const std::size_t nearest = destinations[0] == from ? destinations[1] : destinations[0];
            min_outgoing_[from] = matrix_.at(from, nearest);
        }
    }

    void run() {
        const unsigned pending = (bit(size_) - 1u) & ~bit(0);

        // Vecino más cercano da una ruta completa con la que empezar a podar.
        unsigned remaining = pending;
        std::size_t current = 0;
        best_cost = 0.0;
        for (std::size_t step = 1; step < size_; ++step) {
            const std::size_t next = nearest_pending(current, remaining);
            best_path[step] = next;
            best_cost += matrix_.at(current, next);
            current = next;
            remaining &= ~bit(next);
        }
        best_cost += matrix_.at(current, 0);
        visit(0, pending, 1, 0.0);
    }

    double best_cost = kInfinity;
    std::array<std::size_t, kMaxPoints> best_path{};
    std::size_t explored_nodes = 0;
    std::size_t pruned_branches = 0;

private:
    std::size_t nearest_pending(std::size_t current, unsigned pending) const {
        std::size_t index = 0;
        while ((pending & bit(ordered_[current][index])) == 0) {
            ++index;
        }
        return ordered_[current][index];
    }

    bool cannot_improve(std::size_t current, unsigned pending, std::size_t depth,
                        double cost) const {
        const std::size_t first = nearest_pending(current, pending);
        const double start = cost + matrix_.at(current, first);
        double bound = start;
        double min_edge = kInfinity;
        for (std::size_t point = 1; point < size_; ++point) {
            if ((pending & bit(point)) != 0) {
                bound += min_outgoing_[point];
                min_edge = std::min(min_edge, min_outgoing_[point]);
            }
        }

        // Cada punto pendiente tiene que salir una vez, incluido el que
        // regresa al origen. La suma relaja los destinos y el orden.
        // Dejamos margen para el redondeo al sumar en otro orden.
        const double margin = bound * (4.0 * kMaxPoints * std::numeric_limits<double>::epsilon());
        if (std::isfinite(bound) && bound - best_cost > margin) return true;

        // Al repetir el arco mínimo en el mismo orden que una ruta, la
        // comparación también es segura con igualdad (p. ej. arcos idénticos).
        double minimum = start;
        for (std::size_t edge = depth; edge < size_; ++edge) {
            minimum += min_edge;
        }
        return minimum >= best_cost;
    }

    void visit(std::size_t current, unsigned pending, std::size_t depth, double cost) {
        ++explored_nodes;
        if (pending == 0) {
            const double total = cost + matrix_.at(current, 0);
            if (total < best_cost) {
                best_cost = total;
                std::copy_n(path_.begin(), size_, best_path.begin());
            }
            return;
        }
        if (cannot_improve(current, pending, depth, cost)) {
            ++pruned_branches;
            return;
        }

        for (std::size_t i = 0; i < size_; ++i) {
            const std::size_t next = ordered_[current][i];
            if ((pending & bit(next)) != 0) {
                path_[depth] = next;
                visit(next, pending & ~bit(next), depth + 1, cost + matrix_.at(current, next));
            }
        }
    }

    const core::TspMatrix& matrix_;
    std::size_t size_;
    std::array<std::array<std::size_t, kMaxPoints>, kMaxPoints> ordered_{};
    std::array<double, kMaxPoints> min_outgoing_{};
    std::array<std::size_t, kMaxPoints> path_{};
};

}  // namespace

core::Expected<core::AlgorithmOutput> run_tsp_branch_and_bound(const core::RunContext& ctx) {
    const auto& matrix = ctx.data.tsp_matrix();
    const std::size_t size = matrix.size();
    if (size < kMinPoints || size > kMaxPoints) {
        return core::make_error(core::ErrorCode::InvalidArgument,
                                "el TSP requiere entre 10 y 15 puntos");
    }

    TourSearch search(matrix);
    search.run();
    if (!std::isfinite(search.best_cost)) {
        return core::make_error(core::ErrorCode::AlgorithmError,
                                "el costo del recorrido excede el rango numérico");
    }

    core::json::Array tour;
    tour.reserve(size + 1);
    std::string path_summary = "Recorrido: ";
    for (std::size_t i = 0; i < size; ++i) {
        const std::string& label = matrix.labels[search.best_path[i]];
        tour.emplace_back(label);
        path_summary += label + " -> ";
    }
    tour.emplace_back(matrix.labels.front());
    path_summary += matrix.labels.front();

    core::AlgorithmOutput out;
    out.input_size = {size, size * (size - 1)};
    out.estimated_bytes = sizeof(search) + core::vector_bytes(matrix.distances);
    out.metrics = {{"pruned_branches", search.pruned_branches},
                   {"explored_nodes", search.explored_nodes}};
    out.summary = {"Costo del recorrido: " + core::json::format_number(search.best_cost),
                   std::move(path_summary),
                   "Nodos explorados: " + std::to_string(search.explored_nodes) +
                       " · Ramas podadas: " + std::to_string(search.pruned_branches)};
    out.solution = core::json::object();
    out.solution.set("cost", search.best_cost);
    out.solution.set("tour", std::move(tour));
    return out;
}

}  // namespace urban::modules::logistics
