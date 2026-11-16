#include "cli/app.hpp"

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <vector>

#include "cli/args.hpp"
#include "support/test_support.hpp"
#include "urban/core/platform.hpp"

namespace {

using namespace urban::cli;
using urban::test::contains;

struct AppRun {
    int code;
    std::string out;
    std::string err;
};

AppRun run(const std::vector<std::string>& args, const std::string& input = "") {
    std::istringstream in(input);
    std::ostringstream out;
    std::ostringstream err;
    const int code = run_app(args, in, out, err);
    return {code, out.str(), err.str()};
}

TEST(App, HelpVersionAndList) {
    const AppRun help = run({"help"});
    EXPECT_EQ(help.code, kExitOk);
    EXPECT_TRUE(contains(help.out, "Uso:"));

    const AppRun version = run({"--version"});
    EXPECT_EQ(version.code, kExitOk);
    EXPECT_TRUE(contains(version.out, "urban_os " + urban::core::build_info().version));

    const AppRun list = run({"list"});
    EXPECT_EQ(list.code, kExitOk);
    EXPECT_TRUE(contains(list.out, "Algoritmos registrados: 8"));
}

TEST(App, UsageErrorsReturnTwo) {
    const AppRun unknown = run({"frobnicar"});
    EXPECT_EQ(unknown.code, kExitUsage);
    EXPECT_TRUE(contains(unknown.err, "comando desconocido"));
    EXPECT_EQ(run({"run", "no_existe", "--no-export"}).code, kExitUsage);
}

TEST(App, RunStubReturnsNotImplemented) {
    const std::string sample = urban::core::path_to_utf8(urban::test::sample_dir());
    const AppRun stub = run({"run", "kruskal", "--input", sample, "--no-export", "--repeat", "1"});
    EXPECT_TRUE(stub.code == kExitNotImplemented || stub.code == kExitOk) << stub.err;
}

TEST(App, InteractiveModeWithoutArguments) {
    const AppRun session = run({}, "0\n");
    EXPECT_EQ(session.code, kExitOk);
    EXPECT_TRUE(contains(session.out, "Módulos:"));
}

}  // namespace
