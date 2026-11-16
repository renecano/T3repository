#include "urban/core/loaders.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <stdexcept>
#include <string>

#include "support/test_support.hpp"

namespace {

using namespace urban::core;
using urban::test::contains;
using urban::test::fixtures_dir;
using urban::test::sample_dir;
using urban::test::TempDir;

// --- Datos del profesor (data/sample) ---------------------------------------

TEST(LoadersSample, NodesMatchProfessorData) {
    auto loaded = load_nodes(sample_dir() / "nodos.csv");
    ASSERT_TRUE(loaded) << format_error(loaded.error());
    const auto& nodes = loaded->data;
    ASSERT_EQ(nodes.size(), 15U);
    EXPECT_TRUE(loaded->warnings.empty());
    EXPECT_EQ(nodes.front().id, 1);
    EXPECT_DOUBLE_EQ(nodes.front().latitude, 19.2925);
    EXPECT_DOUBLE_EQ(nodes.front().longitude, -99.6569);
    EXPECT_EQ(nodes.front().name, "Palacio de Gobierno");
    EXPECT_EQ(nodes.front().source_line, 2U);
    EXPECT_EQ(nodes[8].id, 9);
    EXPECT_EQ(nodes[8].name, "Estaci\xC3\xB3n de Bomberos Sur");
    EXPECT_EQ(nodes.back().id, 15);
}

TEST(LoadersSample, StreetsMatchProfessorData) {
    auto loaded = load_streets(sample_dir() / "calles.csv");
    ASSERT_TRUE(loaded) << format_error(loaded.error());
    const auto& streets = loaded->data;
    ASSERT_EQ(streets.size(), 22U);
    // 1->7 y 7->1 son dos calles de un sentido opuestas: no es duplicado.
    EXPECT_TRUE(loaded->warnings.empty());
    EXPECT_EQ(streets.front().origin, 1);
    EXPECT_EQ(streets.front().destination, 2);
    EXPECT_DOUBLE_EQ(streets.front().distance_m, 250.0);
    EXPECT_FALSE(streets.front().one_way);
    const auto one_way = std::count_if(streets.begin(), streets.end(),
                                       [](const StreetRecord& s) { return s.one_way; });
    EXPECT_EQ(one_way, 7);
}

TEST(LoadersSample, DatasetWithReferencesIsClean) {
    DatasetSpec spec{sample_dir(), {}};
    auto dataset = load_dataset(spec, {InputKind::Nodes, InputKind::Streets});
    ASSERT_TRUE(dataset) << format_error(dataset.error());
    EXPECT_EQ(dataset->nodes().size(), 15U);
    EXPECT_EQ(dataset->streets().size(), 22U);
    EXPECT_TRUE(dataset->warnings().empty());
    EXPECT_FALSE(dataset->synthetic());
    ASSERT_EQ(dataset->files().size(), 2U);
    EXPECT_EQ(dataset->files()[0].rows, 15U);
    EXPECT_GE(dataset->load_ms(), 0.0);
}

// --- Fixtures sintéticos -----------------------------------------------------

TEST(LoadersFixtures, AllFixturesLoadAndAreMarkedSynthetic) {
    DatasetSpec spec{fixtures_dir(), {{InputKind::Nodes, sample_dir() / "nodos.csv"}}};
    auto dataset = load_dataset(
        spec, {InputKind::Nodes, InputKind::Capacities, InputKind::Dag, InputKind::Supplies,
               InputKind::TspMatrix, InputKind::Stations, InputKind::Colonies});
    ASSERT_TRUE(dataset) << format_error(dataset.error());
    EXPECT_TRUE(dataset->synthetic());
    for (const LoadedFile& file : dataset->files()) {
        EXPECT_EQ(file.synthetic, file.kind != InputKind::Nodes) << file.path;
    }
    EXPECT_EQ(dataset->capacities().size(), 37U);
    EXPECT_EQ(dataset->dag_edges().size(), 10U);
    EXPECT_EQ(dataset->supplies().size(), 8U);
    EXPECT_EQ(dataset->supplies()[7].name, "Radio sint\xC3\xA9tico, port\xC3\xA1til");
    EXPECT_EQ(dataset->tsp_matrix().size(), 10U);
    EXPECT_DOUBLE_EQ(dataset->tsp_matrix().at(0, 1), 1237.0);
    EXPECT_DOUBLE_EQ(dataset->tsp_matrix().at(1, 0), 1237.0);
    EXPECT_EQ(dataset->stations().size(), 5U);
    EXPECT_EQ(dataset->colonies().size(), 8U);
}

// --- Validaciones de nodos ---------------------------------------------------

TEST(LoadersNodes, DuplicateIdIsAnErrorWithLine) {
    TempDir dir;
    const auto file =
        dir.write("n.csv", "ID,Latitud,Longitud,Nombre\n1,19,-99,A\n2,19,-98,B\n1,18,-99,C\n");
    auto loaded = load_nodes(file);
    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(loaded.error().line, 4U);
    EXPECT_TRUE(contains(loaded.error().message, "repetido 1"));
}

TEST(LoadersNodes, RejectsOutOfRangeCoordinates) {
    TempDir dir;
    auto lat = load_nodes(dir.write("a.csv", "ID,Latitud,Longitud,Nombre\n1,91,-99,A\n"));
    ASSERT_FALSE(lat);
    EXPECT_TRUE(contains(lat.error().message, "Latitud"));
    auto lon = load_nodes(dir.write("b.csv", "ID,Latitud,Longitud,Nombre\n1,19,-181,A\n"));
    ASSERT_FALSE(lon);
    EXPECT_TRUE(contains(lon.error().message, "Longitud"));
}

TEST(LoadersNodes, RejectsNonNumericFields) {
    TempDir dir;
    auto id = load_nodes(dir.write("a.csv", "ID,Latitud,Longitud,Nombre\nx1,19,-99,A\n"));
    ASSERT_FALSE(id);
    EXPECT_EQ(id.error().line, 2U);
    EXPECT_TRUE(contains(id.error().message, "'x1'"));
    auto comma = load_nodes(dir.write("b.csv", "ID,Latitud,Longitud,Nombre\n1,\"19,5\",-99,A\n"));
    ASSERT_FALSE(comma);  // coma decimal no permitida
    auto empty = load_nodes(dir.write("c.csv", "ID,Latitud,Longitud,Nombre\n1,,-99,A\n"));
    ASSERT_FALSE(empty);
}

TEST(LoadersNodes, MissingColumnsListsHeader) {
    TempDir dir;
    auto loaded = load_nodes(dir.write("n.csv", "ID,Lat,Longitud\n1,19,-99\n"));
    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().code, ErrorCode::ValidationError);
    EXPECT_TRUE(contains(loaded.error().message, "Latitud"));
    EXPECT_TRUE(contains(loaded.error().message, "Nombre"));
    EXPECT_TRUE(contains(loaded.error().message, "ID,Lat,Longitud"));
}

