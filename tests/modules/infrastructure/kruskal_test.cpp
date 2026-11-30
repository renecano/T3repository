// Pruebas de kruskal (Módulo 3).
// Responsable: Vanessa Hermosillo.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "support/test_support.hpp"
#include "urban/core/loaders.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/infrastructure.hpp"

namespace {

using namespace urban::core;
using json::Array;
using json::Value;
using urban::modules::infrastructure::run_kruskal;

Expected<AlgorithmOutput> run(const Dataset& data) {
    const ParamMap params;
    return run_kruskal(RunContext{data, params});
}

// Esquinas con IDs dados (las coordenadas no importan para el MST).
std::vector<NodeRecord> nodes_with_ids(const std::vector<NodeId>& ids) {
    std::vector<NodeRecord> nodes;
    for (const NodeId id : ids) {
        nodes.push_back({id, 19.0, -99.0, "", 0});
    }
    return nodes;
}

Dataset network(const std::vector<NodeId>& ids, std::vector<StreetRecord> streets) {
    Dataset data;
    data.set_nodes(nodes_with_ids(ids));
    data.set_streets(std::move(streets));
    return data;
}

// Una calle del MST como (origen, destino, metros).
using Street = std::tuple<NodeId, NodeId, double>;

std::vector<Street> edges_of(const AlgorithmOutput& out) {
    std::vector<Street> edges;
    for (const Value& e : out.solution.find("edges")->as_array()) {
        edges.emplace_back(e.find("origin")->as_integer(), e.find("destination")->as_integer(),
                           e.find("distance_m")->as_real());
    }
    return edges;
}

// Componentes como listas de IDs ordenadas, y la lista de componentes ordenada,
// para comparar sin depender del orden de salida.
std::vector<std::vector<NodeId>> components_of(const AlgorithmOutput& out) {
    std::vector<std::vector<NodeId>> components;
    for (const Value& c : out.solution.find("components")->as_array()) {
        std::vector<NodeId> members;
        for (const Value& id : c.as_array()) {
            members.push_back(id.as_integer());
        }
        std::sort(members.begin(), members.end());
        components.push_back(members);
    }
    std::sort(components.begin(), components.end());
    return components;
}

double total_of(const AlgorithmOutput& out) {
    return out.solution.find("total_m")->as_real();
}

std::int64_t metric(const AlgorithmOutput& out, const std::string& name) {
    return Value(out.metrics).find(name)->as_integer();
}

// --- Casos normales ------------------------------------------------------------

// El ejemplo de la explicación: A-B 1, C-D 2, A-C 3 entran; B-D 4 y A-D 5
// cerrarían un ciclo. Total 6, 2 descartadas.
TEST(Kruskal, PicksCheapestEdgesThatDoNotCloseACycle) {
    auto out = run(network({1, 2, 3, 4}, {{1, 4, 5.0, false, 2},
                                          {2, 4, 4.0, false, 3},
                                          {1, 3, 3.0, false, 4},
                                          {3, 4, 2.0, false, 5},
                                          {1, 2, 1.0, false, 6}}));
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_DOUBLE_EQ(total_of(*out), 6.0);
    EXPECT_TRUE(out->solution.find("connected")->as_bool());
    EXPECT_EQ(edges_of(*out), (std::vector<Street>{{1, 2, 1.0}, {3, 4, 2.0}, {1, 3, 3.0}}));
    EXPECT_EQ(metric(*out, "discarded_edges"), 2);
    EXPECT_EQ(metric(*out, "components"), 1);
}

// El MST ignora el sentido: una calle de un solo sentido también conecta.
TEST(Kruskal, IgnoresOneWayDirection) {
    auto out = run(network({1, 2, 3}, {{2, 1, 10.0, true, 2}, {3, 2, 20.0, true, 3}}));
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_TRUE(out->solution.find("connected")->as_bool());
    EXPECT_DOUBLE_EQ(total_of(*out), 30.0);
}

// Calles paralelas (como 1<->7 en data/sample): entra la más corta y la otra
// se descarta sola al ordenar.
TEST(Kruskal, ParallelStreetsKeepTheShortest) {
    auto out = run(network({1, 7}, {{1, 7, 950.0, false, 2}, {7, 1, 900.0, false, 3}}));
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_EQ(edges_of(*out), (std::vector<Street>{{7, 1, 900.0}}));
    EXPECT_EQ(metric(*out, "discarded_edges"), 1);
}

// Empates: stable_sort deja las calles del mismo peso en el orden del CSV, así
// que el MST es siempre el mismo (en cualquier compilador).
TEST(Kruskal, TiesFollowCsvOrder) {
    auto out = run(network(
        {1, 2, 3}, {{2, 3, 100.0, false, 2}, {1, 3, 100.0, false, 3}, {1, 2, 100.0, false, 4}}));
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_EQ(edges_of(*out), (std::vector<Street>{{2, 3, 100.0}, {1, 3, 100.0}}));
}

// --- Casos borde ---------------------------------------------------------------

// Dos islas (triángulos sin calles entre sí): bosque con 2 componentes; el
// presupuesto es la suma de los dos árboles.
TEST(Kruskal, DisconnectedNetworkGivesAForest) {
    auto out = run(network({1, 2, 3, 10, 20, 30}, {{1, 2, 1.0, false, 2},
                                                   {2, 3, 2.0, false, 3},
                                                   {1, 3, 9.0, false, 4},
                                                   {10, 20, 5.0, false, 5},
                                                   {20, 30, 6.0, false, 6},
                                                   {10, 30, 7.0, false, 7}}));
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_FALSE(out->solution.find("connected")->as_bool());
    EXPECT_DOUBLE_EQ(total_of(*out), 1.0 + 2.0 + 5.0 + 6.0);
    EXPECT_EQ(edges_of(*out).size(), 4u);  // 6 esquinas - 2 componentes
    EXPECT_EQ(metric(*out, "components"), 2);
    EXPECT_EQ(components_of(*out), (std::vector<std::vector<NodeId>>{{1, 2, 3}, {10, 20, 30}}));
    ASSERT_GE(out->summary.size(), 2u);
    EXPECT_TRUE(urban::test::contains(out->summary[1], "NO conexa")) << out->summary[1];
}

// Esquinas sin calles: cada una es su propio componente y el presupuesto es 0.
TEST(Kruskal, NoStreetsMeansEveryCornerAlone) {
    auto out = run(network({5, 6, 7}, {}));
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(total_of(*out), 0.0);
    EXPECT_TRUE(edges_of(*out).empty());
    EXPECT_FALSE(out->solution.find("connected")->as_bool());
    EXPECT_EQ(components_of(*out), (std::vector<std::vector<NodeId>>{{5}, {6}, {7}}));
}

// Una sola esquina ya está "conectada" consigo misma.
TEST(Kruskal, SingleCornerIsConnected) {
    auto out = run(network({42}, {}));
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_TRUE(out->solution.find("connected")->as_bool());
    EXPECT_EQ(components_of(*out), (std::vector<std::vector<NodeId>>{{42}}));
}

// Cadena de 1 000 esquinas: 999 calles, pero el resumen se corta en 20 calles
// más "... y N calles más" (encabezado + estado + 20 + 1).
TEST(Kruskal, LongSummaryIsBounded) {
    std::vector<NodeId> ids;
    std::vector<StreetRecord> streets;
    for (NodeId i = 1; i <= 1000; ++i) {
        ids.push_back(i);
        if (i > 1) {
            streets.push_back({i - 1, i, 1.0, false, 0});
        }
    }
    auto out = run(network(ids, std::move(streets)));
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_EQ(edges_of(*out).size(), 999u);
    ASSERT_EQ(out->summary.size(), 23u);
    EXPECT_TRUE(urban::test::contains(out->summary.back(), "y 979 calles más"))
        << out->summary.back();
}

// --- Errores -------------------------------------------------------------------

// Si una calle apunta a una esquina que no existe, se regresa el error del
// grafo con su línea.
TEST(Kruskal, PropagatesGraphErrors) {
    auto out = run(network({1, 2}, {{1, 5, 100.0, false, 7}}));
    ASSERT_FALSE(out);
    EXPECT_EQ(out.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(out.error().line, 7u);
}

// --- Datos del profesor --------------------------------------------------------

// data/sample: 15 esquinas, 22 calles → 14 calles, 11 550 m, 8 descartadas,
// conexa. De las dos calles 1<->7 (900 y 950 m) entra la de 900.
TEST(Kruskal, ProfessorData) {
    auto data =
        load_dataset({urban::test::sample_dir(), {}}, {InputKind::Nodes, InputKind::Streets});
    ASSERT_TRUE(data) << format_error(data.error());
    auto out = run(*data);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_DOUBLE_EQ(total_of(*out), 11550.0);
    EXPECT_TRUE(out->solution.find("connected")->as_bool());
    const std::vector<Street> edges = edges_of(*out);
    EXPECT_EQ(edges.size(), 14u);
    EXPECT_EQ(metric(*out, "discarded_edges"), 8);
    EXPECT_EQ(metric(*out, "components"), 1);

    double sum = 0.0;
    bool has_900 = false;
    for (const auto& [a, b, w] : edges) {
        sum += w;
        if ((a == 1 && b == 7) || (a == 7 && b == 1)) {
            has_900 = w == 900.0;
        }
    }
    EXPECT_DOUBLE_EQ(sum, 11550.0);  // el total es la suma de las calles elegidas
    EXPECT_TRUE(has_900);
}

// --- Salida completa -----------------------------------------------------------

// AlgorithmOutput trae tamaño, memoria, métricas, solución y resumen.
TEST(Kruskal, FillsAlgorithmOutput) {
    const Dataset data = network({1, 2, 3}, {{1, 2, 4.0, false, 2}, {2, 3, 5.0, false, 3}});
    auto out = run(data);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_EQ(out->input_size.n, 3u);
    EXPECT_EQ(out->input_size.m, 2u);
    EXPECT_GT(out->estimated_bytes, 0u);
    EXPECT_EQ(metric(*out, "discarded_edges"), 0);
    EXPECT_EQ(metric(*out, "components"), 1);

    ASSERT_EQ(out->summary.size(), 4u);
    EXPECT_TRUE(urban::test::contains(out->summary[0], "Presupuesto: 9 m · 2 calles"))
        << out->summary[0];
    EXPECT_TRUE(urban::test::contains(out->summary[1], "Red conexa"));
    EXPECT_TRUE(urban::test::contains(out->summary[2], "1 - 2: 4 m"));
}

// --- Comparación contra una referencia -----------------------------------------

// Referencia: Prim O(V²) con matriz de adyacencia (la calle más corta entre
// cada par, sin sentido). Cuando ya no se alcanza nada, empieza otro árbol, así
// que también da el bosque. Regresa {presupuesto, número de componentes}.
std::pair<double, std::size_t> prim_reference(const Dataset& data) {
    const double inf = std::numeric_limits<double>::infinity();
    const auto& nodes = data.nodes();
    const std::size_t n = nodes.size();
    std::map<NodeId, std::size_t> position;
    for (std::size_t i = 0; i < n; ++i) {
        position[nodes[i].id] = i;
    }
    std::vector<std::vector<double>> w(n, std::vector<double>(n, inf));
    for (const StreetRecord& s : data.streets()) {
        const std::size_t a = position.at(s.origin);
        const std::size_t b = position.at(s.destination);
        w[a][b] = w[b][a] = std::min(w[a][b], s.distance_m);
    }

    std::vector<bool> in_tree(n, false);
    std::vector<double> key(n, inf);
    double total = 0.0;
    std::size_t components = 0;
    for (std::size_t step = 0; step < n; ++step) {
        std::size_t best = n;
        for (std::size_t v = 0; v < n; ++v) {
            if (!in_tree[v] && (best == n || key[v] < key[best])) {
                best = v;
            }
        }
        if (key[best] == inf) {
            ++components;  // nada lo alcanza: raíz de un árbol nuevo
        } else {
            total += key[best];
        }
        in_tree[best] = true;
        for (std::size_t v = 0; v < n; ++v) {
            if (!in_tree[v] && w[best][v] < key[v]) {
                key[v] = w[best][v];
            }
        }
    }
    return {total, components};
}

// 150 redes al azar (semilla fija): 2-40 esquinas con IDs no consecutivos,
// calles paralelas, de un sentido y pocas calles para forzar bosques; pesos
// enteros para forzar empates. Se revisa contra Prim el presupuesto y el
// número de componentes, y que las calles elegidas sean V - componentes, que
// existan en la entrada y sumen el presupuesto.
TEST(Kruskal, MatchesPrimOnRandomNetworks) {
    std::mt19937 rng(1975);
    for (int round = 0; round < 150; ++round) {
        SCOPED_TRACE("round=" + std::to_string(round));
        const std::size_t n = std::uniform_int_distribution<std::size_t>(2, 40)(rng);
        std::vector<NodeId> ids;
        for (std::size_t i = 0; i < n; ++i) {
            ids.push_back(static_cast<NodeId>(100 + 3 * i));
        }
        std::uniform_int_distribution<std::size_t> pick(0, n - 1);
        const std::size_t m = std::uniform_int_distribution<std::size_t>(0, 3 * n)(rng);
        std::vector<StreetRecord> streets;
        while (streets.size() < m) {
            const std::size_t a = pick(rng);
            const std::size_t b = pick(rng);
            if (a != b) {
                streets.push_back(
                    {ids[a], ids[b],
                     static_cast<double>(std::uniform_int_distribution<int>(1, 20)(rng)),
                     std::bernoulli_distribution(0.4)(rng), streets.size() + 2});
            }
        }
        const Dataset data = network(ids, streets);
        const auto [expected_total, expected_components] = prim_reference(data);

        auto out = run(data);
        ASSERT_TRUE(out) << format_error(out.error());
        EXPECT_DOUBLE_EQ(total_of(*out), expected_total);
        EXPECT_EQ(static_cast<std::size_t>(metric(*out, "components")), expected_components);

        const std::vector<Street> edges = edges_of(*out);
        EXPECT_EQ(edges.size(), n - expected_components);
        double sum = 0.0;
        for (const Street& street : edges) {
            // Copias normales: en C++17 una lambda no puede capturar un
            // structured binding (`auto [a, b, w]`); eso es de C++20.
            const NodeId a = std::get<0>(street);
            const NodeId b = std::get<1>(street);
            const double w = std::get<2>(street);
            sum += w;
            const bool exists =
                std::any_of(streets.begin(), streets.end(), [&](const StreetRecord& s) {
                    return s.origin == a && s.destination == b && s.distance_m == w;
                });
            EXPECT_TRUE(exists) << a << " - " << b << " (" << w << " m)";
        }
        EXPECT_DOUBLE_EQ(sum, expected_total);
    }
}

}  // namespace
