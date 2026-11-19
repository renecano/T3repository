// Estructura de grafo compartida de Core 1 · declaracion.
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/graph.
#pragma once
#include <cstddef>
#include <unordered_map>
#include <vector>
#include "urban/core/errors.hpp"
#include "urban/core/records.hpp"

// Espacio: O(V + E).
// Construcción (build): O(V + E) en promedio (cada búsqueda en el mapa es O(1)).

namespace urban::graph {

// Una flecha que sale de una esquina: a dónde llega y cuánto cuesta.
struct Neighbor {
    std::size_t to;  // posición (no ID) de la esquina destino
    double weight;   // distancia en metros
};

// Una calle completa, una vez por fila de calles.csv (para Kruskal).
struct Edge {
    std::size_t from;  // posición (no ID) de la esquina de origen
    std::size_t to;    // posición (no ID) de la esquina de destino
    double weight;     // distancia en metros
};

class Graph {
public:
    // Construye el grafo a partir de lo que ya cargó el CLI.
    // Si una calle apunta a una esquina que no existe, regresa un error.
    static core::Expected<Graph> build(const std::vector<core::NodeRecord>& nodes,
                                       const std::vector<core::StreetRecord>& streets);

    std::size_t node_count() const;  // V: número de esquinas
    std::size_t edge_count() const;  // E: número de calles (filas de calles.csv)

    // Traductores ID <-> posición: los algoritmos trabajan con posiciones
    // (0..V-1) y el usuario ve IDs.
    bool has_id(core::NodeId id) const;

    // Precondición: has_id(id) es true.
    std::size_t index_of(core::NodeId id) const;

    // Precondición: index < node_count()
    core::NodeId id_of(std::size_t index) const;

    // Flechas que salen de la esquina en la posición `index`. O(1).
    const std::vector<Neighbor>& neighbors(std::size_t index) const;

    // Todas las calles
    const std::vector<Edge>& edges() const;

    // Para out.estimated_bytes
    std::size_t estimated_bytes() const;

private:
    std::unordered_map<core::NodeId, std::size_t> id_to_index_;  // O(V)
    std::vector<core::NodeId> index_to_id_;                      // O(V)
    std::vector<std::vector<Neighbor>> adjacency_;               // O(V+E)
    std::vector<Edge> edges_;                                    // O(E)
};

}  // namespace urban::graph