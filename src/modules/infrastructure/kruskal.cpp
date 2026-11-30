// Módulo 3 – Infraestructura y evacuación · kruskal.
//
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/kruskal.
// Usa la estructura de grafo compartida de Core 1 (graph.hpp) y el Union-Find
// propio de este módulo (union_find.hpp).
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.nodes()    -> NodeRecord   (ID, latitud, longitud, nombre)
//   ctx.data.streets()  -> StreetRecord (origen, destino, distancia_m, one_way)
//   Sin parámetros.
// El MST ignora el sentido (grafo no dirigido): se usa g.edges(), una calle por
// fila del CSV, no las dos flechas de neighbors().
// Aristas paralelas: el par 1<->7 de data/sample aparece dos veces (900 m y
// 950 m); al ordenar entra la de 900 y la otra se descarta sola.
//
// Salida (AlgorithmOutput):
//   input_size      = {n = |nodos|, m = |calles|}
//   estimated_bytes = grafo + copia ordenada de calles + calles elegidas +
//                     Union-Find (parent y rank) + comp_of_root
//   solution        = {connected, total_m (presupuesto: suma de metros),
//                      edges: [{origin, destination, distance_m}] (IDs),
//                      components: [[IDs], ...]}
//                     Si la red no es conexa: connected = false y edges es el
//                     bosque de expansión mínima (un árbol por componente).
//   metrics         = discarded_edges (calles que cerrarían un ciclo),
//                     components (número de componentes conexas)
//   summary         = presupuesto, si es conexa, y hasta 20 calles
//
// Complejidad:
//   Tiempo:  O(E log E). Armar el grafo y copiar las calles O(V + E); ordenarlas
//            O(E log E) (domina); un unite por calle O(E · α(V)); contar
//            componentes O(1) (= V - calles elegidas) y listarlos O(V · α(V)).
//   Espacio: O(V + E): copia de calles O(E); parent, rank, comp_of_root y
//            calles elegidas O(V).
//
// Empates: std::stable_sort deja las calles del mismo peso en el orden del
// CSV, así el MST es el mismo en cualquier compilador.
// Requisito del reto: Union-Find propio (unión por rango + compresión de
// caminos); el ordenamiento sí puede ser de la STL.

#include <algorithm>  // std::stable_sort
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "union_find.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/graph.hpp"
#include "urban/modules/infrastructure.hpp"

