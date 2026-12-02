#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <utility>

#include "support/test_support.hpp"
#include "urban/modules/logistics.hpp"

namespace {

using namespace urban::core;
using urban::modules::logistics::run_tsp_branch_and_bound;

Dataset with_matrix(std::size_t n, double edge) {
    TspMatrix matrix;
    matrix.distances.assign(n * n, edge);
    for (std::size_t i = 0; i < n; ++i) {
        matrix.labels.push_back("P" + std::to_string(i));
        matrix.distances[i * n + i] = 0.0;
    }
    Dataset data;
    data.set_tsp_matrix(std::move(matrix));
    return data;
}

TEST(TspBranchAndBound, LoadsSyntheticFixtureAndFindsKnownOptimum) {
    auto data = load_dataset({urban::test::fixtures_dir(), {}}, {InputKind::TspMatrix});
    ASSERT_TRUE(data) << format_error(data.error());
    auto out = run_tsp_branch_and_bound({*data, {}});
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(out->solution.find("cost")->as_real(), 16119.0);
    EXPECT_EQ(out->input_size.n, 10u);
    EXPECT_EQ(out->input_size.m, 90u);
    EXPECT_GT(out->estimated_bytes, 0u);
    EXPECT_FALSE(out->summary.empty());
}

TEST(TspBranchAndBound, BeatsNearestNeighborOnDirectedMatrix) {
    constexpr std::size_t n = 10;
    Dataset data = with_matrix(n, 100.0);
    TspMatrix matrix = data.tsp_matrix();
    for (std::size_t i = 0; i < n; ++i) {
        matrix.distances[i * n + (i + 1) % n] = 2.5;
    }
    matrix.distances[2] = 1.0;  // Atajo 0 → 2 que deja el punto 1 atrás.
    data.set_tsp_matrix(std::move(matrix));
    auto out = run_tsp_branch_and_bound({data, {}});
    ASSERT_TRUE(out) << format_error(out.error());

    EXPECT_DOUBLE_EQ(out->solution.find("cost")->as_real(), 25.0);
    const auto& tour = out->solution.find("tour")->as_array();
    ASSERT_EQ(tour.size(), n + 1);
    for (std::size_t i = 0; i <= n; ++i) {
        EXPECT_EQ(tour[i].as_string(), data.tsp_matrix().labels[i % n]);
    }
    const json::Value metrics{out->metrics};
    EXPECT_GT(metrics.find("pruned_branches")->as_integer(), 0);
    EXPECT_GT(metrics.find("explored_nodes")->as_integer(), 1);
}

TEST(TspBranchAndBound, SupportsFifteenPointsAndZeroCostEdges) {
    auto out = run_tsp_branch_and_bound({with_matrix(15, 0.0), {}});
    ASSERT_TRUE(out) << format_error(out.error());
    EXPECT_DOUBLE_EQ(out->solution.find("cost")->as_real(), 0.0);
    EXPECT_EQ(out->solution.find("tour")->as_array().size(), 16u);
    const json::Value metrics{out->metrics};
    EXPECT_EQ(metrics.find("pruned_branches")->as_integer(), 1);
    EXPECT_EQ(metrics.find("explored_nodes")->as_integer(), 1);
}

TEST(TspBranchAndBound, RejectsSizesOutsideChallengeRange) {
    for (std::size_t size : {9u, 16u}) {
        auto out = run_tsp_branch_and_bound({with_matrix(size, 1.0), {}});
        ASSERT_FALSE(out);
        EXPECT_EQ(out.error().code, ErrorCode::InvalidArgument);
    }
}

}  // namespace
