// Pruebas de max_flow_edmonds_karp (Módulo 3).
// Responsable: Vanessa Hermosillo.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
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
using urban::modules::infrastructure::run_max_flow_edmonds_karp;

Expected<AlgorithmOutput> run(const Dataset& data, NodeId source, NodeId sink) {
    ParamMap params;
    params.set("source", std::to_string(source));
    params.set("sink", std::to_string(sink));
    return run_max_flow_edmonds_karp(RunContext{data, params});
}

// Esquinas con IDs dados y arcos de capacidad (las coordenadas no importan).
Dataset network(const std::vector<NodeId>& ids, std::vector<CapacityRecord> arcs) {
    std::vector<NodeRecord> nodes;
    for (const NodeId id : ids) {
        nodes.push_back({id, 19.0, -99.0, "", 0});
    }
    Dataset data;
    data.set_nodes(std::move(nodes));
    data.set_capacities(std::move(arcs));
    return data;
}

double max_flow_of(const AlgorithmOutput& out) {
    return out.solution.find("max_flow")->as_real();
}

std::int64_t metric(const AlgorithmOutput& out, const std::string& name) {
    return Value(out.metrics).find(name)->as_integer();
}

// Arcos del corte mínimo como (origen, destino, capacidad).
using Arc = std::tuple<NodeId, NodeId, double>;

std::vector<Arc> min_cut_of(const AlgorithmOutput& out) {
    std::vector<Arc> cut;
    for (const Value& a : out.solution.find("min_cut")->as_array()) {
        cut.emplace_back(a.find("origin")->as_integer(), a.find("destination")->as_integer(),
                         a.find("capacity")->as_real());
    }
    return cut;
}

// Flujo total por par (origen, destino), sumando arcos paralelos.
std::map<std::pair<NodeId, NodeId>, double> flows_of(const AlgorithmOutput& out) {
    std::map<std::pair<NodeId, NodeId>, double> flows;
    for (const Value& f : out.solution.find("flows")->as_array()) {
        flows[{f.find("origin")->as_integer(), f.find("destination")->as_integer()}] +=
            f.find("flow")->as_real();
    }
    return flows;
}

// Revisa que el flujo reportado sea válido:
//  - cada arco lleva entre 0 (los de flujo 0 no se listan) y su capacidad,
//  - en cada esquina que no es source ni sink, lo que entra = lo que sale,
//  - lo que sale de source (neto) = lo que llega a sink (neto) = max_flow,
//  - el corte suma max_flow y cada arco del corte va lleno.
void expect_valid_flow(const AlgorithmOutput& out, NodeId source, NodeId sink) {
    const double max_flow = max_flow_of(out);
    std::map<NodeId, double> balance;  // entra - sale
    std::map<std::pair<NodeId, NodeId>, double> flow_by_arc;
    for (const Value& f : out.solution.find("flows")->as_array()) {
        const NodeId a = f.find("origin")->as_integer();
        const NodeId b = f.find("destination")->as_integer();
        const double flow = f.find("flow")->as_real();
        EXPECT_GT(flow, 0.0);
        EXPECT_LE(flow, f.find("capacity")->as_real() + 1e-9) << a << " -> " << b;
        balance[a] -= flow;
        balance[b] += flow;
        flow_by_arc[{a, b}] += flow;
    }
    for (const auto& [id, net] : balance) {
        if (id == source) {
            EXPECT_NEAR(net, -max_flow, 1e-6);
        } else if (id == sink) {
            EXPECT_NEAR(net, max_flow, 1e-6);
        } else {
            EXPECT_NEAR(net, 0.0, 1e-6) << "esquina " << id;
        }
    }
    EXPECT_NEAR(out.solution.find("cut_capacity")->as_real(), max_flow, 1e-6);
    for (const auto& [a, b, capacity] : min_cut_of(out)) {
        EXPECT_GE(flow_by_arc[std::make_pair(a, b)], capacity - 1e-6)
            << "corte " << a << " -> " << b;
    }
}

// --- Casos normales ------------------------------------------------------------

