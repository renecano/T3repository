#pragma once

// Dijkstra SIN heap (búsqueda lineal del mínimo) · Data & QA (Alberto Guillen).
//
// Solo es la referencia del benchmark (bench_dijkstra.cpp) y de las pruebas
// cruzadas: el motor usa el Dijkstra con min-heap de Core 1. Usa la misma
// estructura de grafo para que la comparación mida solo la cola de prioridad.
//
// Tiempo O(V² + E): cada una de las hasta V rondas busca el mínimo en O(V) y
// cada arco se relaja una vez. Espacio O(V) además del grafo.

#include <cstddef>
#include <limits>
#include <vector>

#include "urban/modules/graph.hpp"

namespace urban::qa {

// Distancia mínima de source a target (infinito si no hay ruta). Se detiene al
// fijar target, igual que el Dijkstra con heap, para medir el mismo trabajo.
inline double naive_dijkstra(const modules::graph::Graph& g, std::size_t source,
                             std::size_t target) {
    const double inf = std::numeric_limits<double>::infinity();
    const std::size_t n = g.node_count();
    std::vector<double> dist(n, inf);
    std::vector<char> done(n, 0);
    dist[source] = 0.0;
    for (std::size_t round = 0; round < n; ++round) {
        std::size_t u = n;
        for (std::size_t v = 0; v < n; ++v) {  // O(V) por ronda: de aquí sale el V²
            if (!done[v] && dist[v] < inf && (u == n || dist[v] < dist[u])) {
                u = v;
            }
        }
        if (u == n || u == target) {
            break;  // no queda nada alcanzable, o el destino ya es definitivo
        }
        done[u] = 1;
        for (const modules::graph::Neighbor& arrow : g.neighbors(u)) {
            if (dist[u] + arrow.weight < dist[arrow.to]) {
                dist[arrow.to] = dist[u] + arrow.weight;
            }
        }
    }
    return dist[target];
}

}  // namespace urban::qa
