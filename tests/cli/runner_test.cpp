#include "cli/runner.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "support/test_support.hpp"
#include "urban/core/csv.hpp"
#include "urban/core/platform.hpp"
#include "urban/modules/all.hpp"

namespace {

using namespace urban::cli;
using namespace urban::core;
using urban::test::contains;
using urban::test::fixtures_dir;
using urban::test::sample_dir;
using urban::test::TempDir;

// --- Dobles de prueba (no son algoritmos del reto) ---------------------------

int g_fake_calls = 0;

Expected<AlgorithmOutput> fake_success(const RunContext& ctx) {
    ++g_fake_calls;
    AlgorithmOutput output;
    output.input_size = {ctx.data.colonies().size(), 0};
    output.estimated_bytes = 128;
    output.metrics = {json::Member{"calls", g_fake_calls}};
    output.solution = json::object(
        {{"first", ctx.data.colonies().front().name}, {"scale", ctx.params.real("scale")}});
    output.summary = {"línea de resumen"};
    return output;
}

Expected<AlgorithmOutput> fake_throws(const RunContext&) {
    throw std::runtime_error("explota a propósito");
}

Expected<AlgorithmOutput> fake_out_of_memory(const RunContext&) {
    throw std::bad_alloc();
}

Expected<AlgorithmOutput> fake_algorithm_error(const RunContext&) {
    return make_error(ErrorCode::AlgorithmError, "el grafo tiene un ciclo");
}

Expected<AlgorithmOutput> fake_undeclared_input(const RunContext& ctx) {
    (void)ctx.data.nodes();  // no declaró InputKind::Nodes
    return AlgorithmOutput{};
}

Registry fake_registry() {
    Registry registry;
    ModuleInfo module;
    module.key = "fake";
    module.number = 9;
    module.title = "Módulo de prueba";
    EXPECT_TRUE(registry.add_module(module));

    const auto add = [&registry](const std::string& name, RunFunction run) {
        AlgorithmInfo info;
        info.name = name;
        info.module = "fake";
        info.description = "doble de prueba";
        info.time_complexity = "O(n)";
        info.space_complexity = "O(1)";
        info.inputs = {InputKind::Colonies};
        ParamSpec scale;
        scale.name = "scale";
        scale.type = ParamType::Real;
        scale.required = false;
        scale.default_value = "1.5";
        scale.description = "factor";
        info.params = {scale};
        info.run = std::move(run);
        EXPECT_TRUE(registry.add(std::move(info)));
    };
    add("fake_success", &fake_success);
    add("fake_throws", &fake_throws);
    add("fake_out_of_memory", &fake_out_of_memory);
    add("fake_algorithm_error", &fake_algorithm_error);
    add("fake_undeclared_input", &fake_undeclared_input);
    return registry;
}

RunOptions fixture_run(const std::string& algorithm) {
    RunOptions options;
    options.algorithm = algorithm;
    options.input_dir = path_to_utf8(fixtures_dir());
    options.repeat = 3;
    options.export_results = false;
    return options;
}

// --- execute_run con dobles --------------------------------------------------

TEST(Runner, ExecuteMeasuresRepetitionsAndBuildsResult) {
    const Registry registry = fake_registry();
    g_fake_calls = 0;
    RunOptions options = fixture_run("fake_success");
    options.warmup = 2;
    auto result = execute_run(registry, options);
    ASSERT_TRUE(result) << format_error(result.error());
    EXPECT_EQ(g_fake_calls, 5);  // 2 calentamiento + 3 medidas
    EXPECT_EQ(result->algorithm, "fake_success");
    EXPECT_EQ(result->module_title, "Módulo 9 – Módulo de prueba");
    EXPECT_EQ(result->timing.repetitions, 3U);
    EXPECT_EQ(result->timing.warmup, 2U);
    EXPECT_EQ(result->input_size.n, 8U);
    EXPECT_EQ(result->estimated_bytes, 128U);
    EXPECT_TRUE(result->dataset.synthetic);
    ASSERT_EQ(result->params.size(), 1U);
    EXPECT_EQ(result->params[0], (std::pair<std::string, std::string>{"scale", "1.5"}));
    EXPECT_EQ(result->solution.find("first")->as_string(), "Colonia Sint\xC3\xA9tica A");
    EXPECT_EQ(result->metrics.front().value.as_integer(),
              5);  // la salida es la de la última corrida
    EXPECT_FALSE(result->environment.compiler.empty());
}

TEST(Runner, ExceptionsBecomeInternalErrors) {
    const Registry registry = fake_registry();
    auto result = execute_run(registry, fixture_run("fake_throws"));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, ErrorCode::Internal);
    EXPECT_TRUE(contains(result.error().message, "explota a propósito"));

    auto undeclared = execute_run(registry, fixture_run("fake_undeclared_input"));
    ASSERT_FALSE(undeclared);
    EXPECT_TRUE(contains(undeclared.error().message, "sin declararla"));
}