// Cadena 1 -> 2 -> 3 -> 4 con capacidades 5, 2, 7: el cuello es el arco del
// medio, que también es el corte mínimo.
TEST(MaxFlow, BottleneckInTheMiddle) {
    auto out = run(network({1, 2, 3, 4}, {{1, 2, 5.0, 2}, {2, 3, 2.0, 3}, {3, 4, 7.0, 4}}), 1, 4);
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(max_flow_of(*out), 2.0);
    EXPECT_EQ(min_cut_of(*out), (std::vector<Arc>{{2, 3, 2.0}}));
    expect_valid_flow(*out, 1, 4);
}

// Ejemplo de la red residual: el primer BFS toma s->A->B->t (A->B va antes que
// A->D en el CSV). Sin arcos inversos el flujo se quedaría en 1; el segundo
// camino s->C->B->(inverso)A->D->t "deshace" A->B y llega a 2. Al final A->B
// no lleva flujo.
TEST(MaxFlow, ReverseArcsUndoABadFirstPath) {
    // s = 1, A = 2, B = 3, t = 4, C = 5, D = 6; todas las capacidades = 1
    auto out = run(network({1, 2, 3, 4, 5, 6}, {{1, 2, 1.0, 2},
                                                {2, 3, 1.0, 3},
                                                {2, 6, 1.0, 4},
                                                {3, 4, 1.0, 5},
                                                {1, 5, 1.0, 6},
                                                {5, 3, 1.0, 7},
                                                {6, 4, 1.0, 8}}),
                   1, 4);
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(max_flow_of(*out), 2.0);
    EXPECT_EQ(metric(*out, "augmenting_paths"), 2);
    EXPECT_EQ(flows_of(*out).count(std::make_pair(NodeId{2}, NodeId{3})), 0u);  // A->B se deshizo
    expect_valid_flow(*out, 1, 4);
}

// Arcos paralelos (dos filas 1->2) suman su capacidad.
TEST(MaxFlow, ParallelArcsAddUp) {
    auto out = run(network({1, 2}, {{1, 2, 100.0, 2}, {1, 2, 50.0, 3}}), 1, 2);
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(max_flow_of(*out), 150.0);
    EXPECT_EQ(min_cut_of(*out).size(), 2u);
    expect_valid_flow(*out, 1, 2);
}

// Los arcos son dirigidos: con solo 2->1, de 1 a 2 no pasa nada.
TEST(MaxFlow, RespectsArcDirection) {
    auto out = run(network({1, 2}, {{2, 1, 100.0, 2}}), 1, 2);
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(max_flow_of(*out), 0.0);
}

// --- Casos borde ---------------------------------------------------------------

// Sin camino de source a sink no es error: flujo 0, sin arcos con flujo, y el
// corte es vacío (ningún arco sale del lado de source).
TEST(MaxFlow, UnreachableSinkGivesZeroFlow) {
    auto out = run(network({1, 2, 3}, {{1, 2, 10.0, 2}}), 1, 3);
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(max_flow_of(*out), 0.0);
    EXPECT_TRUE(out->solution.find("flows")->as_array().empty());
    EXPECT_TRUE(min_cut_of(*out).empty());
    EXPECT_DOUBLE_EQ(out->solution.find("cut_capacity")->as_real(), 0.0);
    EXPECT_EQ(metric(*out, "augmenting_paths"), 0);
    EXPECT_EQ(metric(*out, "bfs_runs"), 1);
}

// Si el corte sale directo de source, source debe contar en su propio lado.
TEST(MaxFlow, CutRightAtTheSource) {
    auto out = run(network({1, 2, 3}, {{1, 2, 3.0, 2}, {2, 3, 10.0, 3}}), 1, 3);
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(max_flow_of(*out), 3.0);
    EXPECT_EQ(min_cut_of(*out), (std::vector<Arc>{{1, 2, 3.0}}));
}

