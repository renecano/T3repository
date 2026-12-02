// Pruebas cruzadas de Data & QA (Alberto Guillen).
//
// Cada algoritmo implementado se compara contra una referencia independiente,
// lenta pero obviamente correcta, sobre muchos grafos aleatorios con semilla
// fija (reproducibles). Las pruebas del dueño cubren casos a mano y los datos
// del profesor; aquí se buscan los casos raros que nadie escribe a mano:
// calles paralelas, mezcla de sentidos, componentes desconectadas, empates.
//
// Referencias (todas exactas, sin poda ni heurística):
//   dijkstra             -> Bellman-Ford O(V·E) y Floyd-Warshall O(V³), todos los pares
//   knapsack_01          -> enumerar los 2^n subconjuntos, O(2^n · n)
//   tsp_branch_and_bound -> enumerar las (n-1)! rutas con el origen fijo, O(n!)
// Los pesos son enteros o múltiplos de 1/4 (exactos en binario) para poder
// comparar con igualdad exacta sin depender del orden de las sumas.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "urban/core/loaders.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/logistics.hpp"
#include "urban/modules/routing.hpp"

namespace {

using namespace urban::core;

constexpr double kInf = std::numeric_limits<double>::infinity();

// Grafo aleatorio: IDs no consecutivos (salto de 3) para no depender de que
// ID == posición. Distancias enteras para forzar empates entre rutas. Con un
// solo nodo no hay calles (el grafo rechaza lazos).
Dataset random_graph(std::mt19937& rng, int min_nodes = 2, int max_nodes = 60) {
    std::uniform_int_distribution<int> node_count(min_nodes, max_nodes);
    const int n = node_count(rng);
    std::uniform_int_distribution<int> edge_factor(0, 3);  // 0 => casi sin calles
    const int m = n == 1 ? 0 : n * edge_factor(rng) + 1;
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

// Referencia: Floyd-Warshall, O(V³). Matriz de todos los pares por posición.
std::vector<std::vector<double>> floyd_warshall(const Dataset& data) {
    const std::size_t n = data.nodes().size();
    std::vector<std::vector<double>> dist(n, std::vector<double>(n, kInf));
    for (std::size_t i = 0; i < n; ++i) {
        dist[i][i] = 0.0;
    }
    for (const StreetRecord& s : data.streets()) {
        const std::size_t a = position(data, s.origin);
        const std::size_t b = position(data, s.destination);
        dist[a][b] = std::min(dist[a][b], s.distance_m);
        if (!s.one_way) {
            dist[b][a] = std::min(dist[b][a], s.distance_m);
        }
    }
    for (std::size_t k = 0; k < n; ++k) {
        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = 0; j < n; ++j) {
                dist[i][j] = std::min(dist[i][j], dist[i][k] + dist[k][j]);
            }
        }
    }
    return dist;
}

// 150 grafos de 1 a 25 nodos, TODAS las parejas (incluye origen == destino):
// una referencia distinta de Bellman-Ford que no comparte el bucle de relajación.
TEST(QaCrossCheck, DijkstraMatchesFloydWarshallOnAllPairs) {
    std::mt19937 rng(20261202);
    for (int graph = 0; graph < 150; ++graph) {
        const Dataset data = random_graph(rng, 1, 25);
        const auto& nodes = data.nodes();
        const auto expected = floyd_warshall(data);

        for (std::size_t i = 0; i < nodes.size(); ++i) {
            for (std::size_t j = 0; j < nodes.size(); ++j) {
                SCOPED_TRACE("graph=" + std::to_string(graph) +
                             " origin=" + std::to_string(nodes[i].id) +
                             " destination=" + std::to_string(nodes[j].id));
                ParamMap params;
                params.set("origin", std::to_string(nodes[i].id));
                params.set("destination", std::to_string(nodes[j].id));
                auto out = urban::modules::routing::run_dijkstra(RunContext{data, params});
                if (!out && out.error().code == ErrorCode::NotImplemented) {
                    GTEST_SKIP() << "dijkstra sigue como stub";
                }
                ASSERT_TRUE(out) << format_error(out.error());

                const bool reachable = out->solution.find("reachable")->as_bool();
                ASSERT_EQ(reachable, expected[i][j] < kInf);
                if (!reachable) {
                    continue;
                }
                const double distance = out->solution.find("distance_m")->as_real();
                EXPECT_DOUBLE_EQ(distance, expected[i][j]);
                const auto& path = out->solution.find("path")->as_array();
                ASSERT_FALSE(path.empty());
                EXPECT_EQ(path.front().as_integer(), nodes[i].id);
                EXPECT_EQ(path.back().as_integer(), nodes[j].id);
                double total = 0.0;
                for (std::size_t k = 0; k + 1 < path.size(); ++k) {
                    total += step_cost(data, path[k].as_integer(), path[k + 1].as_integer());
                }
                EXPECT_DOUBLE_EQ(total, distance);
            }
        }
    }
}

