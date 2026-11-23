// Pruebas de la estructura de grafo compartida (Core 1).
// Responsable: Vanessa Hermosillo.

#include "urban/modules/graph.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <set>
#include <vector>

#include "support/test_support.hpp"
#include "urban/core/loaders.hpp"

namespace {

using namespace urban::core;
using urban::modules::graph::Graph;

// Tres esquinas con IDs 1, 2 y 3 (las coordenadas no importan para el grafo).
std::vector<NodeRecord> three_nodes() {
    return {{1, 19.0, -99.0, "A", 0}, {2, 19.0, -99.1, "B", 0}, {3, 19.1, -99.0, "C", 0}};
}

// Calle 1-2 de doble sentido: dos flechas (1->2 y 2->1), pero una sola calle.
TEST(Graph, TwoWayStreetMakesTwoArrows) {
    auto g = Graph::build(three_nodes(), {{1, 2, 250.0, false, 2}});
    ASSERT_TRUE(g) << format_error(g.error());

    EXPECT_EQ(g->node_count(), 3u);
    EXPECT_EQ(g->edge_count(), 1u);
    EXPECT_EQ(g->neighbors(g->index_of(1)).size(), 1u);  // 1 -> 2
    EXPECT_EQ(g->neighbors(g->index_of(2)).size(), 1u);  // 2 -> 1
}

// Calle 1-3 de un solo sentido: solo la flecha 1->3.
TEST(Graph, OneWayStreetMakesOneArrow) {
    auto g = Graph::build(three_nodes(), {{1, 3, 600.0, true, 2}});
    ASSERT_TRUE(g) << format_error(g.error());

    const auto& from_1 = g->neighbors(g->index_of(1));
    ASSERT_EQ(from_1.size(), 1u);
    EXPECT_EQ(g->id_of(from_1[0].to), 3);  // la flecha llega a la esquina con ID 3
    EXPECT_DOUBLE_EQ(from_1[0].weight, 600.0);
    EXPECT_TRUE(g->neighbors(g->index_of(3)).empty());  // de 3 no se puede volver a 1
}

// Los IDs se traducen a posiciones 0..V-1 y de regreso, incluso los grandes de OSM.
TEST(Graph, TranslatesIdsBothWays) {
    const NodeId osm_id = 3045829123;  // mayor que 2^31, como en OpenStreetMap
    const std::vector<StreetRecord> no_streets;
    auto g = Graph::build({{osm_id, 19.0, -99.0, "", 0}, {7, 19.0, -99.1, "", 0}}, no_streets);
    ASSERT_TRUE(g) << format_error(g.error());

    EXPECT_TRUE(g->has_id(osm_id));
    EXPECT_TRUE(g->has_id(7));
    EXPECT_FALSE(g->has_id(8));
    EXPECT_LT(g->index_of(osm_id), 2u);
    EXPECT_EQ(g->id_of(g->index_of(osm_id)), osm_id);
    EXPECT_EQ(g->id_of(g->index_of(7)), 7);
}

// Una calle con una esquina inexistente regresa error con la línea del CSV.
TEST(Graph, StreetToMissingNodeIsAnError) {
    auto g = Graph::build(three_nodes(), {{1, 2, 250.0, false, 2}, {2, 99, 100.0, false, 3}});
    ASSERT_FALSE(g);
    EXPECT_EQ(g.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(g.error().line, 3u);
}

// Lo mismo si la que falta es la esquina de origen.
TEST(Graph, StreetFromMissingNodeIsAnError) {
    auto g = Graph::build(three_nodes(), {{99, 1, 100.0, true, 2}});
    ASSERT_FALSE(g);
    EXPECT_EQ(g.error().code, ErrorCode::ValidationError);
}

// Más calles -> más memoria estimada.
TEST(Graph, EstimatedBytesGrowsWithStreets) {
    auto small = Graph::build(three_nodes(), {{1, 2, 250.0, false, 0}});
    auto large = Graph::build(
        three_nodes(), {{1, 2, 250.0, false, 0}, {2, 3, 80.0, false, 0}, {1, 3, 600.0, true, 0}});
    ASSERT_TRUE(small);
    ASSERT_TRUE(large);
    EXPECT_GT(small->estimated_bytes(), 0u);
    EXPECT_GT(large->estimated_bytes(), small->estimated_bytes());
}

// Con los datos del profesor, leídos igual que el CLI. Los conteos esperados se
// calculan de los mismos archivos (sin datos escritos a mano).
TEST(Graph, BuildsFromProfessorSample) {
    auto data =
        load_dataset({urban::test::sample_dir(), {}}, {InputKind::Nodes, InputKind::Streets});
    ASSERT_TRUE(data) << format_error(data.error());
    auto g = Graph::build(data->nodes(), data->streets());
    ASSERT_TRUE(g) << format_error(g.error());

    EXPECT_EQ(g->node_count(), data->nodes().size());
    EXPECT_EQ(g->edge_count(), data->streets().size());

    // Total de flechas = 1 por calle de un sentido + 2 por calle de doble sentido.
    std::size_t expected_arrows = 0;
    for (const StreetRecord& street : data->streets()) {
        expected_arrows += street.one_way ? 1 : 2;
    }
    std::size_t arrows = 0;
    for (std::size_t i = 0; i < g->node_count(); ++i) {
        arrows += g->neighbors(i).size();
    }
    EXPECT_EQ(arrows, expected_arrows);
}

// Suma las flechas de todas las listas de adyacencia.
std::size_t count_arrows(const Graph& g) {
    std::size_t arrows = 0;
    for (std::size_t i = 0; i < g.node_count(); ++i) {
        arrows += g.neighbors(i).size();
    }
    return arrows;
}

// --- Casos borde y errores (calles) -------------------------------------------

// Sin nodos ni calles: grafo vacío, sin error.
TEST(Graph, EmptyInputMakesEmptyGraph) {
    const std::vector<NodeRecord> no_nodes;
    const std::vector<StreetRecord> no_streets;
    auto g = Graph::build(no_nodes, no_streets);
    ASSERT_TRUE(g) << format_error(g.error());
    EXPECT_EQ(g->node_count(), 0u);
    EXPECT_EQ(g->edge_count(), 0u);
}

// Un ID repetido en nodos.csv es error, con la línea del segundo.
TEST(Graph, DuplicateNodeIdIsAnError) {
    const std::vector<StreetRecord> no_streets;
    auto g = Graph::build({{1, 19.0, -99.0, "A", 2}, {1, 19.1, -99.1, "B", 3}}, no_streets);
    ASSERT_FALSE(g);
    EXPECT_EQ(g.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(g.error().line, 3u);
    EXPECT_TRUE(urban::test::contains(g.error().message, "'ID'"));
}

// Una calle de una esquina a sí misma (autolazo) es error.
TEST(Graph, StreetToItselfIsAnError) {
    auto g = Graph::build(three_nodes(), {{2, 2, 100.0, false, 5}});
    ASSERT_FALSE(g);
    EXPECT_EQ(g.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(g.error().line, 5u);
}

// El mensaje dice qué columna está mal.
TEST(Graph, MissingNodeMessageNamesTheColumn) {
    auto bad_origin = Graph::build(three_nodes(), {{99, 1, 100.0, true, 2}});
    auto bad_destination = Graph::build(three_nodes(), {{1, 99, 100.0, true, 2}});
    ASSERT_FALSE(bad_origin);
    ASSERT_FALSE(bad_destination);
    EXPECT_TRUE(urban::test::contains(bad_origin.error().message, "Origen_ID"));
    EXPECT_TRUE(urban::test::contains(bad_destination.error().message, "Destino_ID"));
}

// --- Contenido de las flechas y de edges() -------------------------------------

// La flecha de regreso de una calle de doble sentido llega al origen con el mismo peso.
TEST(Graph, ReturnArrowPointsBackWithSameWeight) {
    auto g = Graph::build(three_nodes(), {{1, 2, 250.0, false, 2}});
    ASSERT_TRUE(g) << format_error(g.error());

    const auto& from_2 = g->neighbors(g->index_of(2));
    ASSERT_EQ(from_2.size(), 1u);
    EXPECT_EQ(g->id_of(from_2[0].to), 1);
    EXPECT_DOUBLE_EQ(from_2[0].weight, 250.0);
}

// edges() guarda cada calle una vez, con origen, destino y peso del CSV.
TEST(Graph, EdgesKeepEachStreetOnce) {
    auto g = Graph::build(three_nodes(), {{1, 2, 250.0, false, 2}, {3, 1, 600.0, true, 3}});
    ASSERT_TRUE(g) << format_error(g.error());

    const auto& edges = g->edges();
    ASSERT_EQ(edges.size(), 2u);
    EXPECT_EQ(g->id_of(edges[0].from), 1);
    EXPECT_EQ(g->id_of(edges[0].to), 2);
    EXPECT_DOUBLE_EQ(edges[0].weight, 250.0);
    EXPECT_EQ(g->id_of(edges[1].from), 3);
    EXPECT_EQ(g->id_of(edges[1].to), 1);
    EXPECT_DOUBLE_EQ(edges[1].weight, 600.0);
}

// Caso de los datos del profesor: 1->7 (900 m) y 7->1 (950 m) son dos calles de
// un solo sentido distintas; cada una conserva su propio peso.
TEST(Graph, OppositeOneWayStreetsKeepTheirOwnWeights) {
    const std::vector<NodeRecord> nodes = {{1, 19.0, -99.0, "", 0}, {7, 19.1, -99.1, "", 0}};
    auto g = Graph::build(nodes, {{1, 7, 900.0, true, 9}, {7, 1, 950.0, true, 23}});
    ASSERT_TRUE(g) << format_error(g.error());

    EXPECT_EQ(g->edge_count(), 2u);
    EXPECT_EQ(count_arrows(*g), 2u);
    const auto& from_1 = g->neighbors(g->index_of(1));
    const auto& from_7 = g->neighbors(g->index_of(7));
    ASSERT_EQ(from_1.size(), 1u);
    ASSERT_EQ(from_7.size(), 1u);
    EXPECT_DOUBLE_EQ(from_1[0].weight, 900.0);
    EXPECT_DOUBLE_EQ(from_7[0].weight, 950.0);
}

// --- Constructor de capacidades (Edmonds-Karp) ---------------------------------

// Cada arco de capacidad es dirigido: una sola flecha, peso = capacidad.
TEST(Graph, CapacityArcsAreDirected) {
    const std::vector<CapacityRecord> capacities = {{1, 2, 1800.0, 2}, {2, 1, 1200.0, 3}};
    auto g = Graph::build(three_nodes(), capacities);
    ASSERT_TRUE(g) << format_error(g.error());

    EXPECT_EQ(g->edge_count(), 2u);
    EXPECT_EQ(count_arrows(*g), 2u);
    const auto& from_1 = g->neighbors(g->index_of(1));
    ASSERT_EQ(from_1.size(), 1u);
    EXPECT_EQ(g->id_of(from_1[0].to), 2);
    EXPECT_DOUBLE_EQ(from_1[0].weight, 1800.0);
    EXPECT_TRUE(g->neighbors(g->index_of(3)).empty());
}

// Un arco hacia una esquina inexistente es error, con la línea.
TEST(Graph, CapacityToMissingNodeIsAnError) {
    const std::vector<CapacityRecord> capacities = {{1, 99, 1800.0, 4}};
    auto g = Graph::build(three_nodes(), capacities);
    ASSERT_FALSE(g);
    EXPECT_EQ(g.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(g.error().line, 4u);
}

// Con el fixture capacidades.csv sobre los nodos del profesor.
TEST(Graph, BuildsCapacitiesFromFixture) {
    auto nodes = load_nodes(urban::test::sample_dir() / "nodos.csv");
    auto capacities = load_capacities(urban::test::fixtures_dir() / "capacidades.csv");
    ASSERT_TRUE(nodes) << format_error(nodes.error());
    ASSERT_TRUE(capacities) << format_error(capacities.error());

    auto g = Graph::build(nodes->data, capacities->data);
    ASSERT_TRUE(g) << format_error(g.error());
    EXPECT_EQ(g->node_count(), nodes->data.size());
    EXPECT_EQ(g->edge_count(), capacities->data.size());
    EXPECT_EQ(count_arrows(*g), capacities->data.size());  // una flecha por arco
}

// --- Constructor de DAG --------------------------------------------------------

// Sin nodos.csv: las esquinas se numeran en el orden en que aparecen.
// Los arcos son dirigidos y el peso puede ser negativo.
TEST(Graph, DagCreatesNodesInOrderOfAppearance) {
    const std::vector<DagEdgeRecord> dag = {{10, 20, 5.0, 2}, {10, 30, 3.0, 3}, {30, 20, -2.0, 4}};
    auto g = Graph::build(dag);
    ASSERT_TRUE(g) << format_error(g.error());

    EXPECT_EQ(g->node_count(), 3u);
    EXPECT_EQ(g->edge_count(), 3u);
    EXPECT_EQ(g->id_of(0), 10);
    EXPECT_EQ(g->id_of(1), 20);
    EXPECT_EQ(g->id_of(2), 30);
    EXPECT_TRUE(g->neighbors(g->index_of(20)).empty());  // 20 no tiene arcos de salida

    const auto& from_30 = g->neighbors(g->index_of(30));
    ASSERT_EQ(from_30.size(), 1u);
    EXPECT_DOUBLE_EQ(from_30[0].weight, -2.0);
}

// Un autolazo en dag.csv es error (add_edge lo detecta y el constructor lo regresa).
TEST(Graph, DagSelfLoopIsAnError) {
    const std::vector<DagEdgeRecord> dag = {{1, 2, 5.0, 2}, {5, 5, 3.0, 3}};
    auto g = Graph::build(dag);
    ASSERT_FALSE(g);
    EXPECT_EQ(g.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(g.error().line, 3u);
}

// Con el fixture dag.csv: V = IDs distintos que aparecen, E = filas.
TEST(Graph, BuildsDagFromFixture) {
    auto dag = load_dag(urban::test::fixtures_dir() / "dag.csv");
    ASSERT_TRUE(dag) << format_error(dag.error());

    auto g = Graph::build(dag->data);
    ASSERT_TRUE(g) << format_error(g.error());

    std::set<NodeId> distinct_ids;
    for (const DagEdgeRecord& edge : dag->data) {
        distinct_ids.insert(edge.origin);
        distinct_ids.insert(edge.destination);
    }
    EXPECT_EQ(g->node_count(), distinct_ids.size());
    EXPECT_EQ(g->edge_count(), dag->data.size());
    EXPECT_EQ(count_arrows(*g), dag->data.size());
}

// --- Escala ----------------------------------------------------------------------

// Cadena de 100 000 esquinas unidas por calles de doble sentido:
// V = n, E = n - 1, flechas = 2(n - 1).
TEST(Graph, BuildsLargeChain) {
    const std::size_t n = 100000;
    std::vector<NodeRecord> nodes;
    std::vector<StreetRecord> streets;
    nodes.reserve(n);
    streets.reserve(n - 1);
    for (std::size_t i = 0; i < n; ++i) {
        const auto id = static_cast<NodeId>(i + 1);
        nodes.push_back({id, 19.0, -99.0, "", 0});
        if (i > 0) {
            streets.push_back({id - 1, id, 100.0, false, 0});
        }
    }

    auto g = Graph::build(nodes, streets);
    ASSERT_TRUE(g) << format_error(g.error());
    EXPECT_EQ(g->node_count(), n);
    EXPECT_EQ(g->edge_count(), n - 1);
    EXPECT_EQ(count_arrows(*g), 2 * (n - 1));
}

}  // namespace
