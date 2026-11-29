#include "urban/core/result.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <string>

#include "support/test_support.hpp"
#include "urban/core/csv.hpp"

namespace {

using namespace urban::core;
using urban::test::contains;
using urban::test::read_file;
using urban::test::TempDir;

Result sample_result() {
    Result result;
    result.algorithm = "dijkstra";
    result.module = "routing";
    result.module_title = "Módulo 2 – Ruteo de emergencias";
    result.timestamp =
        format_utc(std::chrono::system_clock::time_point(std::chrono::milliseconds(1794862387123)));
    result.dataset.root = "data/sample";
    result.dataset.files = {LoadedFile{InputKind::Nodes, "data/sample/nodos.csv", 15, false}};
    result.dataset.warnings = {"advertencia \"citada\""};
    result.params = {{"origin", "1"}, {"destination", "5"}};
    result.input_size = {15, 22};
    result.timing = summarize({0.5, 0.25, 0.75}, 1);
    result.load_ms = 1.5;
    result.estimated_bytes = 4096;
    result.metrics = {json::Member{"relaxations", 37}};
    result.solution = json::object({{"distance_m", 2050.0}, {"path", json::array({1, 2, 4, 5})}});
    result.summary = {"Ruta: 1 -> 2 -> 4 -> 5"};
    result.environment = BuildInfo{"0.1.0", "Release", "GCC test", "linux"};
    return result;
}

TEST(Result, JsonRecordsTheAppliedMemoryLimit) {
    Result result = sample_result();
    result.memory_limit.active = true;
    result.memory_limit.limit_mb = 512;
    result.memory_limit.physical_mb = 8000;
    result.memory_limit.source = MemoryLimitSource::Flag;
    const std::string text = json::to_string(to_json(result), 0);
    EXPECT_TRUE(contains(text,
                         "\"memory_limit\":{\"active\":true,\"limit_mb\":512,"
                         "\"physical_mb\":8000,\"source\":\"flag\"}"))
        << text;
}

TEST(Result, JsonContainsAllSchemaFields) {
    const std::string text = json::to_string(to_json(sample_result()), 0);
    for (const char* field : {"\"schema_version\":2",
                              "\"memory_limit\":{\"active\":false,\"limit_mb\":null,"
                              "\"physical_mb\":null,\"source\":\"not_applied\"}",
                              "\"algorithm\":\"dijkstra\"",
                              "\"module\":\"routing\"",
                              "\"timestamp_utc\":\"2026-11-16T20:53:07.123Z\"",
                              "\"root\":\"data/sample\"",
                              "\"synthetic\":false",
                              "\"kind\":\"nodes\"",
                              "\"rows\":15",
                              "\"origin\":\"1\"",
                              "\"input_size\":{\"n\":15,\"m\":22}",
                              "\"unit\":\"ms\"",
                              "\"repetitions\":3",
                              "\"warmup\":1",
                              "\"median\":0.5",
                              "\"min\":0.25",
                              "\"max\":0.75",
                              "\"samples\":[0.5,0.25,0.75]",
                              "\"load_ms\":1.5",
                              "\"estimated_bytes\":4096",
                              "\"metrics\":{\"relaxations\":37}",
                              "\"path\":[1,2,4,5]",
                              "\"advertencia \\\"citada\\\"\"",
                              "\"build_type\":\"Release\""}) {
        EXPECT_TRUE(contains(text, field)) << "falta " << field << " en " << text;
    }
}

TEST(Result, ExportWritesJsonAndAppendsBenchmarks) {
    TempDir dir;
    const auto out_dir = dir.path() / "output" / "nested";
    Result result = sample_result();

    auto first = export_result(result, out_dir);
    ASSERT_TRUE(first) << format_error(first.error());
    EXPECT_EQ(first->json.filename().string(), "dijkstra_20261116T205307123Z.json");
    const std::string json_text = read_file(first->json);
    EXPECT_EQ(json_text.front(), '{');
    EXPECT_EQ(json_text.back(), '\n');
    EXPECT_FALSE(std::filesystem::exists(first->json.string() + ".tmp"));

    // Misma marca de tiempo -> sufijo _2, nunca sobrescribe.
    auto second = export_result(result, out_dir);
    ASSERT_TRUE(second);
    EXPECT_EQ(second->json.filename().string(), "dijkstra_20261116T205307123Z_2.json");

    auto reader = CsvReader::open(first->benchmarks);
    ASSERT_TRUE(reader) << format_error(reader.error());
    EXPECT_EQ(reader->header(), benchmark_columns());
    CsvRow row;
    CsvRow last;
    int rows = 0;
    while (*reader->next(row)) {
        ++rows;
        EXPECT_EQ(row[1], "dijkstra");
        EXPECT_EQ(row[4], "false");
        EXPECT_EQ(row[9], "0.5");
        last = row;
    }
    EXPECT_EQ(rows, 2);
    ASSERT_EQ(last.size(), benchmark_columns().size());
    EXPECT_EQ(last.back(), "dijkstra_20261116T205307123Z_2.json");
}

TEST(Result, BenchmarksEscapesFieldsWithCommas) {
    TempDir dir;
    Result result = sample_result();
    result.dataset.root = "datos, con coma";
    result.environment.compiler = "GCC \"16\"";
    ASSERT_TRUE(append_benchmark_row(result, dir.path() / "b.csv", "x.json"));
    auto reader = CsvReader::open(dir.path() / "b.csv");
    ASSERT_TRUE(reader);
    CsvRow row;
    ASSERT_TRUE(*reader->next(row));
    EXPECT_EQ(row[3], "datos, con coma");
    EXPECT_EQ(row[15], "GCC \"16\"");
}

TEST(Result, RefusesToMixBenchmarkSchemas) {
    TempDir dir;
    const auto file = dir.write("benchmarks.csv", "otra,cosa\n1,2\n");
    const Status status = append_benchmark_row(sample_result(), file, "x.json");
    ASSERT_FALSE(status);
    EXPECT_EQ(status.error().code, ErrorCode::OutputError);
    EXPECT_EQ(read_file(file), "otra,cosa\n1,2\n");  // intacto
}

TEST(Result, ExportFailsCleanlyWhenOutDirIsAFile) {
    TempDir dir;
    const auto file = dir.write("ocupado", "x");
    auto exported = export_result(sample_result(), file);
    ASSERT_FALSE(exported);
    EXPECT_EQ(exported.error().code, ErrorCode::OutputError);
}

}  // namespace
