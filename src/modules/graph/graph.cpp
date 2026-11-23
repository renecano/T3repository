// Estructura de grafo compartida de Core 1 · implementación.
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/graph.
#include "urban/modules/graph.hpp"
#include <cassert>
#include <string>
#include "urban/core/registry.hpp"

namespace urban::modules::graph {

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
    assert(index < index_to_id_.size());
    return index_to_id_[index];
}

const std::vector<Neighbor>& Graph::neighbors(std::size_t index) const {
    assert(index < adjacency_.size());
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

    // el arreglo interno de casillas del mapa: un apuntador por casilla. O(V)
    bytes += id_to_index_.bucket_count() * sizeof(void*);

    return bytes;
}

core::Status Graph::add_node(core::NodeId id, std::size_t source_line) {
    // si el ID ya estaba, es un nodo repetido: error
    if (has_id(id)) {
        return core::make_error(core::ErrorCode::ValidationError,
                                "columna 'ID': el nodo " + std::to_string(id) + " está repetido",
                                "", source_line);
    }
    // la posición nueva es el tamaño actual de index_to_id_
    const std::size_t position = index_to_id_.size();
    id_to_index_[id] = position;
    index_to_id_.push_back(id);
    // su lista de vecinos, vacía por ahora
    adjacency_.push_back({});
    return core::Status::success();
}

core::Status Graph::add_edge(core::NodeId origin, core::NodeId destination, double weight,
                             bool two_way, std::size_t source_line) {
    if (!has_id(origin)) {
        return core::make_error(
            core::ErrorCode::ValidationError,
            "columna 'Origen_ID': el nodo " + std::to_string(origin) + " no existe", "",
            source_line);
    }
    if (!has_id(destination)) {
        return core::make_error(
            core::ErrorCode::ValidationError,
            "columna 'Destino_ID': el nodo " + std::to_string(destination) + " no existe", "",
            source_line);
    }
    // una calle no puede ir de una esquina a sí misma (autolazo)
    if (origin == destination) {
        return core::make_error(core::ErrorCode::ValidationError,
                                "la calle va del nodo " + std::to_string(origin) + " a sí mismo",
                                "", source_line);
    }

    const std::size_t from = index_of(origin);
    const std::size_t to = index_of(destination);

    // flecha de ida: from -> to
    adjacency_[from].push_back({to, weight});
    // flecha de regreso solo si es de doble sentido
    if (two_way) {
        adjacency_[to].push_back({from, weight});
    }
    // se guarda una sola vez
    edges_.push_back({from, to, weight});
    return core::Status::success();
}

core::Expected<Graph> Graph::build(const std::vector<core::NodeRecord>& nodes,
                                   const std::vector<core::StreetRecord>& streets) {
    Graph g;

    // ya sabemos cuántos vienen: reservamos para no crecer y copiar a cada rato
    g.id_to_index_.reserve(nodes.size());
    g.index_to_id_.reserve(nodes.size());
    g.adjacency_.reserve(nodes.size());
    g.edges_.reserve(streets.size());

    // a cada esquina le damos su posición (0, 1, 2, ...)
    for (const core::NodeRecord& node : nodes) {
        core::Status st = g.add_node(node.id, node.source_line);
        if (!st) {
            return st.error();  // si falló, regresamos ese mismo error
        }
    }

    // SUPUESTO (pendiente de confirmar con el profesor, ver docs/data-contracts.md):
    // one_way = true -> solo origen -> destino; false -> doble sentido.
    for (const core::StreetRecord& street : streets) {
        core::Status st = g.add_edge(street.origin, street.destination, street.distance_m,
                                     !street.one_way, street.source_line);
        if (!st) {
            return st.error();
        }
    }

    return g;
}

// Red de capacidades (capacidades.csv): arcos dirigidos, peso = vehículos por hora.
// Edmonds-Karp arma su red residual a partir de edges().
core::Expected<Graph> Graph::build(const std::vector<core::NodeRecord>& nodes,
                                   const std::vector<core::CapacityRecord>& capacities) {
    Graph g;

    // ya sabemos cuántos vienen: reservamos para no crecer y copiar a cada rato
    g.id_to_index_.reserve(nodes.size());
    g.index_to_id_.reserve(nodes.size());
    g.adjacency_.reserve(nodes.size());
    g.edges_.reserve(capacities.size());

    // a cada esquina le damos su posición (0, 1, 2, ...)
    for (const core::NodeRecord& node : nodes) {
        core::Status st = g.add_node(node.id, node.source_line);
        if (!st) {
            return st.error();  // si falló, regresamos ese mismo error
        }
    }

    for (const core::CapacityRecord& cap : capacities) {
        core::Status st =
            g.add_edge(cap.origin, cap.destination, cap.capacity, false, cap.source_line);
        if (!st) {
            return st.error();
        }
    }

    return g;
}

// DAG (dag.csv): no hay archivo de nodos; las esquinas se crean en el orden
// en que aparecen por primera vez en los arcos. Arcos dirigidos.
core::Expected<Graph> Graph::build(const std::vector<core::DagEdgeRecord>& dag_edges) {
    Graph g;

    // ya sabemos cuántos vienen: reservamos para no crecer y copiar a cada rato
    g.edges_.reserve(dag_edges.size());

    for (const core::DagEdgeRecord& edge : dag_edges) {
        if (!g.has_id(edge.origin)) {
            core::Status st = g.add_node(edge.origin, edge.source_line);
            if (!st) {
                return st.error();
            }
        }
        if (!g.has_id(edge.destination)) {
            core::Status st = g.add_node(edge.destination, edge.source_line);
            if (!st) {
                return st.error();
            }
        }

        core::Status st =
            g.add_edge(edge.origin, edge.destination, edge.weight, false, edge.source_line);

        if (!st) {
            return st.error();
        }
    }

    return g;
}

}  // namespace urban::modules::graph
