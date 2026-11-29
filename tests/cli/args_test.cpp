#include "cli/args.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "support/test_support.hpp"

namespace {

using namespace urban::cli;
using urban::core::ErrorCode;
using urban::test::contains;

using Args = std::vector<std::string>;

TEST(Args, NoArgumentsMeansInteractive) {
    auto command = parse_args({});
    ASSERT_TRUE(command);
    EXPECT_EQ(command->kind, CommandKind::Interactive);
    EXPECT_EQ(parse_args({"interactive"})->kind, CommandKind::Interactive);
}

TEST(Args, HelpAndVersionVariants) {
    for (const char* verb : {"help", "--help", "-h"}) {
        auto command = parse_args({verb});
        ASSERT_TRUE(command) << verb;
        EXPECT_EQ(command->kind, CommandKind::Help);
    }
    EXPECT_EQ(parse_args({"--version"})->kind, CommandKind::Version);
    EXPECT_EQ(parse_args({"version"})->kind, CommandKind::Version);
    EXPECT_FALSE(parse_args({"help", "extra"}));
}

TEST(Args, ListWithOptionalModuleFilter) {
    auto plain = parse_args({"list"});
    ASSERT_TRUE(plain);
    EXPECT_EQ(plain->kind, CommandKind::List);
    EXPECT_TRUE(plain->module.empty());

    auto filtered = parse_args({"list", "--module", "routing"});
    ASSERT_TRUE(filtered);
    EXPECT_EQ(filtered->module, "routing");
    EXPECT_EQ(parse_args({"list", "--module=4"})->module, "4");
    EXPECT_FALSE(parse_args({"list", "--module"}));
    EXPECT_FALSE(parse_args({"list", "--otro"}));
}

TEST(Args, RunDefaults) {
    auto command = parse_args({"run", "kruskal"});
    ASSERT_TRUE(command);
    EXPECT_EQ(command->kind, CommandKind::Run);
    const RunOptions& run = command->run;
    EXPECT_EQ(run.algorithm, "kruskal");
    EXPECT_EQ(run.input_dir, "data/sample");
    EXPECT_EQ(run.out_dir, "output");
    EXPECT_EQ(run.repeat, kDefaultRepeat);
    EXPECT_EQ(run.warmup, 0U);
    EXPECT_TRUE(run.export_results);
    EXPECT_TRUE(run.params.empty());
    EXPECT_TRUE(run.files.empty());
}

TEST(Args, RunWithAllOptionsInBothStyles) {
    auto command = parse_args({"run", "dijkstra", "--input", "datos/osm", "--param", "origin=1",
                               "--param=destination = 5", "--repeat=10", "--warmup", "2", "--out",
                               "salidas", "--file", "streets=otra/calles.csv", "--no-export"});
    ASSERT_TRUE(command) << command.error().message;
    const RunOptions& run = command->run;
    EXPECT_EQ(run.input_dir, "datos/osm");
    ASSERT_EQ(run.params.size(), 2U);
    EXPECT_EQ(run.params[0], (KeyValue{"origin", "1"}));
    EXPECT_EQ(run.params[1], (KeyValue{"destination", "5"}));  // espacios recortados
    EXPECT_EQ(run.repeat, 10U);
    EXPECT_EQ(run.warmup, 2U);
    EXPECT_EQ(run.out_dir, "salidas");
    ASSERT_EQ(run.files.size(), 1U);
    EXPECT_EQ(run.files[0], (KeyValue{"streets", "otra/calles.csv"}));
    EXPECT_FALSE(run.export_results);
}

TEST(Args, RunAcceptsNegativeNumbersInParams) {
    auto command = parse_args({"run", "voronoi_locate", "--param", "lon=-99.65"});
    ASSERT_TRUE(command);
    EXPECT_EQ(command->run.params[0].second, "-99.65");
}

TEST(Args, RunErrors) {
    const std::vector<Args> invalid = {
        {"run"},
        {"run", "--repeat", "3"},
        {"run", "dijkstra", "--repeat", "0"},
        {"run", "dijkstra", "--repeat", "abc"},
        {"run", "dijkstra", "--repeat", "-1"},
        {"run", "dijkstra", "--repeat", "100001"},
        {"run", "dijkstra", "--warmup", "x"},
        {"run", "dijkstra", "--repeat"},
        {"run", "dijkstra", "--input"},
        {"run", "dijkstra", "--input", "--repeat", "3"},
        {"run", "dijkstra", "--param", "origin"},
        {"run", "dijkstra", "--param", "=1"},
        {"run", "dijkstra", "--param", "origin="},
        {"run", "dijkstra", "--file", "calles=x.csv"},
        {"run", "dijkstra", "--file", "streets=a.csv", "--file", "streets=b.csv"},
        {"run", "dijkstra", "--no-export=si"},
        {"run", "dijkstra", "--desconocida"},
        {"run", "dijkstra", "posicional"},
        {"run", "dijkstra", "--input="},
    };
    for (const Args& args : invalid) {
        auto command = parse_args(args);
        std::string joined;
        for (const auto& a : args)
            joined += a + ' ';
        ASSERT_FALSE(command) << "debió fallar: " << joined;
        EXPECT_EQ(command.error().code, ErrorCode::InvalidArgument) << joined;
        EXPECT_TRUE(contains(command.error().message, "urban_os help")) << joined;
    }
}

TEST(Args, ValidateOptions) {
    auto command = parse_args(
        {"validate", "--input", "data/fixtures", "--file", "nodes=data/sample/nodos.csv"});
    ASSERT_TRUE(command);
    EXPECT_EQ(command->kind, CommandKind::Validate);
    EXPECT_EQ(command->run.input_dir, "data/fixtures");
    ASSERT_EQ(command->run.files.size(), 1U);
    EXPECT_FALSE(parse_args({"validate", "--param", "x=1"}));
}

TEST(Args, UnknownCommand) {
    auto command = parse_args({"ejecutar"});
    ASSERT_FALSE(command);
    EXPECT_TRUE(contains(command.error().message, "ejecutar"));
}

TEST(Args, UsageMentionsCommandsAndInputKinds) {
    const std::string text = usage();
    for (const char* needle : {"list", "run", "validate", "--repeat", "--param", "--file", "nodes",
                               "tsp_matrix", "colonies", "Códigos de salida", "--max-memory-mb",
                               "URBAN_OS_MAX_MEMORY_MB", "7 memoria insuficiente"}) {
        EXPECT_TRUE(contains(text, needle)) << needle;
    }
}

TEST(Args, MaxMemoryIsAGlobalOptionInAnyPosition) {
    EXPECT_FALSE(parse_args({"list"})->max_memory_mb.has_value());

    auto before = parse_args({"--max-memory-mb", "2048", "run", "kruskal"});
    ASSERT_TRUE(before) << before.error().message;
    EXPECT_EQ(before->kind, CommandKind::Run);
    EXPECT_EQ(before->run.algorithm, "kruskal");
    EXPECT_EQ(before->max_memory_mb, 2048U);

    auto after = parse_args({"run", "dijkstra", "--param", "origin=1", "--max-memory-mb=512"});
    ASSERT_TRUE(after) << after.error().message;
    EXPECT_EQ(after->max_memory_mb, 512U);
    ASSERT_EQ(after->run.params.size(), 1U);

    auto validate = parse_args({"validate", "--max-memory-mb", "0"});
    ASSERT_TRUE(validate);
    EXPECT_EQ(validate->max_memory_mb, 0U);

    // Solo la opción: menú interactivo con tope.
    auto interactive = parse_args({"--max-memory-mb", "1024"});
    ASSERT_TRUE(interactive);
    EXPECT_EQ(interactive->kind, CommandKind::Interactive);
    EXPECT_EQ(interactive->max_memory_mb, 1024U);
}

TEST(Args, MaxMemoryRejectsInvalidValues) {
    const std::vector<Args> invalid = {
        {"run", "kruskal", "--max-memory-mb"},
        {"run", "kruskal", "--max-memory-mb", "--repeat", "3"},
        {"run", "kruskal", "--max-memory-mb", "abc"},
        {"run", "kruskal", "--max-memory-mb", "-5"},
        {"run", "kruskal", "--max-memory-mb", "10"},  // menor que el mínimo
        {"run", "kruskal", "--max-memory-mb=1.5"},
        {"--max-memory-mb", "512", "run", "kruskal", "--max-memory-mb", "1024"},
    };
    for (const Args& args : invalid) {
        auto command = parse_args(args);
        ASSERT_FALSE(command) << args.back();
        EXPECT_EQ(command.error().code, ErrorCode::InvalidArgument);
        EXPECT_TRUE(contains(command.error().message, "--max-memory-mb"));
    }
}

TEST(Args, ExitCodes) {
    EXPECT_EQ(exit_code_for(ErrorCode::InvalidArgument), kExitUsage);
    EXPECT_EQ(exit_code_for(ErrorCode::UnknownAlgorithm), kExitUsage);
    EXPECT_EQ(exit_code_for(ErrorCode::FileNotFound), kExitData);
    EXPECT_EQ(exit_code_for(ErrorCode::IoError), kExitData);
    EXPECT_EQ(exit_code_for(ErrorCode::ParseError), kExitData);
    EXPECT_EQ(exit_code_for(ErrorCode::ValidationError), kExitData);
    EXPECT_EQ(exit_code_for(ErrorCode::NotImplemented), kExitNotImplemented);
    EXPECT_EQ(exit_code_for(ErrorCode::AlgorithmError), kExitAlgorithm);
    EXPECT_EQ(exit_code_for(ErrorCode::OutputError), kExitOutput);
    EXPECT_EQ(exit_code_for(ErrorCode::OutOfMemory), kExitOutOfMemory);
    EXPECT_EQ(kExitOutOfMemory, 7);
    EXPECT_EQ(exit_code_for(ErrorCode::Internal), kExitInternal);
}

}  // namespace
