// Módulo 2 – Ruteo de emergencias · dag_shortest_path.
//
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/dag_shortest_path.
// Usa la estructura de grafo compartida de Core 1 (graph.hpp).
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.dag_edges() -> DagEdgeRecord (origen, destino, peso)
//   ctx.params.integer("source")
//   ctx.params.integer("target") (opcional; si no viene, todos los alcanzables)
//   ctx.params.text("mode")      (opcional) "shortest" (mínimo, default) | "critical" (máximo)
// Modelo: dependencias de obras públicas como "actividad en la arista".
//   Cada fila u->v es una actividad o dependencia; Peso = duración en días.
//   mode=critical da el camino crítico (duración mínima del proyecto).
//   En mode=critical una duración negativa es InvalidArgument (el cargador la
//   acepta porque en mode=shortest es válida).
// Los IDs de dag.csv son propios de ese archivo (no se cruzan con nodos.csv).
//
// Detección de ciclos (obligatoria por contrato; el núcleo no la hace): con
// Kahn, si el orden topológico no cubre todos los vértices hay un ciclo y se
// regresa ErrorCode::AlgorithmError con cuántos vértices quedaron sin orden y
// uno de ellos, p. ej. "dag.csv contiene un ciclo: 3 vértices sin orden
// topológico (incluye 12)". Nunca un resultado parcial.
// Nota: data/sample/calles.csv tiene ciclos dirigidos (ver
// docs/data-findings.md), por eso este algoritmo usa dag.csv.
//
// Salida (AlgorithmOutput):
//   input_size      = {n = |vértices|, m = |arcos|}
//   estimated_bytes = grafo + grados de entrada + orden + dist + previous
//   solution        = {mode, source, topological_order (IDs),
//                      destinations: [{target, reachable, cost, path (IDs)}]}
//                     Con target: un solo destino (si no se llega: reachable =
//                     false, cost = null, path = []). Sin target: cada vértice
//                     alcanzable, source incluido, en orden topológico.
//   metrics         = reachable_count (vértices alcanzables desde source, él
//                     incluido), relaxations (costos mejorados)
//
// Complejidad:
//   Tiempo:  O(V + E). Armar el grafo, calcular los grados de entrada, Kahn y
//            la relajación recorren cada vértice y cada arco una vez. Además,
//            reconstruir los caminos cuesta O(V) por destino reportado (sin
//            target puede llegar a O(V²), proporcional al tamaño de la salida).
//   Espacio: O(V + E): grafo O(V + E); in_degree, order, dist y previous O(V).
//
// Por qué no hace falta heap: en orden topológico, al llegar a u ya se
// revisaron todas las flechas que entran a u, así que dist[u] ya es final. Por
// eso, a diferencia de Dijkstra, los pesos negativos no son problema.

#include <algorithm>  // std::reverse
#include <cstddef>
#include <limits>
#include <string>
#include <utility>  // std::move
#include <vector>

#include "urban/core/registry.hpp"
#include "urban/modules/graph.hpp"
#include "urban/modules/routing.hpp"

