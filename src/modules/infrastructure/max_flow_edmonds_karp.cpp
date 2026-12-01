// Módulo 3 – Infraestructura y evacuación · max_flow_edmonds_karp.
//
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/max_flow_edmonds_karp.
// Usa la estructura de grafo compartida de Core 1 (graph.hpp): la red residual
// se arma a partir de g.edges().
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.nodes()       -> NodeRecord
//   ctx.data.capacities()  -> CapacityRecord (arco dirigido u->v, vehículos/hora)
//   ctx.params.integer("source"), ctx.params.integer("sink")
// calles.csv NO trae capacidades: la red de flujo viene de capacidades.csv
// (contrato en docs/data-contracts.md). Fuente decidida: OSM, carriles ×
// capacidad por carril según el tipo de vía (valores de referencia del Highway
// Capacity Manual); Data & QA genera el archivo.
// source o sink inexistentes, o source = sink -> InvalidArgument. Si sink es
// inalcanzable no es error: el flujo máximo es 0.
//
// Red residual: por cada arco de capacidades.csv, el de ida (posición par 2k,
// su capacidad) y su inverso (2k+1, capacidad 0), que sirve para "deshacer"
// flujo. La pareja del arco a es a ^ 1; el espacio que le queda es
// capacity - flow. Arcos paralelos: cada fila tiene su propio par.
//
// Salida (AlgorithmOutput):
//   input_size      = {n = |nodos|, m = |arcos de capacidad|}
//   estimated_bytes = grafo + red residual (arcs, outgoing) + parent_arc +
//                     cola del BFS + source_side
//   solution        = {max_flow (veh/h),
//                      flows: [{origin, destination, capacity, flow}] (solo
//                             arcos con flujo > 0, una entrada por fila),
//                      min_cut: [{origin, destination, capacity}],
//                      cut_capacity}
//                     cut_capacity = max_flow (teorema de flujo máximo / corte
//                     mínimo). El corte sale del último BFS: las esquinas que
//                     alcanzó forman el lado de source.
//   metrics         = augmenting_paths (caminos con los que se aumentó),
//                     bfs_runs (= augmenting_paths + 1), cut_arcs
//   summary         = flujo máximo, corte mínimo y hasta 20 arcos del corte
//
// Complejidad:
//   Tiempo:  O(V · E²). Con BFS cada camino aumentante es el de menos arcos, y
//            Edmonds y Karp demostraron que así hay a lo más O(V · E) aumentos;
//            cada BFS cuesta O(V + E) y cada aumento O(V). Armar la red y la
//            salida es O(V + E).
//   Espacio: O(V + E): red residual con arcos inversos O(E); outgoing,
//            parent_arc, cola y source_side O(V + E).

#include <algorithm>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "urban/core/registry.hpp"
#include "urban/modules/graph.hpp"
#include "urban/modules/infrastructure.hpp"