TEST(LoadersNodes, HeaderOnlyIsAnError) {
    TempDir dir;
    auto loaded = load_nodes(dir.write("n.csv", "ID,Latitud,Longitud,Nombre\r\n"));
    ASSERT_FALSE(loaded);
    EXPECT_TRUE(contains(loaded.error().message, "no tiene filas"));
}

TEST(LoadersNodes, RejectsInvalidUtf8Names) {
    TempDir dir;
    auto loaded =
        load_nodes(dir.write("n.csv", "ID,Latitud,Longitud,Nombre\n1,19,-99,Estaci\xF3n\n"));
    ASSERT_FALSE(loaded);
    EXPECT_TRUE(contains(loaded.error().message, "UTF-8"));
}

TEST(LoadersNodes, AcceptsReorderedExtraColumnsEmptyNameBomAndCrLf) {
    TempDir dir;
    const auto file = dir.write("n.csv",
                                "\xEF\xBB\xBFNombre,Extra,Longitud,ID,Latitud\r\n"
                                ",x,-99.5,9007199254740993,19.5\r\n"
                                "\"Centro, Toluca\",y,-99.6,2,19.3\r\n");
    auto loaded = load_nodes(file);
    ASSERT_TRUE(loaded) << format_error(loaded.error());
    ASSERT_EQ(loaded->data.size(), 2U);
    EXPECT_EQ(loaded->data[0].id, 9007199254740993LL);  // ID tipo OSM (> 2^53)
    EXPECT_EQ(loaded->data[0].name, "");
    EXPECT_EQ(loaded->data[1].name, "Centro, Toluca");
    EXPECT_DOUBLE_EQ(loaded->data[1].longitude, -99.6);
}

TEST(LoadersNodes, DuplicateCoordinatesAreWarnings) {
    TempDir dir;
    auto loaded =
        load_nodes(dir.write("n.csv", "ID,Latitud,Longitud,Nombre\n1,19,-99,A\n2,19,-99,B\n"));
    ASSERT_TRUE(loaded);
    ASSERT_EQ(loaded->warnings.size(), 1U);
    EXPECT_TRUE(contains(loaded->warnings[0], "coordenada"));
}

