#include "urban/core/timer.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace urban::core;

TEST(Timer, SummarizeOddCount) {
    const TimingStats stats = summarize({5.0, 1.0, 3.0});
    EXPECT_EQ(stats.repetitions, 3U);
    EXPECT_DOUBLE_EQ(stats.median_ms, 3.0);
    EXPECT_DOUBLE_EQ(stats.min_ms, 1.0);
    EXPECT_DOUBLE_EQ(stats.max_ms, 5.0);
    // Las muestras conservan el orden de ejecución.
    EXPECT_EQ(stats.samples_ms, (std::vector<double>{5.0, 1.0, 3.0}));
}

TEST(Timer, SummarizeEvenCountAveragesMiddle) {
    const TimingStats stats = summarize({4.0, 1.0, 2.0, 10.0}, 2);
    EXPECT_DOUBLE_EQ(stats.median_ms, 3.0);
    EXPECT_DOUBLE_EQ(stats.min_ms, 1.0);
    EXPECT_DOUBLE_EQ(stats.max_ms, 10.0);
    EXPECT_EQ(stats.warmup, 2U);
}

TEST(Timer, SummarizeSingleAndEmpty) {
    const TimingStats one = summarize({7.5});
    EXPECT_DOUBLE_EQ(one.median_ms, 7.5);
    EXPECT_DOUBLE_EQ(one.min_ms, 7.5);
    EXPECT_DOUBLE_EQ(one.max_ms, 7.5);

    const TimingStats none = summarize({});
    EXPECT_EQ(none.repetitions, 0U);
    EXPECT_DOUBLE_EQ(none.median_ms, 0.0);
}

TEST(Timer, MeasureRunsWarmupPlusRepetitions) {
    int calls = 0;
    auto stats = measure(5, 2, [&]() -> Status {
        ++calls;
        return Status::success();
    });
    ASSERT_TRUE(stats);
    EXPECT_EQ(calls, 7);
    EXPECT_EQ(stats->repetitions, 5U);
    EXPECT_EQ(stats->warmup, 2U);
    EXPECT_EQ(stats->samples_ms.size(), 5U);
    EXPECT_LE(stats->min_ms, stats->median_ms);
    EXPECT_LE(stats->median_ms, stats->max_ms);
    EXPECT_GE(stats->min_ms, 0.0);
}

TEST(Timer, MeasurePreparesBeforeEachRunOutsideTheClock) {
    std::string log;
    auto stats = measure(
        3, 2,
        [&]() -> Status {
            log += 'r';
            return Status::success();
        },
        [&] {
            log += 'p';
            // Si prepare quedara dentro del reloj, cada muestra mediría >= 20 ms.
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        });
    ASSERT_TRUE(stats);
    EXPECT_EQ(log, "prprprprpr");  // 2 de calentamiento + 3 medidas, prepare antes de cada una
    EXPECT_EQ(stats->samples_ms.size(), 3U);
    EXPECT_LT(stats->median_ms, 20.0);
}

TEST(Timer, MeasureStopsAtFirstError) {
    int calls = 0;
    auto stats = measure(10, 0, [&]() -> Status {
        ++calls;
        if (calls == 3) {
            return make_error(ErrorCode::AlgorithmError, "falla controlada");
        }
        return Status::success();
    });
    ASSERT_FALSE(stats);
    EXPECT_EQ(stats.error().code, ErrorCode::AlgorithmError);
    EXPECT_EQ(calls, 3);
}

TEST(Timer, MeasureRejectsInvalidRepetitions) {
    int calls = 0;
    const auto noop = [&]() -> Status {
        ++calls;
        return Status::success();
    };
    EXPECT_FALSE(measure(0, 0, noop));
    EXPECT_FALSE(measure(kMaxRepetitions + 1, 0, noop));
    EXPECT_FALSE(measure(1, kMaxRepetitions + 1, noop));
    EXPECT_EQ(calls, 0);
}

TEST(Timer, StopwatchIsMonotonic) {
    Stopwatch watch;
    const double first = watch.elapsed_ms();
    volatile double sink = 0.0;
    for (int i = 0; i < 100000; ++i) {
        sink = sink + static_cast<double>(i);
    }
    const double second = watch.elapsed_ms();
    EXPECT_GE(first, 0.0);
    EXPECT_GE(second, first);
    watch.restart();
    EXPECT_LE(watch.elapsed_ms(), second + 1000.0);
}

}  // namespace
