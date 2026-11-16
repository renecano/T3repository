#include "urban/core/platform.hpp"

#include <gtest/gtest.h>

#include <chrono>

namespace {

using namespace urban::core;
using std::chrono::milliseconds;
using std::chrono::system_clock;

system_clock::time_point at_ms(long long ms) {
    return system_clock::time_point(milliseconds(ms));
}

TEST(Platform, FormatsUtcTimestamps) {
    EXPECT_EQ(format_utc(at_ms(0)).iso8601, "1970-01-01T00:00:00.000Z");
    EXPECT_EQ(format_utc(at_ms(946684800000)).iso8601, "2000-01-01T00:00:00.000Z");
    EXPECT_EQ(format_utc(at_ms(1709251199999)).iso8601, "2024-02-29T23:59:59.999Z");  // bisiesto
    const UtcTimestamp stamp = format_utc(at_ms(1794862387123));
    EXPECT_EQ(stamp.iso8601, "2026-11-16T20:53:07.123Z");
    EXPECT_EQ(stamp.compact, "20261116T205307123Z");
}

TEST(Platform, FormatsTimesBeforeEpoch) {
    EXPECT_EQ(format_utc(at_ms(-1)).iso8601, "1969-12-31T23:59:59.999Z");
}

TEST(Platform, NowLooksLikeIso8601) {
    const UtcTimestamp now = utc_now();
    ASSERT_EQ(now.iso8601.size(), 24U);
    EXPECT_EQ(now.iso8601[10], 'T');
    EXPECT_EQ(now.iso8601.back(), 'Z');
    EXPECT_EQ(now.compact.size(), 19U);
}

TEST(Platform, Utf8PathsRoundTrip) {
    const std::string text = "datos/Ren\xC3\xA9/colonias \xC3\xB1.csv";
    EXPECT_EQ(path_to_utf8(path_from_utf8(text)), text);
}

TEST(Platform, BuildInfoIsPopulated) {
    const BuildInfo& info = build_info();
    EXPECT_FALSE(info.version.empty());
    EXPECT_FALSE(info.build_type.empty());
    EXPECT_FALSE(info.compiler.empty());
    EXPECT_FALSE(info.platform.empty());
}

}  // namespace