// --- Validaciones de calles --------------------------------------------------

constexpr const char* kStreetHeader = "Origen_ID,Destino_ID,Distancia_Metros,Es_Un_Sentido\n";

TEST(LoadersStreets, RejectsZeroNegativeAndInvalidDistances) {
    TempDir dir;
    for (const char* bad : {"0", "-5", "abc", "nan", ""}) {
        auto loaded = load_streets(
            dir.write("s.csv", std::string(kStreetHeader) + "1,2," + bad + ",False\n"));
        ASSERT_FALSE(loaded) << bad;
        EXPECT_EQ(loaded.error().code, ErrorCode::ValidationError);
        EXPECT_EQ(loaded.error().line, 2U);
    }
}

TEST(LoadersStreets, OneWayAcceptsBooleanVariants) {
    TempDir dir;
    auto loaded = load_streets(dir.write(
        "s.csv", std::string(kStreetHeader) + "1,2,10,true\n2,3,10,FALSE\n3,4,10,1\n4,5,10,0\n"));
    ASSERT_TRUE(loaded) << format_error(loaded.error());
    EXPECT_TRUE(loaded->data[0].one_way);
    EXPECT_FALSE(loaded->data[1].one_way);
    EXPECT_TRUE(loaded->data[2].one_way);
    EXPECT_FALSE(loaded->data[3].one_way);

    auto bad = load_streets(dir.write("b.csv", std::string(kStreetHeader) + "1,2,10,Si\n"));
    ASSERT_FALSE(bad);
    EXPECT_TRUE(contains(bad.error().message, "Es_Un_Sentido"));
}

TEST(LoadersStreets, SelfLoopIsAnError) {
    TempDir dir;
    auto loaded = load_streets(dir.write("s.csv", std::string(kStreetHeader) + "3,3,10,False\n"));
    ASSERT_FALSE(loaded);
    EXPECT_TRUE(contains(loaded.error().message, "lazo"));
}

TEST(LoadersStreets, ParallelArcsAreWarnings) {
    TempDir dir;
    // 1<->2 doble sentido dos veces (en orden inverso) + 3->4 repetido.
    auto loaded = load_streets(dir.write(
        "s.csv", std::string(kStreetHeader) + "1,2,10,False\n2,1,12,False\n"
                                              "3,4,5,True\n3,4,5,True\n5,6,7,True\n6,5,8,True\n"));
    ASSERT_TRUE(loaded);
    // 1->2 y 2->1 se repiten (2 avisos) + 3->4 (1 aviso); 5->6/6->5 son opuestos válidos.
    EXPECT_EQ(loaded->warnings.size(), 3U);
}

TEST(LoadersStreets, WarningsAreCapped) {
    TempDir dir;
    std::string text = kStreetHeader;
    for (int i = 0; i < 40; ++i) {
        text += "1,2,10,True\n";
    }
    auto loaded = load_streets(dir.write("s.csv", text));
    ASSERT_TRUE(loaded);
    ASSERT_EQ(loaded->warnings.size(), kMaxDetailedWarnings + 1);
    EXPECT_TRUE(contains(loaded->warnings.back(), "19 advertencias"));
}

// --- Referencias cruzadas ----------------------------------------------------

TEST(LoadersReferences, MissingNodeIsAnErrorAndIsolatedNodeAWarning) {
    TempDir dir;
    dir.write("data/nodos.csv", "ID,Latitud,Longitud,Nombre\n1,19,-99,A\n2,19,-98,B\n3,18,-99,C\n");
    dir.write("data/calles.csv", std::string(kStreetHeader) + "1,2,10,False\n");
    auto ok = load_dataset({dir.path() / "data", {}}, {InputKind::Nodes, InputKind::Streets});
    ASSERT_TRUE(ok) << format_error(ok.error());
    ASSERT_EQ(ok->warnings().size(), 1U);
    EXPECT_TRUE(contains(ok->warnings()[0], "aislados"));
    EXPECT_TRUE(contains(ok->warnings()[0], "3"));

    dir.write("data/calles.csv",
              std::string(kStreetHeader) + "1,2,10,False\n1,99,10,False\n4,1,5,True\n");
    auto bad = load_dataset({dir.path() / "data", {}}, {InputKind::Nodes, InputKind::Streets});
    ASSERT_FALSE(bad);
    EXPECT_EQ(bad.error().code, ErrorCode::ValidationError);
    EXPECT_EQ(bad.error().line, 3U);
    EXPECT_TRUE(contains(bad.error().message, "99"));
    EXPECT_TRUE(contains(bad.error().message, "2 referencias"));
}

