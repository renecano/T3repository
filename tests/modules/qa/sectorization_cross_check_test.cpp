// Pruebas cruzadas del Módulo 5 – Sectorización (Data & QA, Alberto Guillen).
//
// Referencias independientes, lentas pero obviamente correctas, con semilla fija:
//   voronoi_locate -> recorrer todas las estaciones con la misma proyección (igualdad
//                     exacta, incluido el desempate por ID) y, sobre las estaciones reales
//                     del DENUE, la distancia de gran círculo (haversine).
//   optimal_bst    -> enumerar todos los ABB posibles (recursión sin memoización: los
//                     Catalan(n) árboles) y el ABB balanceado por mediana, calculado aparte.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "support/test_support.hpp"
#include "urban/core/loaders.hpp"
#include "urban/modules/sectorization.hpp"

namespace {

using namespace urban::core;
using urban::modules::sectorization::run_optimal_bst;
using urban::modules::sectorization::run_voronoi_locate;

constexpr double kPi = 3.14159265358979323846;
constexpr double kEarthRadius = 6371008.8;  // el mismo radio que el motor y docs/data-contracts.md
constexpr double kRadians = kPi / 180.0;

std::string exact(double value) {
    std::ostringstream text;
    text << std::setprecision(17) << value;
    return text.str();
}

struct Pick {
    std::string id;
    double distance_m = 0.0;
};

Pick engine_voronoi(const std::vector<StationRecord>& stations, double lat, double lon) {
    Dataset data;
    data.set_stations(stations);
    ParamMap params;
    params.set("lat", exact(lat));
    params.set("lon", exact(lon));
    auto out = run_voronoi_locate(RunContext{data, params});
    if (!out) {
        ADD_FAILURE() << format_error(out.error());
        return {};
    }
    return {out->solution.find("station_id")->as_string(),
            out->solution.find("distance_m")->as_real()};
}

// Referencia 1: la misma proyección equirectangular (latitud de referencia = promedio de
// las estaciones), escrita aparte; en empate gana el ID menor.
Pick projected_brute_force(const std::vector<StationRecord>& stations, double lat, double lon) {
    double latitude_sum = 0.0;
    for (const auto& s : stations)
        latitude_sum += s.latitude;
    const double reference = latitude_sum / static_cast<double>(stations.size());
    const double meters_per_degree = kEarthRadius * kRadians;
    const double x_scale =
        std::abs(reference) == 90.0 ? 0.0 : meters_per_degree * std::cos(reference * kRadians);
    Pick best{"", std::numeric_limits<double>::infinity()};
    for (const auto& s : stations) {
        const double x = std::remainder(s.longitude - lon, 360.0) * x_scale;
        const double y = (s.latitude - lat) * meters_per_degree;
        const double squared = x * x + y * y;
        if (squared < best.distance_m || (squared == best.distance_m && s.id < best.id)) {
            best = {s.id, squared};
        }
    }
    best.distance_m = std::sqrt(best.distance_m);
    return best;
}

// Referencia 2: distancia de gran círculo.
double haversine_m(double lat1, double lon1, double lat2, double lon2) {
    const double p1 = lat1 * kRadians;
    const double p2 = lat2 * kRadians;
    const double h =
        std::pow(std::sin((p2 - p1) / 2), 2) +
        std::cos(p1) * std::cos(p2) * std::pow(std::sin((lon2 - lon1) * kRadians / 2), 2);
    return 2 * kEarthRadius * std::asin(std::sqrt(h));
}

// 300 instancias de 1 a 40 estaciones en ~20 km alrededor de Toluca. Coordenadas en una
// rejilla de 0.001° para provocar empates y estaciones duplicadas; IDs desordenados. El
// punto de emergencia cae a veces exactamente sobre una estación.
TEST(QaSectorizationCrossCheck, VoronoiMatchesProjectedBruteForce) {
    std::mt19937 rng(20261203);
    std::uniform_int_distribution<int> count(1, 40);
    std::uniform_int_distribution<int> cell(0, 200);
    std::uniform_int_distribution<int> id(0, 999);
    std::bernoulli_distribution on_station(0.2);
    for (int instance = 0; instance < 300; ++instance) {
        std::vector<StationRecord> stations;
        const int k = count(rng);
        for (int i = 0; i < k; ++i) {
            stations.push_back({"E" + std::to_string(id(rng)) + "_" + std::to_string(i), "", "",
                                19.2 + 0.001 * cell(rng), -99.75 + 0.001 * cell(rng), 0});
        }
        double lat = 19.2 + 0.001 * cell(rng) + 0.0005 * (cell(rng) % 2);
        double lon = -99.75 + 0.001 * cell(rng);
        if (on_station(rng)) {
            lat = stations.front().latitude;
            lon = stations.front().longitude;
        }
        SCOPED_TRACE("instance=" + std::to_string(instance) + " k=" + std::to_string(k));
        const Pick engine = engine_voronoi(stations, lat, lon);
        const Pick reference = projected_brute_force(stations, lat, lon);
        EXPECT_EQ(engine.id, reference.id);
        EXPECT_DOUBLE_EQ(engine.distance_m, reference.distance_m);
    }
}

// Las 70 estaciones reales del DENUE y 20 000 puntos al azar en el rectángulo de estrés
// de OSM. La proyección puede elegir otra estación que la de gran círculo cerca de una
// frontera; la elegida no debe quedar más de 0.1 % más lejos que la más cercana de verdad.
// Medido el 2026-12-03: 9 de 20 000 desacuerdos, peor caso 0.026 % (3.1 m).
TEST(QaSectorizationCrossCheck, VoronoiOnDenueStationsAgreesWithGreatCircle) {
    auto data = load_dataset({urban::test::source_dir() / "data" / "denue" / "toluca_metepec", {}},
                             {InputKind::Stations});
    ASSERT_TRUE(data) << format_error(data.error());
    const auto& stations = data->stations();
    ASSERT_FALSE(stations.empty());

    std::mt19937 rng(42);
    std::uniform_real_distribution<double> lat_dist(19.0764, 19.4923);
    std::uniform_real_distribution<double> lon_dist(-99.7824, -99.5127);
    int disagreements = 0;
    double worst_excess = 0.0;
    for (int i = 0; i < 20000; ++i) {
        const double lat = lat_dist(rng);
        const double lon = lon_dist(rng);
        const Pick engine = engine_voronoi(stations, lat, lon);
        double chosen = 0.0;
        double nearest = std::numeric_limits<double>::infinity();
        for (const auto& s : stations) {
            const double d = haversine_m(lat, lon, s.latitude, s.longitude);
            nearest = std::min(nearest, d);
            if (s.id == engine.id) chosen = d;
        }
        if (chosen > nearest) {
            ++disagreements;
            worst_excess = std::max(worst_excess, (chosen - nearest) / nearest);
        }
    }
    std::cout << "[ QA     ] voronoi vs gran círculo: " << disagreements
              << " desacuerdos de 20000; peor exceso " << 100.0 * worst_excess << " %\n";
    EXPECT_LT(worst_excess, 1e-3);
}

// Referencia: probar cada raíz y, recursivamente, cada forma de los subárboles (todos los
// ABB posibles, sin tabla). Devuelve la suma de peso × profundidad (la raíz en profundidad 1).
double best_tree_cost(const std::vector<double>& w, std::size_t first, std::size_t last,
                      std::size_t depth) {
    if (first == last) return 0.0;
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t root = first; root < last; ++root) {
        best = std::min(best, w[root] * static_cast<double>(depth) +
                                  best_tree_cost(w, first, root, depth + 1) +
                                  best_tree_cost(w, root + 1, last, depth + 1));
    }
    return best;
}