TEST(Runner, OutOfMemoryHasItsOwnCodeAndExplainsTheLimit) {
    const Registry registry = fake_registry();
    auto result = execute_run(registry, fixture_run("fake_out_of_memory"));
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().code, ErrorCode::OutOfMemory);
    EXPECT_TRUE(contains(result.error().message, "fake_out_of_memory"));
    // El proceso de pruebas no aplica tope: el mensaje lo dice explícitamente.
    EXPECT_TRUE(contains(result.error().message, "sin tope")) << result.error().message;

    std::ostringstream out;
    std::ostringstream err;
    EXPECT_EQ(command_run(registry, fixture_run("fake_out_of_memory"), out, err), kExitOutOfMemory);
    EXPECT_TRUE(contains(err.str(), "memoria insuficiente")) << err.str();
}

TEST(Runner, ResultRecordsTheMemoryLimitInEffect) {
    const Registry registry = fake_registry();
    auto result = execute_run(registry, fixture_run("fake_success"));
    ASSERT_TRUE(result) << format_error(result.error());
    EXPECT_EQ(result->memory_limit.source, MemoryLimitSource::NotApplied);

    std::ostringstream out;
    print_result(*result, out);
    EXPECT_TRUE(contains(out.str(), "Tope memoria:")) << out.str();
}

TEST(Runner, CommandRunMapsErrorsToExitCodes) {
    const Registry registry = fake_registry();
    std::ostringstream out;
    std::ostringstream err;
    EXPECT_EQ(command_run(registry, fixture_run("fake_algorithm_error"), out, err), kExitAlgorithm);
    EXPECT_TRUE(contains(err.str(), "ciclo"));
    EXPECT_EQ(command_run(registry, fixture_run("fake_throws"), out, err), kExitInternal);

    RunOptions unknown = fixture_run("no_existe");
    EXPECT_EQ(command_run(registry, unknown, out, err), kExitUsage);
    EXPECT_TRUE(contains(err.str(), "fake_success"));  // sugiere los disponibles

    RunOptions bad_param = fixture_run("fake_success");
    bad_param.params = {{"scale", "uno"}};
    EXPECT_EQ(command_run(registry, bad_param, out, err), kExitUsage);

    RunOptions unused_file = fixture_run("fake_success");
    unused_file.files = {{"nodes", "x.csv"}};
    EXPECT_EQ(command_run(registry, unused_file, out, err), kExitUsage);
    EXPECT_TRUE(contains(err.str(), "no usa la entrada 'nodes'"));

    RunOptions missing = fixture_run("fake_success");
    missing.input_dir = path_to_utf8(sample_dir());
    EXPECT_EQ(command_run(registry, missing, out, err), kExitData);
}

TEST(Runner, CommandRunExportsAndPrintsWarnings) {
    const Registry registry = fake_registry();
    TempDir dir;
    RunOptions options = fixture_run("fake_success");
    options.export_results = true;
    options.out_dir = path_to_utf8(dir.path() / "out");
    std::ostringstream out;
    std::ostringstream err;
    ASSERT_EQ(command_run(registry, options, out, err), kExitOk) << err.str();
    const std::string text = out.str();
    EXPECT_TRUE(contains(text, "Tiempo (ms):"));
    EXPECT_TRUE(contains(text, "línea de resumen"));
    EXPECT_TRUE(contains(text, "SINTÉTICOS"));
    EXPECT_TRUE(contains(text, "benchmarks.csv"));
    EXPECT_TRUE(std::filesystem::exists(dir.path() / "out" / "benchmarks.csv"));

    auto reader = CsvReader::open(dir.path() / "out" / "benchmarks.csv");
    ASSERT_TRUE(reader);
    CsvRow row;
    ASSERT_TRUE(*reader->next(row));
    EXPECT_EQ(row[4], "true");  // columna synthetic
}

// --- Registro real: cada algoritmo corre sin colapsar ------------------------

struct SmokeCase {
    std::string algorithm;
    std::string input_dir;
    std::vector<KeyValue> files;
    std::vector<KeyValue> params;
};

std::vector<SmokeCase> team_cases() {
    const std::string sample = path_to_utf8(sample_dir());
    const std::string fixtures = path_to_utf8(fixtures_dir());
    return {
        {"dijkstra", sample, {}, {{"origin", "1"}, {"destination", "5"}}},
        {"dag_shortest_path", fixtures, {}, {{"source", "1"}}},
        {"kruskal", sample, {}, {}},
        {"max_flow_edmonds_karp",
         sample,
         {{"capacities", path_to_utf8(fixtures_dir() / "capacidades.csv")}},
         {{"source", "1"}, {"sink", "9"}}},
        {"knapsack_01", fixtures, {}, {{"capacity", "50"}}},
        {"tsp_branch_and_bound", fixtures, {}, {}},
        {"voronoi_locate", fixtures, {}, {{"lat", "19.29"}, {"lon", "-99.655"}}},
        {"optimal_bst", fixtures, {}, {}},
    };
}

