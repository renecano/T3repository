#include <gtest/gtest.h>

#include <limits>

#include "support/test_support.hpp"
#include "urban/modules/sectorization.hpp"

namespace {

using namespace urban::core;
using urban::modules::sectorization::run_optimal_bst;

TEST(OptimalBst, UsesFrequenciesAndReconstructsTreeFromUnsortedKeys) {
    Dataset data;
    data.set_colonies({{"C", 8}, {"A", 1}, {"B", 1}});
    auto out = run_optimal_bst({data, {}});
    ASSERT_TRUE(out) << format_error(out.error());

    const json::Value metrics{out->metrics};
    EXPECT_DOUBLE_EQ(metrics.find("optimal_cost")->as_real(), 1.3);
    EXPECT_DOUBLE_EQ(metrics.find("balanced_cost")->as_real(), 1.9);
    EXPECT_NEAR(metrics.find("relative_improvement")->as_real(), 6.0 / 19.0, 1e-12);

    const auto& tree = *out->solution.find("tree");
    EXPECT_EQ(tree.find("colony")->as_string(), "C");
    EXPECT_TRUE(tree.find("right")->is_null());
    const auto& left = *tree.find("left");
    EXPECT_EQ(left.find("colony")->as_string(), "B");
    EXPECT_EQ(left.find("left")->find("colony")->as_string(), "A");
}

TEST(OptimalBst, LoadsColoniesFromCsv) {
    auto data = load_dataset({urban::test::fixtures_dir(), {}}, {InputKind::Colonies});
    ASSERT_TRUE(data) << format_error(data.error());
    auto out = run_optimal_bst({*data, {}});
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_EQ(out->input_size.n, 8u);
    EXPECT_GT(out->estimated_bytes, 0u);
    EXPECT_EQ(out->solution.find("tree")->find("colony")->as_string(), "Colonia Sintética C");
}

TEST(OptimalBst, ReturnsZeroImprovementForZeroFrequencies) {
    Dataset data;
    data.set_colonies({{"B", 0}, {"A", 0}, {"C", 0}});
    auto out = run_optimal_bst({data, {}});
    ASSERT_TRUE(out) << format_error(out.error());
    const json::Value metrics{out->metrics};
    EXPECT_DOUBLE_EQ(metrics.find("optimal_cost")->as_real(), 0.0);
    EXPECT_DOUBLE_EQ(metrics.find("balanced_cost")->as_real(), 0.0);
    EXPECT_DOUBLE_EQ(metrics.find("relative_improvement")->as_real(), 0.0);
    EXPECT_EQ(out->solution.find("tree")->find("colony")->as_string(), "B");
}

TEST(OptimalBst, KeepsVeryLargeFrequenciesFinite) {
    Dataset data;
    const double big = std::numeric_limits<double>::max();
    data.set_colonies({{"A", big}, {"B", big}});
    auto out = run_optimal_bst({data, {}});
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(out->solution.find("optimal_cost")->as_real(), 1.5);
    EXPECT_DOUBLE_EQ(out->solution.find("balanced_cost")->as_real(), 1.5);
}

TEST(OptimalBst, SingleColonyNeedsOneComparison) {
    Dataset data;
    data.set_colonies({{"A", 12.5}});
    auto out = run_optimal_bst({data, {}});
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(out->solution.find("optimal_cost")->as_real(), 1.0);
    EXPECT_DOUBLE_EQ(out->solution.find("balanced_cost")->as_real(), 1.0);
}

}  // namespace
