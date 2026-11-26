// Módulo 2 – Ruteo de emergencias · dijkstra.
//
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/dijkstra.
// Usa la estructura de grafo compartida de Core 1 (graph.hpp) y el min-heap
// propio de este módulo (min_heap.hpp).
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.nodes()    -> NodeRecord   (ID, latitud, longitud, nombre)
//   ctx.data.streets()  -> StreetRecord (origen, destino, distancia_m, one_way)
//   ctx.params.integer("origin"), ctx.params.integer("destination")
// Interpretación de calles (SUPUESTO pendiente de confirmar con el profesor):
//   one_way = true -> solo origen->destino; one_way = false -> arcos en ambos
//   sentidos con la misma distancia (ver docs/data-contracts.md).
//
// Salida (AlgorithmOutput):
//   input_size      = {n = |nodos|, m = |calles|}
//   estimated_bytes = grafo + distancias + predecesores + tamaño máximo del heap
//   solution        = {reachable, distance_m, path (lista de IDs)}; si no hay
//                     ruta: reachable = false, distance_m = null, path = []
//   metrics         = extractions (pops del heap), relaxations (distancias
//                     mejoradas), max_heap_size
//
// Complejidad:
//   Tiempo:  O((V + E) log V). Armar el grafo es O(V + E). Cada relajación
//            exitosa hace un push O(log V) y hay a lo más E; cada push se saca
//            a lo más una vez con un pop O(log V).
//   Espacio: O(V + E): grafo O(V + E), dist y previous O(V), heap O(E) con
//            inserción perezosa (puede tener varias entradas del mismo nodo).
//
// Requisitos del reto: min-heap y lista de adyacencia propios (no
// std::priority_queue). Las distancias son > 0, así que no hay pesos negativos.

#include <algorithm>  // std::reverse
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "min_heap.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/graph.hpp"
#include "urban/modules/routing.hpp"

namespace urban::modules::routing {

core::Expected<core::AlgorithmOutput> run_dijkstra(const core::RunContext& ctx) {
    const auto& nodes = ctx.data.nodes();
    const auto& streets = ctx.data.streets();
    const core::NodeId origin_id = ctx.params.integer("origin");
    const core::NodeId destination_id = ctx.params.integer("destination");

    // Lista de adyacencia con posiciones 0..V-1. O(V + E).
    auto built = graph::Graph::build(nodes, streets);
    if (!built) {
        return built.error();
    }
    const graph::Graph& g = *built;

    // El origen y el destino son parámetros del usuario: si no existen en
    // nodos.csv, el parámetro es inválido.
    if (!g.has_id(origin_id)) {
        return core::make_error(
            core::ErrorCode::InvalidArgument,
            "parámetro 'origin': el nodo " + std::to_string(origin_id) + " no existe");
    }
    if (!g.has_id(destination_id)) {
        return core::make_error(
            core::ErrorCode::InvalidArgument,
            "parámetro 'destination': el nodo " + std::to_string(destination_id) + " no existe");
    }

    const std::size_t source = g.index_of(origin_id);
    const std::size_t target = g.index_of(destination_id);
    const std::size_t n = g.node_count();

    // dist[v]: mejor distancia conocida desde el origen hasta v (infinito = aún
    // no se llega). previous[v]: de qué esquina se llegó a v por ese camino.
    const double infinity = std::numeric_limits<double>::infinity();
    const std::size_t none = n;  // "sin papá": ninguna posición real vale n
    std::vector<double> dist(n, infinity);
    std::vector<std::size_t> previous(n, none);

    MinHeap heap;
    std::size_t extractions = 0;
    std::size_t relaxations = 0;
    std::size_t max_heap_size = 0;

    dist[source] = 0.0;
    heap.push({0.0, source});
    max_heap_size = 1;

    // Siempre se procesa la esquina más cercana que falta. Como no hay pesos
    // negativos, cuando una esquina sale del heap con su distancia vigente esa
    // distancia ya es la final: lo que queda en el heap es igual o más largo.
    while (!heap.empty()) {
        const HeapItem item = heap.pop();
        const std::size_t u = item.node;
        extractions++;

        // Inserción perezosa: el heap no puede "bajar" una distancia, así que
        // al mejorarla se mete otra entrada y la vieja se ignora aquí.
        if (item.distance > dist[u]) {
            continue;  // entrada vieja: ya se encontró algo mejor para u
        }
        if (u == target) {
            break;  // la distancia al destino ya es definitiva
        }

        // Relajación: ¿llegar a arrow.to pasando por u es más corto?
        for (const graph::Neighbor& arrow : g.neighbors(u)) {
            const double candidate = dist[u] + arrow.weight;
            if (candidate < dist[arrow.to]) {
                dist[arrow.to] = candidate;
                previous[arrow.to] = u;
                heap.push({candidate, arrow.to});
                relaxations++;
                if (heap.size() > max_heap_size) {
                    max_heap_size = heap.size();
                }
            }
        }
    }

    // Si dist[target] sigue en infinito, no hubo forma de llegar. No es un
    // error: es una respuesta válida ("sin ruta").
    const bool reachable = dist[target] < infinity;

    // Ruta: desde el destino se sigue previous hacia atrás hasta el origen
    // (previous = none) y se voltea. O(V).
    std::vector<core::NodeId> path;
    if (reachable) {
        for (std::size_t v = target; v != none; v = previous[v]) {
            path.push_back(g.id_of(v));
        }
        std::reverse(path.begin(), path.end());
    }

    core::AlgorithmOutput out;
    out.input_size = {nodes.size(), streets.size()};  // n = |nodos|, m = |calles|

    // memoria: grafo + dist + previous + lo más grande que llegó a estar el heap
    out.estimated_bytes = g.estimated_bytes() + core::vector_bytes(dist) +
                          core::vector_bytes(previous) + max_heap_size * sizeof(HeapItem);

    out.metrics = {{"extractions", extractions},
                   {"relaxations", relaxations},
                   {"max_heap_size", max_heap_size}};

    if (reachable) {
        core::json::Array path_json;
        for (const core::NodeId id : path) {
            path_json.push_back(id);
        }
        out.solution = core::json::object(
            {{"reachable", true}, {"distance_m", dist[target]}, {"path", path_json}});

        // "1 -> 3 -> 4 -> 5": flecha antes de cada ID menos el primero
        std::string route_text;
        for (std::size_t i = 0; i < path.size(); ++i) {
            if (i > 0) {
                route_text += " -> ";
            }
            route_text += std::to_string(path[i]);
        }
        out.summary = {"Distancia: " + core::json::format_number(dist[target]) + " m",
                       "Ruta: " + route_text};
    } else {
        out.solution = core::json::object(
            {{"reachable", false}, {"distance_m", nullptr}, {"path", core::json::Array{}}});
        out.summary = {"Sin ruta: el nodo " + std::to_string(destination_id) +
                       " no se puede alcanzar desde el nodo " + std::to_string(origin_id)};
    }

    return out;
}

}  // namespace urban::modules::routing