// --- knapsack_01 ------------------------------------------------------------

// Referencia: probar los 2^n subconjuntos y quedarse con el mejor que cabe.
double knapsack_brute_force(const std::vector<SupplyRecord>& supplies, std::int64_t capacity) {
    double best = 0.0;
    const std::uint32_t subsets = 1u << supplies.size();
    for (std::uint32_t mask = 0; mask < subsets; ++mask) {
        std::int64_t weight = 0;
        double value = 0.0;
        for (std::size_t i = 0; i < supplies.size(); ++i) {
            if ((mask >> i) & 1u) {
                weight += supplies[i].weight_kg;
                value += supplies[i].value;
            }
        }
        if (weight <= capacity) {
            best = std::max(best, value);
        }
    }
    return best;
}

// Corre knapsack_01 y comprueba que la selección sea válida y valga lo que
// reporta. Devuelve max_value (o NaN si el algoritmo falló).
double checked_knapsack(const std::vector<SupplyRecord>& supplies, std::int64_t capacity) {
    Dataset data;
    data.set_supplies(supplies);
    ParamMap params;
    params.set("capacity", std::to_string(capacity));
    auto out = urban::modules::logistics::run_knapsack_01(RunContext{data, params});
    if (!out) {
        ADD_FAILURE() << format_error(out.error());
        return std::nan("");
    }
    std::unordered_map<std::string, const SupplyRecord*> by_id;
    for (const SupplyRecord& s : supplies) {
        by_id[s.id] = &s;
    }
    std::set<std::string> seen;
    std::int64_t weight = 0;
    double value = 0.0;
    for (const auto& id : out->solution.find("selected_ids")->as_array()) {
        const std::string& key = id.as_string();
        EXPECT_TRUE(seen.insert(key).second) << "suministro repetido: " << key;
        const auto it = by_id.find(key);
        if (it == by_id.end()) {
            ADD_FAILURE() << "suministro inexistente: " << key;
            continue;
        }
        weight += it->second->weight_kg;
        value += it->second->value;
    }
    const double max_value = out->solution.find("max_value")->as_real();
    EXPECT_LE(weight, capacity);
    EXPECT_EQ(out->solution.find("used_weight_kg")->as_integer(), weight);
    EXPECT_DOUBLE_EQ(value, max_value);
    return max_value;
}