TEST(LoadersReferences, CapacitiesMustReferenceExistingNodes) {
    TempDir dir;
    dir.write("d/nodos.csv", "ID,Latitud,Longitud,Nombre\n1,19,-99,A\n2,19,-98,B\n");
    dir.write("d/capacidades.csv", "Origen_ID,Destino_ID,Capacidad\n1,2,100\n2,7,50\n");
    auto bad = load_dataset({dir.path() / "d", {}}, {InputKind::Nodes, InputKind::Capacities});
    ASSERT_FALSE(bad);
    EXPECT_TRUE(contains(bad.error().message, "7"));
}

// --- Otros esquemas ----------------------------------------------------------

TEST(LoadersOther, CapacityMustBePositive) {
    TempDir dir;
    auto loaded = load_capacities(dir.write("c.csv", "Origen_ID,Destino_ID,Capacidad\n1,2,0\n"));
    ASSERT_FALSE(loaded);
    EXPECT_TRUE(contains(loaded.error().message, "Capacidad"));
}

TEST(LoadersOther, DagAllowsNegativeWeightsButNotSelfLoops) {
    TempDir dir;
    auto ok = load_dag(dir.write("d.csv", "Origen_ID,Destino_ID,Peso\n1,2,-3.5\n2,3,0\n"));
    ASSERT_TRUE(ok) << format_error(ok.error());
    EXPECT_DOUBLE_EQ(ok->data[0].weight, -3.5);
    auto loop = load_dag(dir.write("e.csv", "Origen_ID,Destino_ID,Peso\n2,2,1\n"));
    ASSERT_FALSE(loop);
}

TEST(LoadersOther, SuppliesValidateWeightValueAndIds) {
    TempDir dir;
    const std::string header = "ID,Nombre,Peso_Kg,Valor\n";
    EXPECT_FALSE(load_supplies(dir.write("a.csv", header + "S1,A,2.5,10\n")));  // peso no entero
    EXPECT_FALSE(load_supplies(dir.write("b.csv", header + "S1,A,0,10\n")));    // peso 0
    EXPECT_FALSE(load_supplies(dir.write("c.csv", header + "S1,A,3,-1\n")));    // valor negativo
    EXPECT_FALSE(load_supplies(dir.write("d.csv", header + ",A,3,1\n")));       // ID vacío
    auto dup = load_supplies(dir.write("e.csv", header + "S1,A,3,1\nS1,B,4,2\n"));
    ASSERT_FALSE(dup);
    EXPECT_EQ(dup.error().line, 3U);
    auto ok = load_supplies(dir.write("f.csv", header + "S1,A,3,1.5\n"));
    ASSERT_TRUE(ok);
    EXPECT_EQ(ok->data[0].weight_kg, 3);
}

TEST(LoadersOther, TspMatrixValidatesShapeDiagonalAndLabels) {
    TempDir dir;
    auto ok = load_tsp_matrix(dir.write("ok.csv", "ID,A,B,C\nA,0,1,2\nB,1,0,3\nC,2,3,0\n"));
    ASSERT_TRUE(ok) << format_error(ok.error());
    EXPECT_EQ(ok->data.size(), 3U);
    EXPECT_EQ(ok->data.labels[2], "C");
    EXPECT_DOUBLE_EQ(ok->data.at(1, 2), 3.0);
    EXPECT_TRUE(ok->warnings.empty());

    auto asym = load_tsp_matrix(dir.write("as.csv", "ID,A,B\nA,0,1\nB,2,0\n"));
    ASSERT_TRUE(asym);
    ASSERT_EQ(asym->warnings.size(), 1U);
    EXPECT_TRUE(contains(asym->warnings[0], "asimétrica"));

    EXPECT_FALSE(load_tsp_matrix(dir.write("d.csv", "ID,A,B\nA,1,1\nB,1,0\n")));   // diagonal
    EXPECT_FALSE(load_tsp_matrix(dir.write("n.csv", "ID,A,B\nA,0,-1\nB,1,0\n")));  // negativa
    EXPECT_FALSE(load_tsp_matrix(dir.write("l.csv", "ID,A,B\nB,0,1\nA,1,0\n")));   // orden
    EXPECT_FALSE(
        load_tsp_matrix(dir.write("f.csv", "ID,A,B,C\nA,0,1,2\nB,1,0,3\n")));  // faltan filas
    EXPECT_FALSE(
        load_tsp_matrix(dir.write("m.csv", "ID,A,B\nA,0,1\nB,1,0\nC,1,1\n")));  // sobran filas
    EXPECT_FALSE(load_tsp_matrix(dir.write("s.csv", "ID,A\nA,0\n")));           // n < 2
}