namespace urban::modules::infrastructure {

namespace {

// Un arco de la red residual. Van en pares dentro de un solo vector: el arco
// 2k es el de capacidades.csv y el 2k+1 su inverso (capacidad 0), que sirve
// para "deshacer" flujo. La pareja del arco a es a ^ 1.
// Espacio que le queda al arco: capacity - flow.
struct ResidualArc {
    std::size_t to;   // posición (no ID) de la esquina a la que llega
    double capacity;  // vehículos por hora (0 en los inversos)
    double flow;      // lo que pasa ahora; en los inversos es negativo
};

}  // namespace

core::Expected<core::AlgorithmOutput> run_max_flow_edmonds_karp(const core::RunContext& ctx) {
    const auto& nodes = ctx.data.nodes();
    const auto& capacities = ctx.data.capacities();
    const core::NodeId source_id = ctx.params.integer("source");
    const core::NodeId sink_id = ctx.params.integer("sink");

    // Grafo compartido con arcos dirigidos (peso = capacidad). Valida que cada
    // arco apunte a esquinas que existen. O(V + E).
    auto built = graph::Graph::build(nodes, capacities);
    if (!built) {
        return built.error();
    }
    const graph::Graph& g = *built;
    const std::size_t n = g.node_count();

    // source y sink son parámetros del usuario: si no existen en nodos.csv, el
    // parámetro es inválido.
    if (!g.has_id(source_id)) {
        return core::make_error(
            core::ErrorCode::InvalidArgument,
            "parámetro 'source': el nodo " + std::to_string(source_id) + " no existe");
    }
    if (!g.has_id(sink_id)) {
        return core::make_error(
            core::ErrorCode::InvalidArgument,
            "parámetro 'sink': el nodo " + std::to_string(sink_id) + " no existe");
    }

    // Evacuar una zona hacia sí misma no tiene sentido (el flujo sería infinito).
    if (source_id == sink_id) {
        return core::make_error(core::ErrorCode::InvalidArgument,
                                "parámetro 'sink': debe ser distinto de 'source'");
    }

    const std::size_t source = g.index_of(source_id);
    const std::size_t sink = g.index_of(sink_id);

    // Red residual: por cada arco de capacidades.csv, el de ida y su inverso.
    // outgoing[u] = posiciones dentro de `arcs` de los arcos que salen de u. O(V + E).
    std::vector<ResidualArc> arcs;
    arcs.reserve(2 * g.edge_count());
    std::vector<std::vector<std::size_t>> outgoing(n);
    for (const graph::Edge& edge : g.edges()) {
        // Ida (posición par): la capacidad de capacidades.csv. Su posición es
        // arcs.size() antes del push_back.
        outgoing[edge.from].push_back(arcs.size());
        arcs.push_back({edge.to, edge.weight, 0.0});
        // Inverso (posición impar, = ida ^ 1): capacidad 0; solo tiene espacio
        // cuando hay flujo en la ida que se pueda "deshacer".
        outgoing[edge.to].push_back(arcs.size());
        arcs.push_back({edge.from, 0.0, 0.0});
    }

    // parent_arc[v] = arco con el que el BFS llegó a v (`none` = aún no llega).
    // Con él se reconstruye el camino: si parent_arc[v] = a (arco u->v),
    // arcs[a ^ 1] es el inverso v->u, así que u = arcs[a ^ 1].to.
    const double infinity = std::numeric_limits<double>::infinity();
    const std::size_t none = arcs.size();
    std::vector<std::size_t> parent_arc(n, none);
    std::vector<std::size_t> queue;  // "cola" del BFS: vector + front, como en Kahn
    queue.reserve(n);

    double max_flow = 0.0;
    std::size_t augmenting_paths = 0;  // caminos con los que se aumentó el flujo
    std::size_t bfs_runs = 0;          // = caminos + 1 (el último BFS ya no llega)

    // Edmonds-Karp: mientras el BFS encuentre un camino con espacio de source a
    // sink, se manda por él lo que quepa (su cuello de botella). Con BFS cada
    // camino es el de menos arcos, y eso acota los aumentos a O(V · E).
    while (true) {
        // BFS por arcos con espacio. O(V + E).
        std::fill(parent_arc.begin(), parent_arc.end(), none);
        queue.clear();
        queue.push_back(source);
        ++bfs_runs;
        std::size_t front = 0;
        while (front < queue.size() && parent_arc[sink] == none) {
            const std::size_t u = queue[front];
            ++front;
            for (const std::size_t a : outgoing[u]) {
                const std::size_t v = arcs[a].to;
                // v nuevo (ni source ni ya visitado) y al arco le queda espacio
                if (v != source && parent_arc[v] == none && arcs[a].capacity - arcs[a].flow > 0) {
                    parent_arc[v] = a;
                    queue.push_back(v);
                }
            }
        }
        if (parent_arc[sink] == none) {
            break;  // ya no hay camino con espacio: el flujo es máximo
        }

        // Cuello de botella: el menor espacio del camino, de sink hacia source. O(V).
        double bottleneck = infinity;
        for (std::size_t v = sink; v != source; v = arcs[parent_arc[v] ^ 1].to) {
            const double space = arcs[parent_arc[v]].capacity - arcs[parent_arc[v]].flow;
            if (space < bottleneck) {
                bottleneck = space;
            }
        }

        // Aumentar: se manda bottleneck por cada arco del camino y se resta en
        // su inverso (para poder "deshacerlo" después). O(V).
        for (std::size_t v = sink; v != source; v = arcs[parent_arc[v] ^ 1].to) {
            arcs[parent_arc[v]].flow += bottleneck;
            arcs[parent_arc[v] ^ 1].flow -= bottleneck;
        }
        max_flow += bottleneck;
        ++augmenting_paths;
    }
    // Corte mínimo: el último BFS ya no llegó a sink; las esquinas que sí
    // alcanzó (por arcos con espacio) forman el lado de source. Los arcos que
    // cruzan de ese lado al otro están llenos y su capacidad suma exactamente
    // max_flow (teorema de flujo máximo / corte mínimo). O(V + E).
    std::vector<bool> source_side(n, false);
    for (std::size_t v = 0; v < n; ++v) {
        source_side[v] = v == source || parent_arc[v] != none;
    }

    // Flujo por arco y arcos del corte, una vez por fila de capacidades.csv.
    // El arco de ida de la fila k está en la posición 2k de `arcs`.
    // Para la salida se usa emplace_back (no push_back) por GCC 15.
    const std::vector<graph::Edge>& edges = g.edges();
    core::json::Array flows_json;
    core::json::Array cut_json;
    std::vector<std::string> cut_lines;
    const std::size_t max_lines = 20;  // el resumen no crece con E
    double cut_capacity = 0.0;
    std::size_t cut_arcs = 0;
    for (std::size_t k = 0; k < edges.size(); ++k) {
        const graph::Edge& edge = edges[k];
        const double flow = arcs[2 * k].flow;
        if (flow > 0.0) {
            core::json::Value entry = core::json::object();
            entry.set("origin", g.id_of(edge.from));
            entry.set("destination", g.id_of(edge.to));
            entry.set("capacity", edge.weight);
            entry.set("flow", flow);
            flows_json.emplace_back(std::move(entry));
        }
        if (source_side[edge.from] && !source_side[edge.to]) {
            core::json::Value entry = core::json::object();
            entry.set("origin", g.id_of(edge.from));
            entry.set("destination", g.id_of(edge.to));
            entry.set("capacity", edge.weight);
            cut_json.emplace_back(std::move(entry));
            cut_capacity += edge.weight;
            ++cut_arcs;
            if (cut_lines.size() < max_lines) {
                cut_lines.push_back(std::to_string(g.id_of(edge.from)) + " -> " +
                                    std::to_string(g.id_of(edge.to)) + ": " +
                                    core::json::format_number(edge.weight) + " veh/h");
            }
        }
    }
    if (cut_arcs > max_lines) {
        cut_lines.push_back("... y " + std::to_string(cut_arcs - max_lines) + " arcos más");
    }

    core::AlgorithmOutput out;
    out.input_size = {nodes.size(), capacities.size()};  // n = |nodos|, m = |arcos|

    // memoria: grafo + red residual (arcs y outgoing) + parent_arc + cola + source_side
    out.estimated_bytes = g.estimated_bytes() + core::vector_bytes(arcs) +
                          n * sizeof(std::vector<std::size_t>) + arcs.size() * sizeof(std::size_t) +
                          core::vector_bytes(parent_arc) + core::vector_bytes(queue) + n / 8 + 1;

    out.metrics = {
        {"augmenting_paths", augmenting_paths}, {"bfs_runs", bfs_runs}, {"cut_arcs", cut_arcs}};

    core::json::Value solution = core::json::object();
    solution.set("max_flow", max_flow);
    solution.set("flows", std::move(flows_json));
    solution.set("min_cut", std::move(cut_json));
    solution.set("cut_capacity", cut_capacity);
    out.solution = std::move(solution);

    out.summary.push_back("Flujo máximo: " + core::json::format_number(max_flow) + " veh/h de " +
                          std::to_string(source_id) + " a " + std::to_string(sink_id) + " (" +
                          std::to_string(augmenting_paths) + " caminos aumentantes)");
    out.summary.push_back("Corte mínimo: " + std::to_string(cut_arcs) + " arcos, " +
                          core::json::format_number(cut_capacity) + " veh/h");
    for (const std::string& line : cut_lines) {
        out.summary.push_back(line);
    }
    return out;
}

}  // namespace urban::modules::infrastructure