// 200 instancias de 0 a 14 artículos. Valores enteros o en cuartos, con ceros
// y repetidos para provocar empates; capacidad desde 1 hasta más que el total.
TEST(QaCrossCheck, KnapsackMatchesSubsetEnumeration) {
    std::mt19937 rng(20261203);
    std::uniform_int_distribution<int> count(0, 14);
    std::uniform_int_distribution<std::int64_t> weight(1, 30);
    std::uniform_int_distribution<int> quarters(0, 200);
    std::bernoulli_distribution integer_value(0.5);
    for (int instance = 0; instance < 200; ++instance) {
        std::vector<SupplyRecord> supplies;
        const int n = count(rng);
        std::int64_t total_weight = 0;
        for (int i = 0; i < n; ++i) {
            const std::int64_t w = weight(rng);
            const int q = quarters(rng);
            const double v = integer_value(rng) ? static_cast<double>(q / 4) : q / 4.0;
            supplies.push_back({"S" + std::to_string(i + 1), "", w, v, 0});
            total_weight += w;
        }
        std::uniform_int_distribution<std::int64_t> cap(1, total_weight + 5);
        const std::int64_t capacity = cap(rng);
        SCOPED_TRACE("instance=" + std::to_string(instance) + " n=" + std::to_string(n) +
                     " capacity=" + std::to_string(capacity));
        EXPECT_DOUBLE_EQ(checked_knapsack(supplies, capacity),
                         knapsack_brute_force(supplies, capacity));
    }
}

// Bordes que el generador aleatorio rara vez produce.
TEST(QaCrossCheck, KnapsackEdgeCases) {
    // Sin suministros: valor 0 y selección vacía.
    EXPECT_DOUBLE_EQ(checked_knapsack({}, 10), 0.0);
    // Un artículo que cabe exacto (peso == capacidad) se toma.
    EXPECT_DOUBLE_EQ(checked_knapsack({{"A", "", 7, 3.0, 0}}, 7), 3.0);
    // Capacidad 1: solo cuentan los de peso 1.
    const std::vector<SupplyRecord> light = {
        {"A", "", 1, 2.0, 0}, {"B", "", 2, 9.0, 0}, {"C", "", 1, 5.0, 0}};
    EXPECT_DOUBLE_EQ(checked_knapsack(light, 1), 5.0);
    // Todo cabe: el óptimo es la suma de todos los valores.
    EXPECT_DOUBLE_EQ(checked_knapsack(light, 100), 16.0);
    // El codicioso por razón valor/peso falla aquí (toma A y ya no cabe B).
    const std::vector<SupplyRecord> greedy_trap = {{"A", "", 1, 2.0, 0}, {"B", "", 10, 15.0, 0}};
    EXPECT_DOUBLE_EQ(checked_knapsack(greedy_trap, 10), 15.0);
}

// --- tsp_branch_and_bound ---------------------------------------------------

TspMatrix make_matrix(const std::vector<double>& distances, std::size_t n) {
    TspMatrix m;
    for (std::size_t i = 0; i < n; ++i) {
        m.labels.push_back((i + 1 < 10 ? "P0" : "P") + std::to_string(i + 1));
    }
    m.distances = distances;
    return m;
}

double tour_cost(const TspMatrix& m, const std::vector<std::size_t>& order) {
    double cost = 0.0;
    for (std::size_t k = 0; k + 1 < order.size(); ++k) {
        cost += m.at(order[k], order[k + 1]);
    }
    return cost + m.at(order.back(), order.front());
}

