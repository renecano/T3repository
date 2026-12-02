// El Dijkstra sin heap del benchmark (naive_dijkstra.hpp) tiene que dar las
// mismas distancias que el Dijkstra con heap del motor; si no, la comparación de
// tiempos no vale nada. Data & QA (Alberto Guillen).

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "naive_dijkstra.hpp"
#include "urban/core/loaders.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/graph.hpp"
#include "urban/modules/routing.hpp"

namespace {

using namespace urban::core;

// 1 a 25 esquinas con calles de un sentido, paralelas y desconectadas.
Dataset small_random_graph(std::mt19937& rng) {
    const int n = std::uniform_int_distribution<int>(1, 25)(rng);
    const int m = n == 1 ? 0 : n * std::uniform_int_distribution<int>(0, 3)(rng) + 1;
    std::uniform_int_distribution<int> pick(0, n - 1);
    std::uniform_int_distribution<int> length(1, 20);
    std::bernoulli_distribution one_way(0.4);
    std::vector<NodeRecord> nodes;
    for (int i = 0; i < n; ++i) {
        nodes.push_back({static_cast<NodeId>(2 * i + 5), 19.0, -99.0, "", 0});
    }
    std::vector<StreetRecord> streets;
    for (int k = 0; k < m; ++k) {
        const int a = pick(rng);
        const int b = (a + 1 + pick(rng) % (n - 1)) % n;  // nunca un lazo
        streets.push_back(
            {nodes[a].id, nodes[b].id, static_cast<double>(length(rng)), one_way(rng), 0});
    }
    Dataset data;
    data.set_nodes(std::move(nodes));
    data.set_streets(std::move(streets));
    return data;
}

TEST(QaNaiveDijkstra, MatchesHeapDijkstraOnAllPairs) {
    std::mt19937 rng(20261205);
    for (int graph = 0; graph < 100; ++graph) {
        const Dataset data = small_random_graph(rng);
        auto g = urban::modules::graph::Graph::build(data.nodes(), data.streets());
        ASSERT_TRUE(g) << format_error(g.error());
        for (const NodeRecord& from : data.nodes()) {
            for (const NodeRecord& to : data.nodes()) {
                SCOPED_TRACE("graph=" + std::to_string(graph) + " origin=" +
                             std::to_string(from.id) + " destination=" + std::to_string(to.id));
                ParamMap params;
                params.set("origin", std::to_string(from.id));
                params.set("destination", std::to_string(to.id));
                auto out = urban::modules::routing::run_dijkstra(RunContext{data, params});
                ASSERT_TRUE(out) << format_error(out.error());

                const double naive =
                    urban::qa::naive_dijkstra(*g, g->index_of(from.id), g->index_of(to.id));
                if (out->solution.find("reachable")->as_bool()) {
                    EXPECT_DOUBLE_EQ(naive, out->solution.find("distance_m")->as_real());
                } else {
                    EXPECT_EQ(naive, std::numeric_limits<double>::infinity());
                }
            }
        }
    }
}

}  // namespace
