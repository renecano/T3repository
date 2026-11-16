#include "cli/menu.hpp"

#include <gtest/gtest.h>

#include <sstream>
#include <string>

#include "support/test_support.hpp"
#include "urban/core/platform.hpp"
#include "urban/modules/all.hpp"

namespace {

using namespace urban::cli;
using namespace urban::core;
using urban::test::contains;
using urban::test::fixtures_dir;
using urban::test::sample_dir;

Registry team_registry() {
    Registry registry;
    EXPECT_TRUE(urban::modules::register_all_modules(registry));
    return registry;
}

struct Session {
    int code;
    std::string out;
    std::string err;
};

Session run_session(const Registry& registry, const std::string& input) {
    std::istringstream in(input);
    std::ostringstream out;
    std::ostringstream err;
    const int code = run_interactive(registry, in, out, err);
    return {code, out.str(), err.str()};
}

TEST(Menu, ExitImmediately) {
    const Session s = run_session(team_registry(), "0\n");
    EXPECT_EQ(s.code, 0);
    EXPECT_TRUE(contains(s.out, "Módulo 2 – Ruteo de emergencias"));
    EXPECT_TRUE(contains(s.out, "Módulo 5 – Sectorización"));
    EXPECT_TRUE(contains(s.out, "Hasta luego"));
}

TEST(Menu, EndOfInputExitsCleanly) {
    EXPECT_EQ(run_session(team_registry(), "").code, 0);
    EXPECT_EQ(run_session(team_registry(), "1\n").code, 0);
    EXPECT_EQ(run_session(team_registry(), "1\n1\n").code, 0);
}

TEST(Menu, InvalidChoicesArePromptedAgain) {
    const Session s = run_session(team_registry(), "9\nabc\n-1\n0\n");
    EXPECT_EQ(s.code, 0);
    EXPECT_TRUE(contains(s.out, "Opción inválida"));
}

TEST(Menu, RunsStubAndReportsNotImplementedWithoutCrashing) {
    // Módulo 2 -> dijkstra -> datos del profesor -> origin, destination -> repeticiones.
    const std::string input = "1\n1\n" + path_to_utf8(sample_dir()) + "\n1\n5\n2\n0\n";
    const Session s = run_session(team_registry(), input);
    EXPECT_EQ(s.code, 0);
    EXPECT_TRUE(contains(s.err, "no implementado")) << s.err;
    EXPECT_TRUE(contains(s.out, "Hasta luego"));
}

TEST(Menu, RevalidatesParamsUntilValid) {
    // knapsack_01: capacidad vacía (requerida), luego texto inválido, luego 50.
    const std::string input =
        "3\n1\n" + path_to_utf8(fixtures_dir()) + "\n\ncincuenta\n50\nx\n3\n0\n";
    const Session s = run_session(team_registry(), input);
    EXPECT_EQ(s.code, 0);
    EXPECT_TRUE(contains(s.out, "Este parámetro es requerido"));
    EXPECT_TRUE(contains(s.out, "debe ser entero"));
    EXPECT_TRUE(contains(s.out, "Escribe un entero entre 1"));
    EXPECT_TRUE(contains(s.err, "no implementado"));
}

TEST(Menu, MissingFileOffersAlternativeOrCancel) {
    // knapsack_01 sobre data/sample: falta suministros.csv -> vacío cancela.
    const std::string cancel = "3\n1\n" + path_to_utf8(sample_dir()) + "\n\n0\n";
    const Session cancelled = run_session(team_registry(), cancel);
    EXPECT_EQ(cancelled.code, 0);
    EXPECT_TRUE(contains(cancelled.out, "No se encontró"));
    EXPECT_TRUE(contains(cancelled.out, "Corrida cancelada"));

    // Con ruta alternativa válida continúa hasta el stub.
    const std::string alternative = "3\n1\n" + path_to_utf8(sample_dir()) + "\n" +
                                    path_to_utf8(fixtures_dir() / "suministros.csv") +
                                    "\n10\n1\n0\n";
    const Session resumed = run_session(team_registry(), alternative);
    EXPECT_EQ(resumed.code, 0);
    EXPECT_TRUE(contains(resumed.err, "no implementado")) << resumed.out;
}

TEST(Menu, BackFromAlgorithmList) {
    const Session s = run_session(team_registry(), "2\n0\n0\n");
    EXPECT_EQ(s.code, 0);
    EXPECT_TRUE(contains(s.out, "kruskal"));
}

}  // namespace