// Referencia: las (n-1)! rutas con el punto 0 fijo, en orden lexicográfico.
double tsp_brute_force(const TspMatrix& m) {
    std::vector<std::size_t> order(m.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    double best = kInf;
    do {
        best = std::min(best, tour_cost(m, order));
    } while (std::next_permutation(order.begin() + 1, order.end()));
    return best;
}

// Corre el TSP y comprueba la ruta: empieza y termina en P01, visita cada punto
// una vez y su costo recalculado es el reportado.
void expect_tsp_optimal(const TspMatrix& m) {
    Dataset data;
    data.set_tsp_matrix(m);
    auto out = urban::modules::logistics::run_tsp_branch_and_bound(RunContext{data, ParamMap{}});
    ASSERT_TRUE(out) << format_error(out.error());

    const auto& tour = out->solution.find("tour")->as_array();
    ASSERT_EQ(tour.size(), m.size() + 1);
    EXPECT_EQ(tour.front().as_string(), m.labels.front());
    EXPECT_EQ(tour.back().as_string(), m.labels.front());
    std::vector<std::size_t> order;
    for (std::size_t k = 0; k + 1 < tour.size(); ++k) {
        const auto it = std::find(m.labels.begin(), m.labels.end(), tour[k].as_string());
        ASSERT_NE(it, m.labels.end()) << tour[k].as_string();
        order.push_back(static_cast<std::size_t>(it - m.labels.begin()));
    }
    EXPECT_EQ(std::set<std::size_t>(order.begin(), order.end()).size(), m.size());

    const double cost = out->solution.find("cost")->as_real();
    EXPECT_DOUBLE_EQ(tour_cost(m, order), cost);
    EXPECT_DOUBLE_EQ(cost, tsp_brute_force(m));
}

enum class Shape { Symmetric, Asymmetric };

// Distancias enteras de lo..hi (o en mitades): pocos valores distintos => muchos empates.
TspMatrix random_matrix(std::mt19937& rng, std::size_t n, Shape shape, int lo, int hi,
                        bool halves) {
    std::uniform_int_distribution<int> pick(lo, hi);
    std::vector<double> d(n * n, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < n; ++j) {
            if (i == j || (shape == Shape::Symmetric && j < i)) {
                continue;
            }
            const double v = halves ? pick(rng) / 2.0 : pick(rng);
            d[i * n + j] = v;
            if (shape == Shape::Symmetric) {
                d[j * n + i] = v;
            }
        }
    }
    return make_matrix(d, n);
}

// n = 10 y 11 (el reto exige 10–15; más de 11 la fuerza bruta ya es lenta con
// sanitizers). Simétricas y asimétricas, con rangos amplios y estrechos.
TEST(QaCrossCheck, TspMatchesPermutationEnumeration) {
    std::mt19937 rng(20261204);
    struct Case {
        std::size_t n;
        Shape shape;
        int lo, hi;
        bool halves;
    };
    const std::vector<Case> cases = {
        {10, Shape::Symmetric, 1, 100, false},  {10, Shape::Symmetric, 1, 100, false},
        {10, Shape::Asymmetric, 1, 100, false}, {10, Shape::Asymmetric, 1, 100, false},
        {10, Shape::Symmetric, 1, 3, false},    {10, Shape::Asymmetric, 0, 4, false},
        {10, Shape::Symmetric, 1, 50, true},    {11, Shape::Symmetric, 1, 100, false},
        {11, Shape::Asymmetric, 1, 100, true},
    };
    for (std::size_t c = 0; c < cases.size(); ++c) {
        const Case& k = cases[c];
        SCOPED_TRACE("case=" + std::to_string(c) + " n=" + std::to_string(k.n));
        expect_tsp_optimal(random_matrix(rng, k.n, k.shape, k.lo, k.hi, k.halves));
    }
}

// Bordes: todas las distancias iguales (toda ruta es óptima; la poda con
// igualdad no debe descartar la única que encontró) y todo en cero.
TEST(QaCrossCheck, TspEdgeCases) {
    for (const double value : {7.0, 0.0}) {
        SCOPED_TRACE("value=" + std::to_string(value));
        std::vector<double> d(100, value);
        for (std::size_t i = 0; i < 10; ++i) {
            d[i * 10 + i] = 0.0;
        }
        expect_tsp_optimal(make_matrix(d, 10));
    }
    // Una sola ruta barata en una matriz cara: 0->1->...->9->0 cuesta 10 y
    // cualquier otro arco cuesta 100 (matriz asimétrica).
    std::vector<double> d(100, 100.0);
    for (std::size_t i = 0; i < 10; ++i) {
        d[i * 10 + i] = 0.0;
        d[i * 10 + (i + 1) % 10] = 1.0;
    }
    expect_tsp_optimal(make_matrix(d, 10));
    // Lo mismo pero la ruta barata va al revés de la numeración (9->8->...->0).
    std::vector<double> r(100, 100.0);
    for (std::size_t i = 0; i < 10; ++i) {
        r[i * 10 + i] = 0.0;
        r[((i + 1) % 10) * 10 + i] = 1.0;
    }
    expect_tsp_optimal(make_matrix(r, 10));
}

}  // namespace