// Muchos arcos en el corte: el resumen se corta en 20 más "... y N arcos más".
TEST(MaxFlow, LongSummaryIsBounded) {
    std::vector<NodeId> ids = {1, 2};
    std::vector<CapacityRecord> arcs;
    for (NodeId mid = 100; mid < 130; ++mid) {  // 30 caminos 1 -> mid -> 2
        ids.push_back(mid);
        arcs.push_back({1, mid, 1.0, 0});
        arcs.push_back({mid, 2, 5.0, 0});
    }
    auto out = run(network(ids, std::move(arcs)), 1, 2);
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(max_flow_of(*out), 30.0);
    EXPECT_EQ(metric(*out, "cut_arcs"), 30);
    ASSERT_EQ(out->summary.size(), 23u);  // flujo + corte + 20 + "... y N más"
    EXPECT_TRUE(urban::test::contains(out->summary.back(), "y 10 arcos más"))
        << out->summary.back();
}

// --- Errores -------------------------------------------------------------------

TEST(MaxFlow, UnknownSourceOrSinkIsAnError) {
    const Dataset data = network({1, 2}, {{1, 2, 10.0, 2}});

    auto bad_source = run(data, 99, 2);
    ASSERT_FALSE(bad_source);
    EXPECT_EQ(bad_source.error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(urban::test::contains(bad_source.error().message, "'source'"));

    auto bad_sink = run(data, 1, 99);
    ASSERT_FALSE(bad_sink);
    EXPECT_EQ(bad_sink.error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(urban::test::contains(bad_sink.error().message, "'sink'"));
}

TEST(MaxFlow, SourceEqualToSinkIsAnError) {
    auto out = run(network({1, 2}, {{1, 2, 10.0, 2}}), 1, 1);
    ASSERT_FALSE(out);
    EXPECT_EQ(out.error().code, ErrorCode::InvalidArgument);
    EXPECT_TRUE(urban::test::contains(out.error().message, "distinto de 'source'"));
}

// Un arco hacia una esquina que no existe: error del grafo, con su línea.
TEST(MaxFlow, PropagatesGraphErrors) {
    auto out = run(network({1, 2}, {{1, 5, 10.0, 7}}), 1, 2);
    ASSERT_FALSE(out);
    EXPECT_EQ(out.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(out.error().line, 7u);
}

// --- Datos del fixture ---------------------------------------------------------

Expected<Dataset> fixture_network() {
    return load_dataset(
        {urban::test::sample_dir(),
         {{InputKind::Capacities, urban::test::fixtures_dir() / "capacidades.csv"}}},
        {InputKind::Nodes, InputKind::Capacities});
}

// data/sample + data/fixtures/capacidades.csv, de 1 a 9: 2 100 veh/h en 2
// caminos; el único arco que llega a 9 (14 -> 9) es el corte.
TEST(MaxFlow, FixtureFromOneToNine) {
    auto data = fixture_network();
    ASSERT_TRUE(data) << format_error(data.error());
    auto out = run(*data, 1, 9);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_DOUBLE_EQ(max_flow_of(*out), 2100.0);
    EXPECT_EQ(metric(*out, "augmenting_paths"), 2);
    EXPECT_EQ(metric(*out, "bfs_runs"), 3);
    EXPECT_EQ(min_cut_of(*out), (std::vector<Arc>{{14, 9, 2100.0}}));
    expect_valid_flow(*out, 1, 9);
}

// Todas las parejas source/sink del fixture: flujo válido y corte = flujo.
TEST(MaxFlow, FixtureEveryPairHasValidFlowAndCut) {
    auto data = fixture_network();
    ASSERT_TRUE(data) << format_error(data.error());
    for (const NodeRecord& s : data->nodes()) {
        for (const NodeRecord& t : data->nodes()) {
            if (s.id == t.id) {
                continue;
            }
            SCOPED_TRACE("source=" + std::to_string(s.id) + " sink=" + std::to_string(t.id));
            auto out = run(*data, s.id, t.id);
            ASSERT_TRUE(out) << format_error(out.error());
            expect_valid_flow(*out, s.id, t.id);
        }
    }
}

// --- Salida completa -----------------------------------------------------------

TEST(MaxFlow, FillsAlgorithmOutput) {
    auto out = run(network({1, 2, 3}, {{1, 2, 4.0, 2}, {2, 3, 6.0, 3}}), 1, 3);
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_EQ(out->input_size.n, 3u);
    EXPECT_EQ(out->input_size.m, 2u);
    EXPECT_GT(out->estimated_bytes, 0u);
    EXPECT_EQ(metric(*out, "augmenting_paths"), 1);
    EXPECT_EQ(metric(*out, "bfs_runs"), 2);
    EXPECT_EQ(metric(*out, "cut_arcs"), 1);

    ASSERT_EQ(out->summary.size(), 3u);
    EXPECT_TRUE(urban::test::contains(out->summary[0], "Flujo máximo: 4 veh/h de 1 a 3"))
        << out->summary[0];
    EXPECT_TRUE(urban::test::contains(out->summary[1], "Corte mínimo: 1 arcos, 4 veh/h"));
    EXPECT_TRUE(urban::test::contains(out->summary[2], "1 -> 2: 4 veh/h"));
}

// --- Comparación contra una referencia -----------------------------------------

// Referencia por fuerza bruta: prueba los 2^(n-2) cortes posibles (cada esquina
// que no es source ni sink va de un lado o del otro) y regresa la capacidad del
// menor. Por el teorema de flujo máximo / corte mínimo, es el flujo máximo.
double brute_force_min_cut(const std::vector<NodeId>& ids, const std::vector<CapacityRecord>& arcs,
                           NodeId source, NodeId sink) {
    std::vector<NodeId> middle;
    for (const NodeId id : ids) {
        if (id != source && id != sink) {
            middle.push_back(id);
        }
    }
    double best = -1.0;
    for (std::uint32_t mask = 0; mask < (1u << middle.size()); ++mask) {
        std::map<NodeId, bool> on_source_side = {{source, true}, {sink, false}};
        for (std::size_t i = 0; i < middle.size(); ++i) {
            on_source_side[middle[i]] = ((mask >> i) & 1u) != 0;
        }
        double cut = 0.0;
        for (const CapacityRecord& a : arcs) {
            if (on_source_side[a.origin] && !on_source_side[a.destination]) {
                cut += a.capacity;
            }
        }
        if (best < 0.0 || cut < best) {
            best = cut;
        }
    }
    return best;
}

// 200 redes al azar (semilla fija): 2-10 esquinas con IDs no consecutivos,
// arcos dirigidos, paralelos y a veces ninguno (sink inalcanzable),
// capacidades enteras. El flujo máximo coincide con el corte mínimo por fuerza
// bruta, el flujo es válido y el corte reportado suma lo mismo.
TEST(MaxFlow, MatchesBruteForceMinCutOnRandomNetworks) {
    std::mt19937 rng(4242);
    for (int round = 0; round < 200; ++round) {
        SCOPED_TRACE("round=" + std::to_string(round));
        const std::size_t n = std::uniform_int_distribution<std::size_t>(2, 10)(rng);
        std::vector<NodeId> ids;
        for (std::size_t i = 0; i < n; ++i) {
            ids.push_back(static_cast<NodeId>(50 + 7 * i));
        }
        std::uniform_int_distribution<std::size_t> pick(0, n - 1);
        std::uniform_int_distribution<int> capacity(1, 20);
        const std::size_t m = std::uniform_int_distribution<std::size_t>(0, 4 * n)(rng);
        std::vector<CapacityRecord> arcs;
        while (arcs.size() < m) {
            const std::size_t a = pick(rng);
            const std::size_t b = pick(rng);
            if (a != b) {
                arcs.push_back(
                    {ids[a], ids[b], static_cast<double>(capacity(rng)), arcs.size() + 2});
            }
        }
        const NodeId source = ids[0];
        const NodeId sink = ids[n - 1];
        const double expected = brute_force_min_cut(ids, arcs, source, sink);

        auto out = run(network(ids, arcs), source, sink);
        ASSERT_TRUE(out) << format_error(out.error());
        EXPECT_DOUBLE_EQ(max_flow_of(*out), expected);
        expect_valid_flow(*out, source, sink);
    }
}

}  // namespace
