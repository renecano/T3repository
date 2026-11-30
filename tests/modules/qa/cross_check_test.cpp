// Pruebas cruzadas de Data & QA (Alberto Guillen).
//
// Cada algoritmo implementado se compara contra una referencia independiente,
// lenta pero obviamente correcta, sobre muchos grafos aleatorios con semilla
// fija (reproducibles). Las pruebas del dueño cubren casos a mano y los datos
// del profesor; aquí se buscan los casos raros que nadie escribe a mano:
// calles paralelas, mezcla de sentidos, componentes desconectadas, empates.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "urban/core/loaders.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/routing.hpp"

namespace {

using namespace urban::core;

constexpr double kInf = std::numeric_limits<double>::infinity();

// Grafo aleatorio: IDs no consecutivos (salto de 3) para no depender de que
// ID == posición. Distancias enteras para forzar empates entre rutas.
Dataset random_graph(std::mt19937& rng) {
    std::uniform_int_distribution<int> node_count(2, 60);
    const int n = node_count(rng);
    std::uniform_int_distribution<int> edge_factor(0, 3);  // 0 => casi sin calles
    const int m = n * edge_factor(rng) + 1;
    std::uniform_int_distribution<int> pick(0, n - 1);
    std::uniform_int_distribution<int> length(1, 20);
    std::bernoulli_distribution one_way(0.4);

    std::vector<NodeRecord> nodes;
    for (int i = 0; i < n; ++i) {
        nodes.push_back({static_cast<NodeId>(3 * i + 1), 19.0 + 0.001 * i, -99.0, "", 0});
    }
    std::vector<StreetRecord> streets;
    for (int k = 0; k < m; ++k) {
        const int a = pick(rng);
        int b = pick(rng);
        if (a == b) {
            b = (a + 1) % n;
        }
        streets.push_back(
            {nodes[a].id, nodes[b].id, static_cast<double>(length(rng)), one_way(rng), 0});
    }
    Dataset data;
    data.set_nodes(std::move(nodes));
    data.set_streets(std::move(streets));
    return data;
}

std::size_t position(const Dataset& data, NodeId id) {
    for (std::size_t i = 0; i < data.nodes().size(); ++i) {
        if (data.nodes()[i].id == id) {
            return i;
        }
    }
    return data.nodes().size();
}

// Referencia: Bellman-Ford, O(V·E). Relaja todas las calles hasta que nada cambie.
std::vector<double> bellman_ford(const Dataset& data, NodeId origin) {
    std::vector<double> dist(data.nodes().size(), kInf);
    dist[position(data, origin)] = 0.0;
    for (bool changed = true; changed;) {
        changed = false;
        for (const StreetRecord& s : data.streets()) {
            const std::size_t a = position(data, s.origin);
            const std::size_t b = position(data, s.destination);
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

// Calle más corta que permite ir de a a b en el sentido permitido.
double step_cost(const Dataset& data, NodeId a, NodeId b) {
    double best = kInf;
    for (const StreetRecord& s : data.streets()) {
        const bool forward = s.origin == a && s.destination == b;
        const bool backward = !s.one_way && s.origin == b && s.destination == a;
        if ((forward || backward) && s.distance_m < best) {
            best = s.distance_m;
        }
    }
    return best;
}

// 200 grafos x 5 parejas: distancia, alcanzabilidad y validez de la ruta.
TEST(QaCrossCheck, DijkstraMatchesBellmanFordOnRandomGraphs) {
    std::mt19937 rng(20261129);
    for (int graph = 0; graph < 200; ++graph) {
        const Dataset data = random_graph(rng);
        const auto& nodes = data.nodes();
        std::uniform_int_distribution<std::size_t> pick(0, nodes.size() - 1);

        for (int pair = 0; pair < 5; ++pair) {
            const NodeId origin = nodes[pick(rng)].id;
            const NodeId destination = nodes[pick(rng)].id;
            SCOPED_TRACE("graph=" + std::to_string(graph) + " origin=" + std::to_string(origin) +
                         " destination=" + std::to_string(destination));

            ParamMap params;
            params.set("origin", std::to_string(origin));
            params.set("destination", std::to_string(destination));
            auto out = urban::modules::routing::run_dijkstra(RunContext{data, params});
            if (!out && out.error().code == ErrorCode::NotImplemented) {
                GTEST_SKIP() << "dijkstra sigue como stub";
            }
            ASSERT_TRUE(out) << format_error(out.error());

            const double expected = bellman_ford(data, origin)[position(data, destination)];
            const bool reachable = out->solution.find("reachable")->as_bool();
            ASSERT_EQ(reachable, expected < kInf);
            if (!reachable) {
                EXPECT_TRUE(out->solution.find("distance_m")->is_null());
                EXPECT_TRUE(out->solution.find("path")->as_array().empty());
                continue;
            }
            const double distance = out->solution.find("distance_m")->as_real();
            EXPECT_DOUBLE_EQ(distance, expected);

            // La ruta va de origen a destino, usa calles reales y suma la distancia.
            const auto& path = out->solution.find("path")->as_array();
            ASSERT_FALSE(path.empty());
            EXPECT_EQ(path.front().as_integer(), origin);
            EXPECT_EQ(path.back().as_integer(), destination);
            double total = 0.0;
            for (std::size_t k = 0; k + 1 < path.size(); ++k) {
                total += step_cost(data, path[k].as_integer(), path[k + 1].as_integer());
            }
            EXPECT_DOUBLE_EQ(total, distance);
        }
    }
}

}  // namespace
