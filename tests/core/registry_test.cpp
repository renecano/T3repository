#include "urban/core/registry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <stdexcept>
#include <string>

#include "support/test_support.hpp"
#include "urban/modules/all.hpp"

namespace {

using namespace urban::core;
using urban::test::contains;

Expected<AlgorithmOutput> noop_run(const RunContext&) {
    return AlgorithmOutput{};
}

ModuleInfo module(const std::string& key, int number) {
    ModuleInfo info;
    info.key = key;
    info.number = number;
    info.title = "Título " + key;
    return info;
}

AlgorithmInfo algorithm(const std::string& name, const std::string& module_key = "routing") {
    AlgorithmInfo info;
    info.name = name;
    info.module = module_key;
    info.description = "descripción";
    info.time_complexity = "O(1)";
    info.space_complexity = "O(1)";
    info.run = &noop_run;
    return info;
}

ParamSpec param(const std::string& name, ParamType type, bool required = true,
                const std::string& default_value = "") {
    ParamSpec spec;
    spec.name = name;
    spec.type = type;
    spec.required = required;
    spec.default_value = default_value;
    spec.description = "desc " + name;
    return spec;
}

// --- Registro ----------------------------------------------------------------

TEST(Registry, AddAndFind) {
    Registry registry;
    ASSERT_TRUE(registry.add_module(module("routing", 2)));
    ASSERT_TRUE(registry.add(algorithm("dijkstra")));
    ASSERT_NE(registry.find("dijkstra"), nullptr);
    EXPECT_EQ(registry.find("dijkstra")->module, "routing");
    EXPECT_EQ(registry.find("nope"), nullptr);
    EXPECT_NE(registry.find_module("routing"), nullptr);
    EXPECT_EQ(registry.algorithms_in("routing").size(), 1U);
    EXPECT_TRUE(registry.algorithms_in("otro").empty());
}

TEST(Registry, ModulesAreSortedByNumber) {
    Registry registry;
    ASSERT_TRUE(registry.add_module(module("c", 5)));
    ASSERT_TRUE(registry.add_module(module("a", 2)));
    ASSERT_TRUE(registry.add_module(module("b", 3)));
    const auto modules = registry.modules();
    ASSERT_EQ(modules.size(), 3U);
    EXPECT_EQ(modules[0]->key, "a");
    EXPECT_EQ(modules[1]->key, "b");
    EXPECT_EQ(modules[2]->key, "c");
}

TEST(Registry, RejectsInvalidModules) {
    Registry registry;
    EXPECT_FALSE(registry.add_module(module("Routing", 2)));  // no snake_case
    EXPECT_FALSE(registry.add_module(module("", 2)));
    ModuleInfo untitled = module("x", 1);
    untitled.title.clear();
    EXPECT_FALSE(registry.add_module(untitled));
    ASSERT_TRUE(registry.add_module(module("routing", 2)));
    EXPECT_FALSE(registry.add_module(module("routing", 9)));  // duplicado
}

TEST(Registry, RejectsInvalidAlgorithms) {
    Registry registry;
    ASSERT_TRUE(registry.add_module(module("routing", 2)));
    EXPECT_FALSE(registry.add(algorithm("Dijkstra")));            // mayúsculas
    EXPECT_FALSE(registry.add(algorithm("dijkstra-heap")));       // guion
    EXPECT_FALSE(registry.add(algorithm("2opt")));                // inicia con dígito
    EXPECT_FALSE(registry.add(algorithm("x", "no_registrado")));  // módulo inexistente

    AlgorithmInfo no_run = algorithm("sin_run");
    no_run.run = nullptr;
    EXPECT_FALSE(registry.add(no_run));

    AlgorithmInfo no_complexity = algorithm("sin_complejidad");
    no_complexity.space_complexity.clear();
    const Status status = registry.add(no_complexity);
    ASSERT_FALSE(status);
    EXPECT_TRUE(contains(status.error().message, "complejidad"));

    ASSERT_TRUE(registry.add(algorithm("dijkstra")));
    EXPECT_FALSE(registry.add(algorithm("dijkstra")));  // duplicado
    EXPECT_EQ(registry.algorithms().size(), 1U);
}

TEST(Registry, RejectsInvalidParamSpecs) {
    Registry registry;
    ASSERT_TRUE(registry.add_module(module("routing", 2)));

    AlgorithmInfo dup = algorithm("dup");
    dup.params = {param("origin", ParamType::Integer), param("origin", ParamType::Integer)};
    EXPECT_FALSE(registry.add(dup));

    AlgorithmInfo bad_name = algorithm("bad_name");
    bad_name.params = {param("Origin", ParamType::Integer)};
    EXPECT_FALSE(registry.add(bad_name));

    AlgorithmInfo required_default = algorithm("required_default");
    required_default.params = {param("k", ParamType::Integer, true, "3")};
    EXPECT_FALSE(registry.add(required_default));

    AlgorithmInfo bad_default = algorithm("bad_default");
    bad_default.params = {param("k", ParamType::Integer, false, "tres")};
    EXPECT_FALSE(registry.add(bad_default));

    AlgorithmInfo bad_choice = algorithm("bad_choice");
    ParamSpec mode = param("mode", ParamType::Text, false, "otro");
    mode.choices = {"a", "b"};
    bad_choice.params = {mode};
    EXPECT_FALSE(registry.add(bad_choice));
}

TEST(Registry, IdentifierRules) {
    EXPECT_TRUE(is_valid_identifier("knapsack_01"));
    EXPECT_TRUE(is_valid_identifier("a"));
    EXPECT_FALSE(is_valid_identifier(""));
    EXPECT_FALSE(is_valid_identifier("_x"));
    EXPECT_FALSE(is_valid_identifier("tsp bb"));
    EXPECT_FALSE(is_valid_identifier("ñ"));
}

// --- Parámetros --------------------------------------------------------------

TEST(Params, ResolveAppliesDefaultsAndValidatesTypes) {
    ParamSpec mode = param("mode", ParamType::Text, false, "shortest");
    mode.choices = {"shortest", "critical"};
    const std::vector<ParamSpec> specs = {param("origin", ParamType::Integer),
                                          param("lat", ParamType::Real),
                                          param("target", ParamType::Integer, false), mode};
    auto params = resolve_params(specs, {{"origin", " 7 "}, {"lat", "-19.5"}});
    ASSERT_TRUE(params) << params.error().message;
    EXPECT_EQ(params->integer("origin"), 7);
    EXPECT_DOUBLE_EQ(params->real("lat"), -19.5);
    EXPECT_FALSE(params->has("target"));          // opcional sin default
    EXPECT_EQ(params->text("mode"), "shortest");  // default aplicado
    EXPECT_THROW((void)params->text("target"), std::logic_error);
    EXPECT_THROW((void)params->integer("nope"), std::logic_error);
}

TEST(Params, ResolveRejectsUnknownDuplicateMissingAndBadValues) {
    ParamSpec mode = param("mode", ParamType::Text, false, "shortest");
    mode.choices = {"shortest", "critical"};
    const std::vector<ParamSpec> specs = {param("origin", ParamType::Integer),
                                          param("lat", ParamType::Real, false), mode};

    auto unknown = resolve_params(specs, {{"origin", "1"}, {"origen", "1"}});
    ASSERT_FALSE(unknown);
    EXPECT_TRUE(contains(unknown.error().message, "origen"));
    EXPECT_TRUE(contains(unknown.error().message, "origin"));

    auto duplicate = resolve_params(specs, {{"origin", "1"}, {"origin", "2"}});
    ASSERT_FALSE(duplicate);
    EXPECT_TRUE(contains(duplicate.error().message, "más de una vez"));

    auto missing = resolve_params(specs, {});
    ASSERT_FALSE(missing);
    EXPECT_TRUE(contains(missing.error().message, "--param origin="));

    EXPECT_FALSE(resolve_params(specs, {{"origin", "1.5"}}));
    EXPECT_FALSE(resolve_params(specs, {{"origin", "1"}, {"lat", "19,5"}}));
    EXPECT_FALSE(resolve_params(specs, {{"origin", "1"}, {"mode", "fastest"}}));
    EXPECT_TRUE(resolve_params(specs, {{"origin", "1"}, {"mode", "critical"}}));

    auto no_params = resolve_params({}, {{"x", "1"}});
    ASSERT_FALSE(no_params);
    EXPECT_TRUE(contains(no_params.error().message, "ninguno"));
}

TEST(Params, TextParamsMustBeNonEmptyUtf8) {
    const ParamSpec text = param("name", ParamType::Text);
    EXPECT_TRUE(validate_param_value(text, "Centro"));
    EXPECT_FALSE(validate_param_value(text, "   "));
    EXPECT_FALSE(validate_param_value(text, "Estaci\xF3n"));
}

TEST(Registry, NotImplementedError) {
    const Error error = not_implemented("dijkstra", "Módulo 2");
    EXPECT_EQ(error.code, ErrorCode::NotImplemented);
    EXPECT_TRUE(contains(error.message, "dijkstra"));
    EXPECT_TRUE(contains(error.message, "feature/dijkstra"));
}

TEST(Registry, VectorBytesUsesCapacity) {
    std::vector<int> items;
    items.reserve(10);
    EXPECT_EQ(vector_bytes(items), 10 * sizeof(int));
}

// --- Registro real de los módulos del equipo ---------------------------------

TEST(TeamRegistry, RegistersFourModulesAndEightAlgorithms) {
    Registry registry;
    ASSERT_TRUE(urban::modules::register_all_modules(registry));

    const auto modules = registry.modules();
    ASSERT_EQ(modules.size(), 4U);
    EXPECT_EQ(modules[0]->key, "routing");
    EXPECT_EQ(modules[0]->number, 2);
    EXPECT_EQ(modules[1]->key, "infrastructure");
    EXPECT_EQ(modules[1]->number, 3);
    EXPECT_EQ(modules[2]->key, "logistics");
    EXPECT_EQ(modules[2]->number, 4);
    EXPECT_EQ(modules[3]->key, "sectorization");
    EXPECT_EQ(modules[3]->number, 5);

    const std::vector<std::pair<std::string, std::string>> expected = {
        {"dijkstra", "routing"},
        {"dag_shortest_path", "routing"},
        {"kruskal", "infrastructure"},
        {"max_flow_edmonds_karp", "infrastructure"},
        {"knapsack_01", "logistics"},
        {"tsp_branch_and_bound", "logistics"},
        {"voronoi_locate", "sectorization"},
        {"optimal_bst", "sectorization"},
    };
    ASSERT_EQ(registry.algorithms().size(), expected.size());
    for (const auto& [name, module_key] : expected) {
        const AlgorithmInfo* info = registry.find(name);
        ASSERT_NE(info, nullptr) << name;
        EXPECT_EQ(info->module, module_key) << name;
        EXPECT_FALSE(info->inputs.empty()) << name;
        EXPECT_FALSE(info->time_complexity.empty()) << name;
        EXPECT_FALSE(info->space_complexity.empty()) << name;
    }
}

TEST(TeamRegistry, RegisteringTwiceFails) {
    Registry registry;
    ASSERT_TRUE(urban::modules::register_all_modules(registry));
    EXPECT_FALSE(urban::modules::register_all_modules(registry));
}

}  // namespace