namespace urban::modules::routing {

core::Expected<core::AlgorithmOutput> run_dag_shortest_path(const core::RunContext& ctx) {
    const core::NodeId source_id = ctx.params.integer("source");

    // Lista de adyacencia con posiciones 0..V-1, en el orden en que aparecen los
    // IDs en dag.csv. O(V + E).
    auto built = graph::Graph::build(ctx.data.dag_edges());
    if (!built) {
        return built.error();
    }
    const graph::Graph& g = *built;
    const std::size_t n = g.node_count();

    // source y target son parámetros del usuario: si no están en dag.csv, el
    // parámetro es inválido.
    if (!g.has_id(source_id)) {
        return core::make_error(
            core::ErrorCode::InvalidArgument,
            "parámetro 'source': el vértice " + std::to_string(source_id) + " no existe");
    }
    if (ctx.params.has("target") && !g.has_id(ctx.params.integer("target"))) {
        return core::make_error(core::ErrorCode::InvalidArgument,
                                "parámetro 'target': el vértice " +
                                    std::to_string(ctx.params.integer("target")) + " no existe");
    }

    // `mode` es opcional: si no viene, se usa "shortest".
    const std::string mode = ctx.params.has("mode") ? ctx.params.text("mode") : "shortest";
    const bool critical = (mode == "critical");

    // En mode=critical los pesos son duraciones: no pueden ser negativos.
    if (critical) {
        for (const core::DagEdgeRecord& edge : ctx.data.dag_edges()) {
            if (edge.weight < 0) {
                return core::make_error(
                    core::ErrorCode::InvalidArgument,
                    "parámetro 'mode': en mode=critical no se permiten duraciones negativas",
                    "dag.csv", edge.source_line);
            }
        }
    }

    // Orden topológico (Kahn)
    // in_degree[v]: cuántas flechas llegan a v y todavía no se han "borrado".
    // Un vértice con grado 0 ya no depende de nadie y puede ir en el orden. O(V + E).
    std::vector<std::size_t> in_degree(n, 0);
    for (std::size_t u = 0; u < n; ++u) {
        for (const graph::Neighbor& arrow : g.neighbors(u)) {
            ++in_degree[arrow.to];
        }
    }

    // `order` es a la vez el resultado y la cola de Kahn: lo que está antes de
    // `front` ya se procesó; lo que sigue espera su turno. Cada vértice entra y
    // sale una sola vez, así que no hace falta std::queue.
    std::vector<std::size_t> order;
    order.reserve(n);
    for (std::size_t u = 0; u < n; ++u) {
        if (in_degree[u] == 0) {
            order.push_back(u);
        }
    }

    std::size_t front = 0;
    while (front < order.size()) {
        const std::size_t u = order[front];
        ++front;
        // Al sacar u se "borran" sus flechas: cada vecino depende de uno menos.
        for (const graph::Neighbor& arrow : g.neighbors(u)) {
            --in_degree[arrow.to];
            if (in_degree[arrow.to] == 0) {
                order.push_back(arrow.to);
            }
        }
    }

    // Si quedaron vértices fuera, hay un ciclo: dentro de un ciclo nadie llega
    // a grado 0 porque cada uno espera al anterior. Nunca un resultado parcial.
    if (order.size() < n) {
        std::size_t stuck = 0;
        while (in_degree[stuck] == 0) {
            ++stuck;  // existe al menos uno con grado > 0, así que se detiene
        }
        return core::make_error(core::ErrorCode::AlgorithmError,
                                "dag.csv contiene un ciclo: " + std::to_string(n - order.size()) +
                                    " vértices sin orden topológico (incluye " +
                                    std::to_string(g.id_of(stuck)) + ")");
    }

    // Relajación en orden topológico
    // Al llegar a u, todas las flechas que entran a u ya se revisaron (vienen de
    // vértices anteriores en `order`), así que dist[u] ya es final: basta una
    // sola pasada, sin heap. Por eso los pesos negativos no estorban. O(V + E).
    // dist[v]: mejor costo conocido de source a v. `unreached` = aún no se llega.
    // shortest busca el mínimo (empieza en +inf); critical el máximo (empieza en -inf).
    const double infinity = std::numeric_limits<double>::infinity();
    const double unreached = critical ? -infinity : infinity;
    const std::size_t none = n;
    std::vector<double> dist(n, unreached);
    std::vector<std::size_t> previous(n, none);
    const std::size_t source = g.index_of(source_id);
    dist[source] = 0.0;

    std::size_t relaxations = 0;
    for (const std::size_t u : order) {
        if (dist[u] == unreached) {  // source no llega a u: nada que propagar
            continue;
        }
        for (const graph::Neighbor& arrow : g.neighbors(u)) {
            const double candidate = dist[u] + arrow.weight;
            const bool better = critical ? candidate > dist[arrow.to] : candidate < dist[arrow.to];
            if (better) {
                dist[arrow.to] = candidate;
                previous[arrow.to] = u;
                ++relaxations;
            }
        }
    }

    // Destinos a reportar: solo target si viene; si no, todos los alcanzables
    // (en orden topológico, empezando por source).
    std::vector<std::size_t> destinations;
    if (ctx.params.has("target")) {
        destinations.push_back(g.index_of(ctx.params.integer("target")));
    } else {
        for (const std::size_t v : order) {
            if (dist[v] != unreached) {
                destinations.push_back(v);
            }
        }
    }

    // Cuántos vértices alcanza source (él incluido). O(V).
    std::size_t reachable_count = 0;
    for (std::size_t v = 0; v < n; ++v) {
        if (dist[v] != unreached) {
            ++reachable_count;
        }
    }

    core::json::Array results;
    std::vector<std::string> lines;
    for (const std::size_t v : destinations) {
        const bool reachable = dist[v] != unreached;
        // {target, reachable, cost, path}; se arma campo por campo con set().
        core::json::Value entry = core::json::object();
        entry.set("target", g.id_of(v));
        entry.set("reachable", reachable);
        if (!reachable) {
            // Sin camino no es un error: es una respuesta válida.
            entry.set("cost", nullptr);
            entry.set("path", core::json::Array{});
            results.push_back(std::move(entry));
            lines.push_back("Sin camino: el vértice " + std::to_string(g.id_of(v)) +
                            " no se alcanza desde " + std::to_string(source_id));
            continue;
        }

        // Camino: desde v se sigue previous hacia atrás hasta source
        // (previous = none) y se voltea. O(V).
        std::vector<core::NodeId> path;
        for (std::size_t step = v; step != none; step = previous[step]) {
            path.push_back(g.id_of(step));
        }
        std::reverse(path.begin(), path.end());

        core::json::Array path_json;
        std::string route_text;
        for (std::size_t i = 0; i < path.size(); ++i) {
            path_json.push_back(path[i]);
            if (i > 0) {
                route_text += " -> ";
            }
            route_text += std::to_string(path[i]);
        }
        entry.set("cost", dist[v]);
        entry.set("path", std::move(path_json));
        results.push_back(std::move(entry));
        lines.push_back(std::to_string(g.id_of(v)) + ": costo " +
                        core::json::format_number(dist[v]) + " · " + route_text);
    }

    core::json::Array order_json;
    for (const std::size_t u : order) {
        order_json.push_back(g.id_of(u));
    }

    core::AlgorithmOutput out;
    out.input_size = {n, ctx.data.dag_edges().size()};  // n = |vértices|, m = |arcos|

    // memoria: grafo + grados de entrada + orden + dist + previous
    out.estimated_bytes = g.estimated_bytes() + core::vector_bytes(in_degree) +
                          core::vector_bytes(order) + core::vector_bytes(dist) +
                          core::vector_bytes(previous);

    out.metrics = {{"reachable_count", reachable_count}, {"relaxations", relaxations}};

    out.solution = core::json::object({{"mode", mode},
                                       {"source", source_id},
                                       {"topological_order", order_json},
                                       {"destinations", results}});

    out.summary.push_back("Modo: " + mode + " · " + std::to_string(reachable_count) +
                          " vértices alcanzables desde " + std::to_string(source_id));
    for (const std::string& line : lines) {
        out.summary.push_back(line);
    }
    return out;
}

}  // namespace urban::modules::routing
