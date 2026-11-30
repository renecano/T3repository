// Pruebas de dag_shortest_path (Módulo 2).
// Responsable: Vanessa Hermosillo.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "support/test_support.hpp"
#include "urban/core/loaders.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/routing.hpp"

namespace {

using namespace urban::core;
using json::Array;
using json::Value;
using urban::modules::routing::run_dag_shortest_path;

// Corre dag_shortest_path desde `source`. `target` y `mode` son opcionales,
// como en la línea de comandos (si no vienen, no se mandan).
Expected<AlgorithmOutput> run(const Dataset& data, NodeId source,
                              std::optional<NodeId> target = std::nullopt,
                              const std::string& mode = "") {
    ParamMap params;
    params.set("source", std::to_string(source));
    if (target) {
        params.set("target", std::to_string(*target));
    }
    if (!mode.empty()) {
        params.set("mode", mode);
    }
    return run_dag_shortest_path(RunContext{data, params});
}

// Dataset con solo dag.csv.
Dataset dag(std::vector<DagEdgeRecord> edges) {
    Dataset data;
    data.set_dag_edges(std::move(edges));
    return data;
}

// Mismo DAG que data/fixtures/dag.csv: 7 vértices, 10 arcos.
Dataset fixture_dag() {
    return dag({{1, 2, 5.0, 2},
                {1, 3, 3.0, 3},
                {2, 4, 6.0, 4},
                {3, 4, 7.0, 5},
                {3, 5, 4.0, 6},
                {4, 6, 2.0, 7},
                {5, 6, 8.0, 8},
                {2, 5, 2.0, 9},
                {6, 7, 1.0, 10},
                {5, 7, 9.0, 11}});
}

const Array& destinations_of(const AlgorithmOutput& out) {
    return out.solution.find("destinations")->as_array();
}

std::vector<NodeId> ids_of(const Value& list) {
    std::vector<NodeId> ids;
    for (const Value& id : list.as_array()) {
        ids.push_back(id.as_integer());
    }
    return ids;
}

std::vector<NodeId> path_of(const Value& destination) {
    return ids_of(*destination.find("path"));
}

// Sin target cada destino trae {target, cost, previous}. Reconstruye el camino
// a cada destino siguiendo previous hasta source (previous = null).
std::map<NodeId, std::vector<NodeId>> paths_from_previous(const Array& destinations) {
    std::map<NodeId, const Value*> previous;
    for (const Value& d : destinations) {
        previous[d.find("target")->as_integer()] = d.find("previous");
    }
    std::map<NodeId, std::vector<NodeId>> paths;
    for (const auto& [id, unused] : previous) {
        std::vector<NodeId> path = {id};
        // a lo más un paso por destino: si no, previous tendría un ciclo
        while (!previous.at(path.back())->is_null() && path.size() <= previous.size()) {
            path.push_back(previous.at(path.back())->as_integer());
        }
        std::reverse(path.begin(), path.end());
        paths[id] = path;
    }
    return paths;
}

// Peso del arco a->b según el modo: si hay arcos repetidos, el menor en
// shortest y el mayor en critical. NaN si no existe.
double arrow_weight(const std::vector<DagEdgeRecord>& edges, NodeId a, NodeId b, bool critical) {
    double best = std::numeric_limits<double>::quiet_NaN();
    for (const DagEdgeRecord& e : edges) {
        if (e.origin == a && e.destination == b) {
            if (best != best || (critical ? e.weight > best : e.weight < best)) {
                best = e.weight;
            }
        }
    }
    return best;
}

// Suma de los pesos de un camino (NaN si usa un arco que no existe).
double path_cost(const std::vector<DagEdgeRecord>& edges, const std::vector<NodeId>& path,
                 bool critical) {
    double total = 0.0;
    for (std::size_t k = 0; k + 1 < path.size(); ++k) {
        total += arrow_weight(edges, path[k], path[k + 1], critical);
    }
    return total;
}

// --- Casos normales ------------------------------------------------------------

// Sin `mode` se usa shortest: 1->3->4->6->7 = 3 + 7 + 2 + 1 = 13.
TEST(DagShortestPath, ShortestPathOnFixture) {
    auto out = run(fixture_dag(), 1, 7);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_EQ(out->solution.find("mode")->as_string(), "shortest");
    ASSERT_EQ(destinations_of(*out).size(), 1u);
    const Value& d = destinations_of(*out)[0];
    EXPECT_EQ(d.find("target")->as_integer(), 7);
    EXPECT_TRUE(d.find("reachable")->as_bool());
    EXPECT_DOUBLE_EQ(d.find("cost")->as_real(), 13.0);
    EXPECT_EQ(path_of(d), (std::vector<NodeId>{1, 3, 4, 6, 7}));
}

// mode=critical da el camino más largo (16). Hay varios empates, así que se
// revisa que el camino sea válido y sume 16, no cuál ganó.
TEST(DagShortestPath, CriticalPathOnFixture) {
    const Dataset data = fixture_dag();
    auto out = run(data, 1, 7, "critical");
    ASSERT_TRUE(out) << format_error(out.error());

    const Value& d = destinations_of(*out)[0];
    EXPECT_DOUBLE_EQ(d.find("cost")->as_real(), 16.0);
    const std::vector<NodeId> path = path_of(d);
    ASSERT_FALSE(path.empty());
    EXPECT_EQ(path.front(), 1);
    EXPECT_EQ(path.back(), 7);
    EXPECT_DOUBLE_EQ(path_cost(data.dag_edges(), path, true), 16.0);
}

// Sin target: un destino por cada vértice alcanzable (source incluido, con
// costo 0 y previous = null), en orden topológico y sin el camino completo
// (solo {target, cost, previous}). Los caminos que salen de previous son
// válidos y suman su costo.
TEST(DagShortestPath, WithoutTargetReportsEveryReachableVertex) {
    const Dataset data = fixture_dag();
    auto out = run(data, 1);
    ASSERT_TRUE(out) << format_error(out.error());

    const std::map<NodeId, double> expected = {{1, 0.0}, {2, 5.0},  {3, 3.0}, {4, 10.0},
                                               {5, 7.0}, {6, 12.0}, {7, 13.0}};
    const Array& destinations = destinations_of(*out);
    ASSERT_EQ(destinations.size(), expected.size());
    EXPECT_EQ(destinations[0].find("target")->as_integer(), 1);
    EXPECT_TRUE(destinations[0].find("previous")->is_null());

    const auto paths = paths_from_previous(destinations);
    for (const Value& d : destinations) {
        const NodeId id = d.find("target")->as_integer();
        SCOPED_TRACE("target=" + std::to_string(id));
        ASSERT_EQ(expected.count(id), 1u);
        EXPECT_EQ(d.find("path"), nullptr);
        EXPECT_DOUBLE_EQ(d.find("cost")->as_real(), expected.at(id));
        EXPECT_EQ(paths.at(id).front(), 1);
        EXPECT_DOUBLE_EQ(path_cost(data.dag_edges(), paths.at(id), false), expected.at(id));
    }
}

// Cada arco del DAG va de izquierda a derecha en topological_order.
TEST(DagShortestPath, TopologicalOrderIsValid) {
    const Dataset data = fixture_dag();
    auto out = run(data, 1);
    ASSERT_TRUE(out) << format_error(out.error());

    const std::vector<NodeId> order = ids_of(*out->solution.find("topological_order"));
    ASSERT_EQ(order.size(), 7u);
    std::map<NodeId, std::size_t> position;
    for (std::size_t i = 0; i < order.size(); ++i) {
        position[order[i]] = i;
    }
    ASSERT_EQ(position.size(), 7u);  // sin repetidos
    for (const DagEdgeRecord& e : data.dag_edges()) {
        EXPECT_LT(position.at(e.origin), position.at(e.destination))
            << e.origin << " -> " << e.destination;
    }
}

// En shortest los pesos negativos sí se permiten: 1->3->2 = 2 - 5 = -3 gana a
// 1->2 = 4. (Dijkstra no podría: daría 2 por final antes de ver el -5.)
TEST(DagShortestPath, NegativeWeightsWorkInShortestMode) {
    auto out = run(dag({{1, 2, 4.0, 2}, {1, 3, 2.0, 3}, {3, 2, -5.0, 4}}), 1, 2);
    ASSERT_TRUE(out) << format_error(out.error());

    const Value& d = destinations_of(*out)[0];
    EXPECT_DOUBLE_EQ(d.find("cost")->as_real(), -3.0);
    EXPECT_EQ(path_of(d), (std::vector<NodeId>{1, 3, 2}));
}

// --- Casos borde ---------------------------------------------------------------

// source = target: costo 0 y el camino es solo source.
TEST(DagShortestPath, SameSourceAndTarget) {
    for (const std::string mode : {"shortest", "critical"}) {
        SCOPED_TRACE(mode);
        auto out = run(fixture_dag(), 4, 4, mode);
        ASSERT_TRUE(out) << format_error(out.error());
        const Value& d = destinations_of(*out)[0];
        EXPECT_TRUE(d.find("reachable")->as_bool());
        EXPECT_DOUBLE_EQ(d.find("cost")->as_real(), 0.0);
        EXPECT_EQ(path_of(d), (std::vector<NodeId>{4}));
    }
}

// De 6 no se regresa a 1: no es error, es "sin camino", en los dos modos (en
// critical "no se llega" vale -infinito, no +infinito).
TEST(DagShortestPath, UnreachableTargetIsNotAnError) {
    for (const std::string mode : {"shortest", "critical"}) {
        SCOPED_TRACE(mode);
        auto out = run(fixture_dag(), 6, 1, mode);
        ASSERT_TRUE(out) << format_error(out.error());
        const Value& d = destinations_of(*out)[0];
        EXPECT_FALSE(d.find("reachable")->as_bool());
        EXPECT_TRUE(d.find("cost")->is_null());
        EXPECT_TRUE(path_of(d).empty());
        ASSERT_GE(out->summary.size(), 2u);
        EXPECT_TRUE(urban::test::contains(out->summary[1], "Sin camino"));
    }
}

// Sin target y desde un vértice final: solo se reporta él mismo.
TEST(DagShortestPath, SinkReachesOnlyItself) {
    auto out = run(fixture_dag(), 7);
    ASSERT_TRUE(out) << format_error(out.error());
    ASSERT_EQ(destinations_of(*out).size(), 1u);
    EXPECT_EQ(destinations_of(*out)[0].find("target")->as_integer(), 7);
    EXPECT_EQ(Value(out->metrics).find("reachable_count")->as_integer(), 1);
}

// Cadena de 100 000 vértices (1 -> 2 -> ... -> 100000): Kahn es iterativo, así
// que no hay recursión que se desborde.
TEST(DagShortestPath, LongChain) {
    const NodeId n = 100000;
    std::vector<DagEdgeRecord> edges;
    for (NodeId i = 1; i < n; ++i) {
        edges.push_back({i, i + 1, 1.0, 0});
    }
    auto out = run(dag(std::move(edges)), 1, n);
    ASSERT_TRUE(out) << format_error(out.error());
    const Value& d = destinations_of(*out)[0];
    EXPECT_DOUBLE_EQ(d.find("cost")->as_real(), static_cast<double>(n - 1));
    EXPECT_EQ(path_of(d).size(), static_cast<std::size_t>(n));
}

// Sin target sobre una cadena de 100 000 vértices: la salida es O(V) (una
// entrada por vértice, sin caminos completos, que sumarían V²/2 IDs) y el
// resumen se corta en 20 líneas más "... y N vértices más".
TEST(DagShortestPath, LongChainWithoutTargetHasLinearOutput) {
    const NodeId n = 100000;
    std::vector<DagEdgeRecord> edges;
    for (NodeId i = 1; i < n; ++i) {
        edges.push_back({i, i + 1, 1.0, 0});
    }
    auto out = run(dag(std::move(edges)), 1);
    ASSERT_TRUE(out) << format_error(out.error());

    const Array& destinations = destinations_of(*out);
    ASSERT_EQ(destinations.size(), static_cast<std::size_t>(n));
    for (const std::size_t k :
         {std::size_t{1}, std::size_t{500}, static_cast<std::size_t>(n - 1)}) {
        const Value& d = destinations[k];  // vértice k + 1, que viene de k
        EXPECT_EQ(d.find("target")->as_integer(), static_cast<NodeId>(k + 1));
        EXPECT_DOUBLE_EQ(d.find("cost")->as_real(), static_cast<double>(k));
        EXPECT_EQ(d.find("previous")->as_integer(), static_cast<NodeId>(k));
        EXPECT_EQ(d.find("path"), nullptr);
    }

    ASSERT_EQ(out->summary.size(), 22u);  // encabezado + 20 + "... y N más"
    EXPECT_TRUE(urban::test::contains(out->summary.back(), "y 99980 vértices más"))
        << out->summary.back();
}

// --- Errores -------------------------------------------------------------------

// 2 -> 3 -> 4 -> 2 es un ciclo: AlgorithmError con cuántos quedaron sin orden
// (3), uno de ellos y el ciclo completo.
TEST(DagShortestPath, CycleIsAnAlgorithmError) {
    auto out = run(dag({{1, 2, 1.0, 2}, {2, 3, 1.0, 3}, {3, 4, 1.0, 4}, {4, 2, 1.0, 5}}), 1);
    ASSERT_FALSE(out);
    EXPECT_EQ(out.error().code, ErrorCode::AlgorithmError);
    const std::string& msg = out.error().message;
    EXPECT_TRUE(urban::test::contains(msg, "ciclo")) << msg;
    EXPECT_TRUE(urban::test::contains(msg, "3 vértices sin orden topológico")) << msg;
    EXPECT_TRUE(urban::test::contains(msg, "(incluye 2; ciclo: 2 -> 3 -> 4 -> 2)") ||
                urban::test::contains(msg, "(incluye 3; ciclo: 3 -> 4 -> 2 -> 3)") ||
                urban::test::contains(msg, "(incluye 4; ciclo: 4 -> 2 -> 3 -> 4)"))
        << msg;
}

// Ejemplo de René: el ciclo es 2 <-> 3, pero 7 y 8 dependen de él y también
// quedan sin orden (aguas abajo). 7 aparece primero en dag.csv, y aun así el
// mensaje debe nombrar un vértice del ciclo, no a 7 ni a 8.
TEST(DagShortestPath, CycleErrorNamesAVertexInsideTheCycle) {
    auto out = run(
        dag({{7, 8, 1.0, 2}, {2, 3, 1.0, 3}, {3, 2, 1.0, 4}, {3, 7, 1.0, 5}, {1, 2, 1.0, 6}}), 1);
    ASSERT_FALSE(out);
    EXPECT_EQ(out.error().code, ErrorCode::AlgorithmError);
    const std::string& msg = out.error().message;
    EXPECT_TRUE(urban::test::contains(msg, "4 vértices sin orden topológico")) << msg;
    EXPECT_TRUE(urban::test::contains(msg, "(incluye 2; ciclo: 2 -> 3 -> 2)") ||
                urban::test::contains(msg, "(incluye 3; ciclo: 3 -> 2 -> 3)"))
        << msg;
}

// Un ciclo que source no alcanza también es error: nunca un resultado parcial.
TEST(DagShortestPath, CycleFarFromSourceIsStillAnError) {
    auto out = run(dag({{1, 2, 1.0, 2}, {5, 6, 1.0, 3}, {6, 5, 1.0, 4}}), 1, 2);
    ASSERT_FALSE(out);
    EXPECT_EQ(out.error().code, ErrorCode::AlgorithmError);
    EXPECT_TRUE(urban::test::contains(out.error().message, "2 vértices")) << out.error().message;
}

// Un source o target que no está en dag.csv es un parámetro inválido.
TEST(DagShortestPath, UnknownSourceOrTargetIsAnError) {
    auto bad_source = run(fixture_dag(), 99);
    ASSERT_FALSE(bad_source);
    EXPECT_EQ(bad_source.error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(urban::test::contains(bad_source.error().message, "'source'"));

    auto bad_target = run(fixture_dag(), 1, 99);
    ASSERT_FALSE(bad_target);
    EXPECT_EQ(bad_target.error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(urban::test::contains(bad_target.error().message, "'target'"));
}

// En critical una duración negativa es InvalidArgument (con su línea); el
// mismo archivo en shortest es válido.
TEST(DagShortestPath, NegativeDurationOnlyFailsInCriticalMode) {
    const Dataset data = dag({{1, 2, 4.0, 2}, {2, 3, -1.0, 3}});

    auto critical = run(data, 1, 3, "critical");
    ASSERT_FALSE(critical);
    EXPECT_EQ(critical.error().code, ErrorCode::InvalidArgument);
    EXPECT_EQ(critical.error().line, 3u);

    auto shortest = run(data, 1, 3, "shortest");
    ASSERT_TRUE(shortest) << format_error(shortest.error());
    EXPECT_DOUBLE_EQ(destinations_of(*shortest)[0].find("cost")->as_real(), 3.0);
}

// Los errores del grafo (aquí un lazo 3 -> 3) se regresan tal cual, con su línea.
TEST(DagShortestPath, PropagatesGraphErrors) {
    auto out = run(dag({{1, 2, 1.0, 2}, {3, 3, 1.0, 9}}), 1);
    ASSERT_FALSE(out);
    EXPECT_EQ(out.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(out.error().line, 9u);
}

// --- Salida completa -----------------------------------------------------------

// AlgorithmOutput trae tamaño, memoria, métricas, solución y resumen.
TEST(DagShortestPath, FillsAlgorithmOutput) {
    auto out = run(fixture_dag(), 1, 7);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_EQ(out->input_size.n, 7u);
    EXPECT_EQ(out->input_size.m, 10u);
    EXPECT_GT(out->estimated_bytes, 0u);

    const Value metrics(out->metrics);
    ASSERT_NE(metrics.find("reachable_count"), nullptr);
    ASSERT_NE(metrics.find("relaxations"), nullptr);
    EXPECT_EQ(metrics.find("reachable_count")->as_integer(), 7);
    EXPECT_GE(metrics.find("relaxations")->as_integer(), 6);  // al menos una por vértice != 1

    EXPECT_EQ(out->solution.find("source")->as_integer(), 1);
    ASSERT_EQ(out->summary.size(), 2u);
    EXPECT_TRUE(urban::test::contains(out->summary[0], "Modo: shortest"));
    EXPECT_TRUE(urban::test::contains(out->summary[1], "1 -> 3 -> 4 -> 6 -> 7"));
}

// El archivo real data/fixtures/dag.csv, cargado como lo hace el programa.
TEST(DagShortestPath, RunsOnFixtureFile) {
    auto data = load_dataset({urban::test::fixtures_dir(), {}}, {InputKind::Dag});
    ASSERT_TRUE(data) << format_error(data.error());
    auto out = run(*data, 1, 7);
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(destinations_of(*out)[0].find("cost")->as_real(), 13.0);
}

// --- Comparación contra una referencia -----------------------------------------

// Referencia lenta pero obviamente correcta (Bellman-Ford, O(V·E)): repite
// "relaja todos los arcos" hasta que nada cambie. Como no hay ciclos, termina
// también al buscar el máximo. Solo para comparar.
std::map<NodeId, double> reference_costs(const std::vector<DagEdgeRecord>& edges, NodeId source,
                                         bool critical) {
    std::map<NodeId, double> cost = {{source, 0.0}};  // ausente = no se llega
    bool changed = true;
    while (changed) {
        changed = false;
        for (const DagEdgeRecord& e : edges) {
            if (cost.count(e.origin) == 0) {
                continue;
            }
            const double candidate = cost[e.origin] + e.weight;
            const auto it = cost.find(e.destination);
            if (it == cost.end() || (critical ? candidate > it->second : candidate < it->second)) {
                cost[e.destination] = candidate;
                changed = true;
            }
        }
    }
    return cost;
}

// DAG al azar (semilla fija): 300 vértices con IDs revueltos (para que el orden
// del CSV no sea ya topológico), arcos solo de un rango menor a uno mayor y
// filas revueltas. En los dos modos, cada costo coincide con la referencia y
// cada camino (reconstruido con previous) es válido y suma su costo.
TEST(DagShortestPath, MatchesReferenceOnRandomDag) {
    std::mt19937 rng(2038);
    const std::size_t vertices = 300;
    std::vector<NodeId> id_by_rank(vertices);
    for (std::size_t i = 0; i < vertices; ++i) {
        id_by_rank[i] = static_cast<NodeId>(1000 + i * 7);
    }
    std::shuffle(id_by_rank.begin(), id_by_rank.end(), rng);

    for (const bool critical : {false, true}) {
        SCOPED_TRACE(critical ? "critical" : "shortest");
        std::uniform_int_distribution<std::size_t> pick(0, vertices - 1);
        std::uniform_int_distribution<int> weight(critical ? 0 : -20, 50);
        std::vector<DagEdgeRecord> edges;
        while (edges.size() < 1500) {
            const std::size_t a = pick(rng);
            const std::size_t b = pick(rng);
            if (a < b) {
                edges.push_back({id_by_rank[a], id_by_rank[b], static_cast<double>(weight(rng)),
                                 edges.size() + 2});
            }
        }
        std::shuffle(edges.begin(), edges.end(), rng);

        const NodeId source = id_by_rank[0];
        const std::map<NodeId, double> expected = reference_costs(edges, source, critical);
        auto out = run(dag(edges), source, std::nullopt, critical ? "critical" : "shortest");
        ASSERT_TRUE(out) << format_error(out.error());

        const Array& destinations = destinations_of(*out);
        ASSERT_EQ(destinations.size(), expected.size());
        const auto paths = paths_from_previous(destinations);
        for (const Value& d : destinations) {
            const NodeId id = d.find("target")->as_integer();
            SCOPED_TRACE("target=" + std::to_string(id));
            ASSERT_EQ(expected.count(id), 1u);
            const double cost = d.find("cost")->as_real();
            EXPECT_DOUBLE_EQ(cost, expected.at(id));

            const std::vector<NodeId>& path = paths.at(id);
            ASSERT_FALSE(path.empty());
            EXPECT_EQ(path.front(), source);
            EXPECT_EQ(path.back(), id);
            EXPECT_DOUBLE_EQ(path_cost(edges, path, critical), cost);
        }
    }
}

}  // namespace