TEST(LoadersOther, StationsValidateCoordinatesAndWarnOnSharedPoints) {
    TempDir dir;
    const std::string header = "ID,Nombre,Tipo,Latitud,Longitud\n";
    auto shared =
        load_stations(dir.write("a.csv", header + "E1,A,,19.3,-99.6\nE2,B,hospital,19.3,-99.6\n"));
    ASSERT_TRUE(shared);
    EXPECT_EQ(shared->data[0].category, "");
    EXPECT_EQ(shared->warnings.size(), 1U);
    EXPECT_FALSE(load_stations(dir.write("b.csv", header + "E1,A,x,99,-99.6\n")));
    EXPECT_FALSE(load_stations(dir.write("c.csv", header + "E1,A,x,19,-99\nE1,B,y,18,-98\n")));
}

TEST(LoadersOther, ColoniesValidateNamesAndFrequencies) {
    TempDir dir;
    const std::string header = "Colonia,Frecuencia\n";
    EXPECT_FALSE(load_colonies(dir.write("a.csv", header + "Centro,-1\n")));
    EXPECT_FALSE(load_colonies(dir.write("b.csv", header + "Centro,3\nCentro,4\n")));
    EXPECT_FALSE(load_colonies(dir.write("c.csv", header + ",3\n")));
    auto zeros = load_colonies(dir.write("d.csv", header + "A,0\nB,0\n"));
    ASSERT_TRUE(zeros);
    EXPECT_EQ(zeros->warnings.size(), 1U);
}

// --- Dataset -----------------------------------------------------------------

TEST(LoadersDataset, MissingFileExplainsHowToFixIt) {
    auto dataset = load_dataset({sample_dir(), {}}, {InputKind::Supplies});
    ASSERT_FALSE(dataset);
    EXPECT_EQ(dataset.error().code, ErrorCode::FileNotFound);
    EXPECT_TRUE(contains(dataset.error().message, "suministros.csv"));
    EXPECT_TRUE(contains(dataset.error().message, "--file supplies="));
}

TEST(LoadersDataset, MissingDirectoryIsMentioned) {
    auto dataset = load_dataset({"no/existe/este/directorio", {}}, {InputKind::Nodes});
    ASSERT_FALSE(dataset);
    EXPECT_TRUE(contains(dataset.error().message, "no existe"));
    EXPECT_TRUE(contains(dataset.error().message, "raíz del repositorio"));
}

TEST(LoadersDataset, OverridesTakePrecedence) {
    DatasetSpec spec{"no/existe", {{InputKind::Colonies, fixtures_dir() / "colonias.csv"}}};
    EXPECT_EQ(resolve_input(spec, InputKind::Colonies), fixtures_dir() / "colonias.csv");
    EXPECT_EQ(resolve_input(spec, InputKind::Nodes),
              std::filesystem::path("no/existe") / "nodos.csv");
    auto dataset = load_dataset(spec, {InputKind::Colonies, InputKind::Colonies});
    ASSERT_TRUE(dataset);
    EXPECT_EQ(dataset->files().size(), 1U);  // tipos repetidos se cargan una vez
    EXPECT_TRUE(dataset->synthetic());
}

TEST(LoadersDataset, UndeclaredInputAccessThrowsLogicError) {
    auto dataset = load_dataset({fixtures_dir(), {}}, {InputKind::Colonies});
    ASSERT_TRUE(dataset);
    EXPECT_TRUE(dataset->has(InputKind::Colonies));
    EXPECT_FALSE(dataset->has(InputKind::Nodes));
    EXPECT_THROW((void)dataset->nodes(), std::logic_error);
    EXPECT_THROW((void)dataset->tsp_matrix(), std::logic_error);
}

TEST(LoadersDataset, InMemoryDatasetForUnitTests) {
    Dataset dataset;
    dataset.set_nodes({NodeRecord{1, 19.0, -99.0, "A", 0}});
    EXPECT_TRUE(dataset.has(InputKind::Nodes));
    EXPECT_EQ(dataset.nodes().size(), 1U);
    EXPECT_FALSE(dataset.synthetic());
}

TEST(LoadersDataset, SyntheticMarkerDetection) {
    EXPECT_TRUE(is_synthetic_location(fixtures_dir() / "colonias.csv"));
    EXPECT_FALSE(is_synthetic_location(sample_dir() / "nodos.csv"));
}

}  // namespace