TEST(TeamAlgorithms, EveryRegisteredAlgorithmHasASmokeCase) {
    Registry registry;
    ASSERT_TRUE(urban::modules::register_all_modules(registry));
    const auto cases = team_cases();
    for (const AlgorithmInfo* info : registry.algorithms()) {
        const bool covered = std::any_of(cases.begin(), cases.end(), [&](const SmokeCase& c) {
            return c.algorithm == info->name;
        });
        EXPECT_TRUE(covered) << "agrega un SmokeCase para " << info->name;
    }
}

TEST(TeamAlgorithms, EveryAlgorithmRunsOrReportsNotImplemented) {
    Registry registry;
    ASSERT_TRUE(urban::modules::register_all_modules(registry));
    for (const SmokeCase& smoke : team_cases()) {
        RunOptions options;
        options.algorithm = smoke.algorithm;
        options.input_dir = smoke.input_dir;
        options.files = smoke.files;
        options.params = smoke.params;
        options.repeat = 2;
        options.export_results = false;
        std::ostringstream out;
        std::ostringstream err;
        int code = kExitInternal;
        EXPECT_NO_THROW(code = command_run(registry, options, out, err)) << smoke.algorithm;
        EXPECT_TRUE(code == kExitOk || code == kExitNotImplemented)
            << smoke.algorithm << " terminó con código " << code << "\n"
            << err.str();
        if (code == kExitNotImplemented) {
            EXPECT_TRUE(contains(err.str(), "no implementado")) << smoke.algorithm;
        }
    }
}

// --- list y validate ---------------------------------------------------------

TEST(Runner, ListShowsEveryAlgorithmAndFiltersByModule) {
    Registry registry;
    ASSERT_TRUE(urban::modules::register_all_modules(registry));
    std::ostringstream out;
    std::ostringstream err;
    ASSERT_EQ(command_list(registry, "", out, err), kExitOk);
    for (const AlgorithmInfo* info : registry.algorithms()) {
        EXPECT_TRUE(contains(out.str(), info->name)) << info->name;
    }
    EXPECT_TRUE(contains(out.str(), "Módulo 5 – Sectorización"));

    std::ostringstream only;
    ASSERT_EQ(command_list(registry, "4", only, err), kExitOk);
    EXPECT_TRUE(contains(only.str(), "knapsack_01"));
    EXPECT_FALSE(contains(only.str(), "dijkstra"));
    EXPECT_EQ(command_list(registry, "logistics", only, err), kExitOk);
    EXPECT_EQ(command_list(registry, "modulo_x", only, err), kExitUsage);
}

TEST(Runner, ValidateSampleAndFixtures) {
    std::ostringstream out;
    std::ostringstream err;
    RunOptions sample;
    sample.input_dir = path_to_utf8(sample_dir());
    EXPECT_EQ(command_validate(sample, out, err), kExitOk) << err.str();
    EXPECT_TRUE(contains(out.str(), "nodos.csv (15 filas)"));
    EXPECT_TRUE(contains(out.str(), "calles.csv (22 filas)"));
    EXPECT_TRUE(contains(out.str(), "referencias streets -> nodes"));

    RunOptions fixtures;
    fixtures.input_dir = path_to_utf8(fixtures_dir());
    fixtures.files = {{"nodes", path_to_utf8(sample_dir() / "nodos.csv")}};
    std::ostringstream out2;
    EXPECT_EQ(command_validate(fixtures, out2, err), kExitOk) << err.str();
    EXPECT_TRUE(contains(out2.str(), "SINTÉTICO"));
    EXPECT_TRUE(contains(out2.str(), "referencias capacities -> nodes"));
}

TEST(Runner, ValidateReportsInvalidFilesAndEmptyDirectories) {
    TempDir dir;
    dir.write("nodos.csv", "ID,Latitud,Longitud,Nombre\n1,19,-99,A\n");
    dir.write("calles.csv", "Origen_ID,Destino_ID,Distancia_Metros,Es_Un_Sentido\n1,2,-5,True\n");
    std::ostringstream out;
    std::ostringstream err;
    RunOptions options;
    options.input_dir = path_to_utf8(dir.path());
    EXPECT_EQ(command_validate(options, out, err), kExitData);
    EXPECT_TRUE(contains(out.str(), "[ERROR] streets"));
    EXPECT_TRUE(contains(err.str(), "Distancia_Metros"));

    TempDir empty;
    RunOptions none;
    none.input_dir = path_to_utf8(empty.path());
    EXPECT_EQ(command_validate(none, out, err), kExitData);
}

}  // namespace
