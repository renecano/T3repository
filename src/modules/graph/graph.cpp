// Estructura de grafo compartida de Core 1 · implementación.
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/graph.
#include "urban/modules/graph.hpp"
#include "urban/core/registry.hpp"


namespace urban::graph {

std::size_t Graph::node_count() const {
    return index_to_id_.size();
}

std::size_t Graph::edge_count() const {
    return edges_.size();
}

// Traductores ID <-> posición: los algoritmos trabajan con posiciones
// (0..V-1) y el usuario ve IDs.
bool Graph::has_id(core::NodeId id) const {
    if (id_to_index_.count(id) == 1) {
        return true;
    } else {
        return false;
    }
}

// Precondición: has_id(id) es true.
std::size_t Graph::index_of(core::NodeId id) const {
    return id_to_index_.at(id);
}

// Precondición: index < node_count()
core::NodeId Graph::id_of(std::size_t index) const {
    return index_to_id_[index];
}

const std::vector<Neighbor>& Graph::neighbors(std::size_t index) const {
    return adjacency_[index];
}

const std::vector<Edge>& Graph::edges() const {
    return edges_;
}

// Memoria aproximada del grafo, en bytes. Crece como O(V + E).
std::size_t Graph::estimated_bytes() const {
    std::size_t bytes = 0;

    // posición -> ID: un NodeId por esquina. O(V)
    bytes += core::vector_bytes(index_to_id_);

    // la lista de calles para Kruskal: un Edge por calle. O(E)
    bytes += core::vector_bytes(edges_);

    // las "cajas" de la lista de adyacencia: un vector por esquina. O(V)
    bytes += core::vector_bytes(adjacency_);

    // lo que hay dentro de cada caja: las flechas. O(E)
    for (const std::vector<Neighbor>& list : adjacency_) {
        bytes += core::vector_bytes(list);
    }

    // el mapa ID -> posición: al menos una llave y un valor por esquina. O(V)
    // (es una cota inferior: el unordered_map usa memoria interna extra)
    bytes += id_to_index_.size() * (sizeof(core::NodeId) + sizeof(std::size_t));

    return bytes;
}

core::Expected<Graph> Graph::build(const std::vector<core::NodeRecord>& nodes,
                                   const std::vector<core::StreetRecord>& streets) {
    Graph g;

    // A cada esquina le damos su posición (0, 1, 2, ...)
    for (const core::NodeRecord& node : nodes) {
        // la posición nueva es el tamaño actual de g.index_to_id_
        const std::size_t position = g.index_to_id_.size();
        // guardar en g.id_to_index_ la pareja  node.id -> posición
        g.id_to_index_[node.id] = position;
        // agregar node.id al final de g.index_to_id_
        g.index_to_id_.push_back(node.id);
    }

    // lista vacía de vecinos por esquina
    g.adjacency_.resize(g.node_count());

    // recorrer las calles
    for (const core::StreetRecord& street : streets) {
        // si alguna de las dos esquinas no existe, la calle es inválida
        if (!g.has_id(street.origin) || !g.has_id(street.destination)) {
            return core::make_error(core::ErrorCode::ValidationError,
                                    "la calle usa un nodo que no existe", "calles.csv",
                                    street.source_line);
        }

        // traduce los dos IDs a posiciones con g.index_of
        const std::size_t from = g.index_of(street.origin);
        const std::size_t to = g.index_of(street.destination);

        // flecha de ida: from -> to
        g.adjacency_[from].push_back({to, street.distance_m});

        // SUPUESTO (pendiente de confirmar con el profesor, ver docs/data-contracts.md):
        // one_way = true -> solo origen -> destino; false -> doble sentido.
        // Si NO es de un solo sentido, flecha de regreso: to -> from
        if (!street.one_way) {
            g.adjacency_[to].push_back({from, street.distance_m});
        }

        // guarda la calle una vez en g.edges_ con {from, to, distancia}
        g.edges_.push_back({from, to, street.distance_m});
    }

    return g;
}
}  // namespace urban::graph
