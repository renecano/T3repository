#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "support/test_support.hpp"
#include "urban/modules/logistics.hpp"

namespace {

using namespace urban::core;
using urban::modules::logistics::run_knapsack_01;

Expected<AlgorithmOutput> run(const Dataset& data, const char* capacity) {
    ParamMap params;
    params.set("capacity", capacity);
    return run_knapsack_01({data, params});
}

TEST(Knapsack01, LoadsSyntheticFixtureAndReconstructsOptimum) {
    auto data = load_dataset({urban::test::fixtures_dir(), {}}, {InputKind::Supplies});
    ASSERT_TRUE(data) << format_error(data.error());
    auto out = run(*data, "50");
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_DOUBLE_EQ(out->solution.find("max_value")->as_real(), 225.0);
    EXPECT_EQ(out->solution.find("used_weight_kg")->as_integer(), 49);
    const auto& ids = out->solution.find("selected_ids")->as_array();
    const std::vector<std::string> expected{"S01", "S02", "S03", "S05", "S06", "S08"};
    ASSERT_EQ(ids.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(ids[i].as_string(), expected[i]);
    }
    EXPECT_EQ(out->input_size.n, 8u);
    EXPECT_EQ(out->input_size.m, 50u);
    EXPECT_GE(out->estimated_bytes, 9u * 51u * sizeof(double));
    EXPECT_FALSE(out->summary.empty());
}

TEST(Knapsack01, UsesEachSupplyAtMostOnceAndPreservesFractionalValues) {
    Dataset data;
    data.set_supplies({{"A", "", 2, 1.25}, {"B", "", 4, 1.5}, {"C", "", 7, 100.0}});
    auto out = run(data, "6");
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_DOUBLE_EQ(out->solution.find("max_value")->as_real(), 2.75);
    EXPECT_EQ(out->solution.find("used_weight_kg")->as_integer(), 6);
    const auto& ids = out->solution.find("selected_ids")->as_array();
    ASSERT_EQ(ids.size(), 2u);
    EXPECT_EQ(ids[0].as_string(), "A");
    EXPECT_EQ(ids[1].as_string(), "B");
}

TEST(Knapsack01, LeavesOutLaterSupplyOnTie) {
    Dataset data;
    data.set_supplies({{"A", "", 2, 2.0}, {"B", "", 1, 2.0}});
    auto out = run(data, "2");
    ASSERT_TRUE(out) << format_error(out.error());

    const auto& ids = out->solution.find("selected_ids")->as_array();
    ASSERT_EQ(ids.size(), 1u);
    EXPECT_EQ(ids.front().as_string(), "A");
}

TEST(Knapsack01, ReturnsEmptySelectionWhenNothingFits) {
    Dataset data;
    data.set_supplies({{"A", "", 2, 1.0}});
    auto out = run(data, "1");
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_DOUBLE_EQ(out->solution.find("max_value")->as_real(), 0.0);
    EXPECT_EQ(out->solution.find("used_weight_kg")->as_integer(), 0);
    EXPECT_TRUE(out->solution.find("selected_ids")->as_array().empty());
}

TEST(Knapsack01, ValidatesCapacityAndChecksTableSizeBeforeAllocating) {
    Dataset data;
    data.set_supplies({{"A", "", 2, 1.0}});
    for (const char* capacity : {"0", "-1"}) {
        auto out = run(data, capacity);
        ASSERT_FALSE(out);
        EXPECT_EQ(out.error().code, ErrorCode::InvalidArgument);
    }
    auto out = run(data, "9223372036854775807");
    ASSERT_FALSE(out);
    EXPECT_EQ(out.error().code, ErrorCode::OutOfMemory);
}

}  // namespace
