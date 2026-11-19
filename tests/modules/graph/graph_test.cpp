// Pruebas de la estructura de grafo compartida (Core 1).
// Responsable: Vanessa Hermosillo.

#include "urban/modules/graph.hpp"

#include <gtest/gtest.h>

#include <vector>

#include "support/test_support.hpp"
#include "urban/core/loaders.hpp"

namespace {

using namespace urban::core;
using urban::graph::Graph;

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
    auto g = Graph::build({{osm_id, 19.0, -99.0, "", 0}, {7, 19.0, -99.1, "", 0}}, {});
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

}  // namespace
