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

// --- Registro de prueba ------------------------------------------------------
// Las pruebas del flujo del menú usan algoritmos falsos para no depender de qué
// algoritmos del equipo siguen siendo stubs: cuando un ingeniero implementa el
// suyo, estas pruebas no deben romperse.

Expected<AlgorithmOutput> fake_not_implemented(const RunContext&) {
    return not_implemented("fake_stub", "Módulo de prueba");
}

Expected<AlgorithmOutput> fake_success(const RunContext& ctx) {
    AlgorithmOutput output;
    output.input_size = {ctx.data.colonies().size(), 0};
    output.summary = {"resultado de prueba"};
    return output;
}

// Módulo 1) con 1) fake_stub (requiere el entero `count`) y 2) fake_ok (sin parámetros).
// Ambos leen colonias.csv.
Registry fake_registry() {
    Registry registry;
    ModuleInfo module;
    module.key = "fake";
    module.number = 9;
    module.title = "Módulo de prueba";
    EXPECT_TRUE(registry.add_module(module));

    AlgorithmInfo stub;
    stub.name = "fake_stub";
    stub.module = "fake";
    stub.description = "doble de prueba que responde no implementado";
    stub.time_complexity = "O(1)";
    stub.space_complexity = "O(1)";
    stub.inputs = {InputKind::Colonies};
    ParamSpec count;
    count.name = "count";
    count.type = ParamType::Integer;
    count.description = "entero requerido";
    stub.params = {count};
    stub.run = &fake_not_implemented;
    EXPECT_TRUE(registry.add(stub));

    AlgorithmInfo ok;
    ok.name = "fake_ok";
    ok.module = "fake";
    ok.description = "doble de prueba que termina bien";
    ok.time_complexity = "O(1)";
    ok.space_complexity = "O(1)";
    ok.inputs = {InputKind::Colonies};
    ok.run = &fake_success;
    EXPECT_TRUE(registry.add(ok));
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
    // Módulo de prueba -> fake_stub -> fixtures -> count -> repeticiones.
    const std::string input = "1\n1\n" + path_to_utf8(fixtures_dir()) + "\n3\n2\n0\n";
    const Session s = run_session(fake_registry(), input);
    EXPECT_EQ(s.code, 0);
    EXPECT_TRUE(contains(s.err, "no implementado")) << s.err;
    EXPECT_TRUE(contains(s.out, "Hasta luego"));
}

TEST(Menu, SuccessfulRunPrintsResultAndCanSkipExport) {
    // fake_ok -> fixtures -> repeticiones por defecto -> "n" (no exporta nada).
    const std::string input = "1\n2\n" + path_to_utf8(fixtures_dir()) + "\n\nn\n0\n";
    const Session s = run_session(fake_registry(), input);
    EXPECT_EQ(s.code, 0);
    EXPECT_TRUE(s.err.empty()) << s.err;
    EXPECT_TRUE(contains(s.out, "resultado de prueba"));
    EXPECT_TRUE(contains(s.out, "¿Exportar"));
    EXPECT_FALSE(contains(s.out, "Exportado:"));
}

TEST(Menu, RevalidatesParamsUntilValid) {
    // count vacío (requerido), texto inválido y luego 3; repeticiones inválidas y luego 2.
    const std::string input = "1\n1\n" + path_to_utf8(fixtures_dir()) + "\n\ntres\n3\nx\n2\n0\n";
    const Session s = run_session(fake_registry(), input);
    EXPECT_EQ(s.code, 0);
    EXPECT_TRUE(contains(s.out, "Este parámetro es requerido"));
    EXPECT_TRUE(contains(s.out, "debe ser entero"));
    EXPECT_TRUE(contains(s.out, "Escribe un entero entre 1"));
    EXPECT_TRUE(contains(s.err, "no implementado"));
}

TEST(Menu, MissingFileOffersAlternativeOrCancel) {
    // data/sample no tiene colonias.csv -> vacío cancela.
    const std::string cancel = "1\n1\n" + path_to_utf8(sample_dir()) + "\n\n0\n";
    const Session cancelled = run_session(fake_registry(), cancel);
    EXPECT_EQ(cancelled.code, 0);
    EXPECT_TRUE(contains(cancelled.out, "No se encontró"));
    EXPECT_TRUE(contains(cancelled.out, "Corrida cancelada"));

    // Con ruta alternativa válida continúa hasta ejecutar el algoritmo.
    const std::string alternative = "1\n1\n" + path_to_utf8(sample_dir()) + "\n" +
                                    path_to_utf8(fixtures_dir() / "colonias.csv") + "\n3\n1\n0\n";
    const Session resumed = run_session(fake_registry(), alternative);
    EXPECT_EQ(resumed.code, 0);
    EXPECT_TRUE(contains(resumed.err, "no implementado")) << resumed.out;
}

TEST(Menu, BackFromAlgorithmList) {
    const Session s = run_session(team_registry(), "2\n0\n0\n");
    EXPECT_EQ(s.code, 0);
    EXPECT_TRUE(contains(s.out, "kruskal"));
}

}  // namespace
