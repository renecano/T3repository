// Pruebas de dijkstra (Módulo 2).
// Responsable: Vanessa Hermosillo.

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "support/test_support.hpp"
#include "urban/core/loaders.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/routing.hpp"

namespace {

using namespace urban::core;
using urban::modules::routing::run_dijkstra;

// Corre dijkstra sobre `data` de `origin` a `destination`.
Expected<AlgorithmOutput> run(const Dataset& data, NodeId origin, NodeId destination) {
    ParamMap params;
    params.set("origin", std::to_string(origin));
    params.set("destination", std::to_string(destination));
    return run_dijkstra(RunContext{data, params});
}

// Lista de IDs de la ruta en `solution.path`.
std::vector<NodeId> path_of(const AlgorithmOutput& out) {
    std::vector<NodeId> path;
    for (const json::Value& id : out.solution.find("path")->as_array()) {
        path.push_back(id.as_integer());
    }
    return path;
}

// Tres esquinas: 1-2 (100 m, doble), 2->3 (50 m, un sentido), 1-3 (400 m, doble).
Dataset tiny_graph() {
    Dataset data;
    data.set_nodes({{1, 19.0, -99.0, "A", 0}, {2, 19.0, -99.1, "B", 0}, {3, 19.1, -99.0, "C", 0}});
    data.set_streets({{1, 2, 100.0, false, 0}, {2, 3, 50.0, true, 0}, {1, 3, 400.0, false, 0}});
    return data;
}

// --- Casos normales ------------------------------------------------------------

// Dos calles cortas (100 + 50) ganan a una directa larga (400).
TEST(Dijkstra, PrefersShorterTwoHopPath) {
    auto out = run(tiny_graph(), 1, 3);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_TRUE(out->solution.find("reachable")->as_bool());
    EXPECT_DOUBLE_EQ(out->solution.find("distance_m")->as_real(), 150.0);
    EXPECT_EQ(path_of(*out), (std::vector<NodeId>{1, 2, 3}));
}

// 2->3 es de un solo sentido: de 3 a 2 hay que rodear por 1 (400 + 100).
TEST(Dijkstra, RespectsOneWayStreets) {
    auto out = run(tiny_graph(), 3, 2);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_DOUBLE_EQ(out->solution.find("distance_m")->as_real(), 500.0);
    EXPECT_EQ(path_of(*out), (std::vector<NodeId>{3, 1, 2}));
}

// --- Casos borde ---------------------------------------------------------------

// Origen = destino: distancia 0 y la ruta es solo el origen.
TEST(Dijkstra, SameOriginAndDestination) {
    auto out = run(tiny_graph(), 2, 2);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_TRUE(out->solution.find("reachable")->as_bool());
    EXPECT_DOUBLE_EQ(out->solution.find("distance_m")->as_real(), 0.0);
    EXPECT_EQ(path_of(*out), (std::vector<NodeId>{2}));
}

// Sin camino posible: no es error, la respuesta es "sin ruta".
TEST(Dijkstra, UnreachableDestinationIsNotAnError) {
    Dataset data;
    data.set_nodes({{1, 19.0, -99.0, "", 0}, {2, 19.0, -99.1, "", 0}, {3, 19.1, -99.0, "", 0}});
    data.set_streets({{1, 2, 100.0, true, 0}});  // 3 queda aislado; de 2 no se vuelve a 1

    for (const auto& [origin, destination] : {std::pair<NodeId, NodeId>{1, 3}, {2, 1}}) {
        auto out = run(data, origin, destination);
        ASSERT_TRUE(out) << format_error(out.error());
        EXPECT_FALSE(out->solution.find("reachable")->as_bool());
        EXPECT_TRUE(out->solution.find("distance_m")->is_null());
        EXPECT_TRUE(path_of(*out).empty());
        ASSERT_FALSE(out->summary.empty());
        EXPECT_TRUE(urban::test::contains(out->summary[0], "Sin ruta"));
    }
}

// --- Errores -------------------------------------------------------------------

// Un origen o destino que no está en nodos.csv es un parámetro inválido.
TEST(Dijkstra, UnknownOriginOrDestinationIsAnError) {
    auto bad_origin = run(tiny_graph(), 99, 1);
    ASSERT_FALSE(bad_origin);
    EXPECT_EQ(bad_origin.error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(urban::test::contains(bad_origin.error().message, "'origin'"));

    auto bad_destination = run(tiny_graph(), 1, 99);
    ASSERT_FALSE(bad_destination);
    EXPECT_EQ(bad_destination.error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(urban::test::contains(bad_destination.error().message, "'destination'"));
}

// Si las calles no cuadran con los nodos, se regresa el error del grafo.
TEST(Dijkstra, PropagatesGraphErrors) {
    Dataset data;
    data.set_nodes({{1, 19.0, -99.0, "", 0}, {2, 19.0, -99.1, "", 0}});
    data.set_streets({{1, 5, 100.0, false, 7}});
    auto out = run(data, 1, 2);
    ASSERT_FALSE(out);
    EXPECT_EQ(out.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(out.error().line, 7u);
}

// --- Salida completa -----------------------------------------------------------

// AlgorithmOutput trae tamaño, memoria, métricas y resumen.
TEST(Dijkstra, FillsAlgorithmOutput) {
    const Dataset data = tiny_graph();
    auto out = run(data, 1, 3);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_EQ(out->input_size.n, data.nodes().size());
    EXPECT_EQ(out->input_size.m, data.streets().size());
    EXPECT_GT(out->estimated_bytes, 0u);

    const json::Value metrics(out->metrics);
    ASSERT_NE(metrics.find("extractions"), nullptr);
    ASSERT_NE(metrics.find("relaxations"), nullptr);
    ASSERT_NE(metrics.find("max_heap_size"), nullptr);
    EXPECT_GE(metrics.find("extractions")->as_integer(), 1);
    EXPECT_GE(metrics.find("relaxations")->as_integer(), 1);

    ASSERT_EQ(out->summary.size(), 2u);
    EXPECT_TRUE(urban::test::contains(out->summary[1], "1 -> 2 -> 3"));
}

// --- Datos del profesor --------------------------------------------------------

// Referencia lenta pero obviamente correcta (Bellman-Ford, O(V·E)): repite
// "relaja todas las flechas" hasta que nada cambie. Solo para comparar.
std::vector<double> reference_distances(const Dataset& data, NodeId origin) {
    const double inf = std::numeric_limits<double>::infinity();
    const auto& nodes = data.nodes();
    auto position = [&](NodeId id) {
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (nodes[i].id == id) {
                return i;
            }
        }
        return nodes.size();
    };

    std::vector<double> dist(nodes.size(), inf);
    dist[position(origin)] = 0.0;
    bool changed = true;
    while (changed) {
        changed = false;
        for (const StreetRecord& s : data.streets()) {
            const std::size_t a = position(s.origin);
            const std::size_t b = position(s.destination);
            if (dist[a] + s.distance_m < dist[b]) {
                dist[b] = dist[a] + s.distance_m;
                changed = true;
            }
            if (!s.one_way && dist[b] + s.distance_m < dist[a]) {
                dist[a] = dist[b] + s.distance_m;
                changed = true;
            }
        }
    }
    return dist;
}

// Peso de la calle más corta que permite ir de a a b (infinito si no hay).
double arrow_weight(const Dataset& data, NodeId a, NodeId b) {
    double best = std::numeric_limits<double>::infinity();
    for (const StreetRecord& s : data.streets()) {
        const bool forward = s.origin == a && s.destination == b;
        const bool backward = !s.one_way && s.origin == b && s.destination == a;
        if ((forward || backward) && s.distance_m < best) {
            best = s.distance_m;
        }
    }
    return best;
}

// Todas las parejas origen/destino de los datos del profesor (15 x 15):
//  - la distancia coincide con la referencia,
//  - la ruta empieza en el origen, termina en el destino, usa calles que
//    existen en el sentido permitido, y la suma de sus pesos es la distancia.
TEST(Dijkstra, MatchesReferenceOnAllProfessorPairs) {
    auto data =
        load_dataset({urban::test::sample_dir(), {}}, {InputKind::Nodes, InputKind::Streets});
    ASSERT_TRUE(data) << format_error(data.error());
    const auto& nodes = data->nodes();

    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const std::vector<double> expected = reference_distances(*data, nodes[i].id);
        for (std::size_t j = 0; j < nodes.size(); ++j) {
            const NodeId origin = nodes[i].id;
            const NodeId destination = nodes[j].id;
            SCOPED_TRACE("origin=" + std::to_string(origin) +
                         " destination=" + std::to_string(destination));

            auto out = run(*data, origin, destination);
            ASSERT_TRUE(out) << format_error(out.error());

            const bool reachable = out->solution.find("reachable")->as_bool();
            ASSERT_EQ(reachable, expected[j] < std::numeric_limits<double>::infinity());
            if (!reachable) {
                continue;
            }
            const double distance = out->solution.find("distance_m")->as_real();
            EXPECT_DOUBLE_EQ(distance, expected[j]);

            const std::vector<NodeId> path = path_of(*out);
            ASSERT_FALSE(path.empty());
            EXPECT_EQ(path.front(), origin);
            EXPECT_EQ(path.back(), destination);
            double total = 0.0;
            for (std::size_t k = 0; k + 1 < path.size(); ++k) {
                total += arrow_weight(*data, path[k], path[k + 1]);
            }
            EXPECT_DOUBLE_EQ(total, distance);
        }
    }
}

}  // namespace