// ABB balanceado: raíz = mediana (la inferior si el intervalo es par).
double balanced_tree_cost(const std::vector<double>& w, std::size_t first, std::size_t last,
                          std::size_t depth) {
    if (first == last) return 0.0;
    const std::size_t root = first + (last - first) / 2;
    return w[root] * static_cast<double>(depth) + balanced_tree_cost(w, first, root, depth + 1) +
           balanced_tree_cost(w, root + 1, last, depth + 1);
}

// Recorre el árbol del JSON en orden: guarda las claves y suma peso × profundidad.
void walk(const json::Value& node, std::size_t depth, const std::vector<ColonyRecord>& colonies,
          std::vector<std::string>& in_order, double& cost) {
    if (node.is_null()) return;
    walk(*node.find("left"), depth + 1, colonies, in_order, cost);
    const std::string& name = node.find("colony")->as_string();
    in_order.push_back(name);
    for (const auto& c : colonies) {
        if (c.name == name) cost += c.frequency * static_cast<double>(depth);
    }
    walk(*node.find("right"), depth + 1, colonies, in_order, cost);
}

void expect_optimal_bst(std::vector<ColonyRecord> colonies) {
    Dataset data;
    data.set_colonies(colonies);
    auto out = run_optimal_bst(RunContext{data, {}});
    ASSERT_TRUE(out) << format_error(out.error());

    std::sort(colonies.begin(), colonies.end(),
              [](const ColonyRecord& a, const ColonyRecord& b) { return a.name < b.name; });
    std::vector<double> w;
    std::vector<std::string> sorted_names;
    double total = 0.0;
    for (const auto& c : colonies) {
        w.push_back(c.frequency);
        sorted_names.push_back(c.name);
        total += c.frequency;
    }
    const double expected = total > 0 ? best_tree_cost(w, 0, w.size(), 1) / total : 0.0;
    const double balanced = total > 0 ? balanced_tree_cost(w, 0, w.size(), 1) / total : 0.0;
    const double tolerance = 1e-9 * std::max(1.0, expected);
    const json::Value metrics{out->metrics};
    const double optimal = metrics.find("optimal_cost")->as_real();
    EXPECT_NEAR(optimal, expected, tolerance);
    EXPECT_NEAR(metrics.find("balanced_cost")->as_real(), balanced, tolerance);
    EXPECT_LE(optimal, balanced + tolerance);

    // El árbol devuelto es un ABB con todas las claves una vez y cuesta lo que reporta.
    std::vector<std::string> in_order;
    double tree_cost = 0.0;
    walk(*out->solution.find("tree"), 1, colonies, in_order, tree_cost);
    EXPECT_EQ(in_order, sorted_names);
    if (total > 0) {
        EXPECT_NEAR(tree_cost / total, optimal, tolerance);
    }
}