namespace urban::modules::infrastructure {

core::Expected<core::AlgorithmOutput> run_kruskal(const core::RunContext& ctx) {
    const auto& nodes = ctx.data.nodes();
    const auto& streets = ctx.data.streets();

    // Grafo compartido: valida que cada calle apunte a esquinas que existen. O(V + E).
    auto built = graph::Graph::build(nodes, streets);
    if (!built) {
        return built.error();
    }
    const graph::Graph& g = *built;
    const std::size_t n = g.node_count();

    // Copia de las calles para ordenarla: una por fila del CSV (el MST ignora
    // el sentido, así que no sirven las dos flechas de neighbors()). O(E).
    std::vector<graph::Edge> edges = g.edges();

    // De la más corta a la más larga. stable_sort deja los empates en el orden
    // del CSV, así el MST es el mismo en cualquier compilador. O(E log E).
    std::stable_sort(edges.begin(), edges.end(), [](const graph::Edge& a, const graph::Edge& b) {
        return a.weight < b.weight;
    });

    // Voraz: se toma cada calle que une dos grupos distintos; si ya estaban
    // conectados, cerraría un ciclo y se descarta. O(E · α(V)).
    UnionFind groups(n);
    std::vector<graph::Edge> chosen;  // calles del MST (o del bosque)
    chosen.reserve(n);
    double total = 0.0;         // presupuesto: suma de metros
    std::size_t discarded = 0;  // calles que cerrarían un ciclo

    for (const graph::Edge& edge : edges) {
        if (groups.unite(edge.from, edge.to)) {
            chosen.push_back(edge);  // unía dos grupos distintos: va al MST
            total += edge.weight;
        } else {
            ++discarded;  // sus esquinas ya estaban conectadas: cerraría un ciclo
        }
    }

    // Cada unite exitoso junta dos grupos en uno: si empezamos con n grupos y
    // se eligieron chosen.size() calles, quedan n - chosen.size(). O(1).
    const std::size_t component_count = n - chosen.size();
    // Una esquina sola o ninguna también cuenta como conexa.
    const bool connected = component_count <= 1;

    // Lista de cada componente: dos esquinas están en el mismo si tienen el
    // mismo representante. comp_of_root[r] = número de componente del
    // representante r (`unassigned` = todavía no tiene). O(V · α(V)).
    const std::size_t unassigned = n;
    std::vector<std::size_t> comp_of_root(n, unassigned);
    std::vector<std::vector<core::NodeId>> components;
    components.reserve(component_count);
    for (std::size_t v = 0; v < n; ++v) {
        const std::size_t root = groups.find(v);
        if (comp_of_root[root] == unassigned) {
            comp_of_root[root] = components.size();
            components.emplace_back();
        }
        components[comp_of_root[root]].push_back(g.id_of(v));
    }

    core::json::Array edges_json;
    std::vector<std::string> lines;
    const std::size_t max_lines = 20;  // el resumen no crece con V
    for (const graph::Edge& edge : chosen) {
        core::json::Value entry = core::json::object();
        entry.set("origin", g.id_of(edge.from));
        entry.set("destination", g.id_of(edge.to));
        entry.set("distance_m", edge.weight);
        edges_json.push_back(std::move(entry));
        if (lines.size() < max_lines) {
            lines.push_back(std::to_string(g.id_of(edge.from)) + " - " +
                            std::to_string(g.id_of(edge.to)) + ": " +
                            core::json::format_number(edge.weight) + " m");
        }
    }
    if (chosen.size() > max_lines) {
        lines.push_back("... y " + std::to_string(chosen.size() - max_lines) + " calles más");
    }

    core::json::Array components_json;
    for (const std::vector<core::NodeId>& members : components) {
        // emplace_back construye cada valor dentro de la lista (sin un
        // temporal que luego se mueva): así GCC 15 no da un falso
        // "maybe-uninitialized" con -Werror.
        core::json::Array members_json;
        members_json.reserve(members.size());
        for (const core::NodeId id : members) {
            members_json.emplace_back(id);
        }
        components_json.emplace_back(std::move(members_json));
    }

    core::AlgorithmOutput out;
    out.input_size = {nodes.size(), streets.size()};  // n = |nodos|, m = |calles|

    // memoria: grafo + copia ordenada de calles + elegidas + Union-Find
    // (parent y rank, dos size_t por esquina) + comp_of_root
    out.estimated_bytes = g.estimated_bytes() + core::vector_bytes(edges) +
                          core::vector_bytes(chosen) + 2 * n * sizeof(std::size_t) +
                          core::vector_bytes(comp_of_root);

    out.metrics = {{"discarded_edges", discarded}, {"components", component_count}};

    core::json::Value solution = core::json::object();
    solution.set("connected", connected);
    solution.set("total_m", total);
    solution.set("edges", std::move(edges_json));
    solution.set("components", std::move(components_json));
    out.solution = std::move(solution);

    out.summary.push_back("Presupuesto: " + core::json::format_number(total) + " m · " +
                          std::to_string(chosen.size()) + " calles");
    if (connected) {
        out.summary.push_back("Red conexa: árbol de expansión mínima");
    } else {
        out.summary.push_back("Red NO conexa: " + std::to_string(component_count) +
                              " componentes (bosque de expansión mínima)");
    }
    for (const std::string& line : lines) {
        out.summary.push_back(line);
    }
    return out;
}

}  // namespace urban::modules::infrastructure