// 300 instancias de 1 a 9 colonias (hasta 4 862 árboles), frecuencias enteras o en
// cuartos, con ceros y repetidas para provocar empates; nombres desordenados.
TEST(QaSectorizationCrossCheck, OptimalBstMatchesTreeEnumeration) {
    std::mt19937 rng(20261203);
    std::uniform_int_distribution<int> count(1, 9);
    std::uniform_int_distribution<int> quarters(0, 80);
    std::uniform_int_distribution<int> letter(0, 25);
    for (int instance = 0; instance < 300; ++instance) {
        std::vector<ColonyRecord> colonies;
        const int n = count(rng);
        for (int i = 0; i < n; ++i) {
            const std::string name =
                std::string(1, static_cast<char>('A' + letter(rng))) + std::to_string(i);
            colonies.push_back({name, quarters(rng) / 4.0, 0});
        }
        SCOPED_TRACE("instance=" + std::to_string(instance) + " n=" + std::to_string(n));
        expect_optimal_bst(colonies);
    }
}

// Con frecuencias iguales, el ABB balanceado ya es óptimo: los dos costos coinciden.
TEST(QaSectorizationCrossCheck, OptimalBstEqualsBalancedWithUniformFrequencies) {
    for (int n = 1; n <= 64; ++n) {
        std::vector<ColonyRecord> colonies;
        for (int i = 0; i < n; ++i)
            colonies.push_back({"C" + std::to_string(1000 + i), 3.0, 0});
        Dataset data;
        data.set_colonies(colonies);
        auto out = run_optimal_bst(RunContext{data, {}});
        ASSERT_TRUE(out) << format_error(out.error());
        const json::Value metrics{out->metrics};
        EXPECT_NEAR(metrics.find("optimal_cost")->as_real(),
                    metrics.find("balanced_cost")->as_real(), 1e-12)
            << "n=" << n;
    }
}

// Bordes: frecuencias en cero (costo 0), una colonia muy frecuente y nombres con UTF-8
// (el orden es por bytes, como std::string).
TEST(QaSectorizationCrossCheck, OptimalBstEdgeCases) {
    expect_optimal_bst({{"B", 0, 0}, {"A", 0, 0}, {"C", 0, 0}});
    expect_optimal_bst({{"A", 1, 0}, {"B", 1, 0}, {"C", 1, 0}, {"D", 1000000, 0}, {"E", 1, 0}});
    expect_optimal_bst(
        {{"ÑUÑOA", 3, 0}, {"NAUCALPAN", 5, 0}, {"ÁLAMOS", 2, 0}, {"ZINACANTEPEC", 1, 0}});
}

}  // namespace
