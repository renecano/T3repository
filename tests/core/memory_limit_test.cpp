#include "urban/core/memory_limit.hpp"

#include <gtest/gtest.h>

#include <string>

#include "support/test_support.hpp"

namespace {

using namespace urban::core;
using urban::test::contains;

constexpr std::uint64_t kRam = 8000;  // RAM simulada para las pruebas del plan

Expected<MemoryLimit> plan(std::optional<std::uint64_t> flag, std::optional<std::string> env,
                           bool sanitizers = false, bool supported = true,
                           std::uint64_t physical = kRam) {
    return plan_memory_limit(MemoryLimitRequest{flag, env}, physical, sanitizers, supported);
}

TEST(MemoryLimit, ParsesMegabytes) {
    EXPECT_EQ(parse_memory_limit_mb("0"), 0U);
    EXPECT_EQ(parse_memory_limit_mb("64"), 64U);
    EXPECT_EQ(parse_memory_limit_mb(" 2048 "), 2048U);
    EXPECT_EQ(parse_memory_limit_mb(std::to_string(kMaxMemoryLimitMb)), kMaxMemoryLimitMb);
    for (const char* bad :
         {"", "-1", "63", "1", "abc", "1.5", "2048MB", "1073741825" /* > kMaxMemoryLimitMb */}) {
        EXPECT_FALSE(parse_memory_limit_mb(bad).has_value()) << "'" << bad << "'";
    }
}

TEST(MemoryLimit, DefaultIsPercentOfPhysicalRam) {
    auto p = plan(std::nullopt, std::nullopt);
    ASSERT_TRUE(p) << p.error().message;
    EXPECT_TRUE(p->active);
    EXPECT_EQ(p->source, MemoryLimitSource::Default);
    EXPECT_EQ(p->limit_mb, kRam * kDefaultMemoryPercent / 100);
    EXPECT_EQ(p->physical_mb, kRam);
}

TEST(MemoryLimit, FlagBeatsEnvironmentAndEnvironmentBeatsDefault) {
    auto flag = plan(512, std::string("1024"));
    ASSERT_TRUE(flag);
    EXPECT_EQ(flag->source, MemoryLimitSource::Flag);
    EXPECT_EQ(flag->limit_mb, 512U);

    auto env = plan(std::nullopt, std::string("1024"));
    ASSERT_TRUE(env);
    EXPECT_EQ(env->source, MemoryLimitSource::Environment);
    EXPECT_EQ(env->limit_mb, 1024U);
    EXPECT_TRUE(env->active);
}

TEST(MemoryLimit, ZeroDisablesTheLimit) {
    auto flag = plan(0, std::nullopt);
    ASSERT_TRUE(flag);
    EXPECT_FALSE(flag->active);
    EXPECT_EQ(flag->source, MemoryLimitSource::Disabled);

    auto env = plan(std::nullopt, std::string("0"));
    ASSERT_TRUE(env);
    EXPECT_FALSE(env->active);
    EXPECT_EQ(env->source, MemoryLimitSource::Disabled);
}

TEST(MemoryLimit, InvalidEnvironmentIsAnErrorEvenIfTheFlagWins) {
    for (const char* bad : {"abc", "10", "-5", ""}) {
        auto p = plan(512, std::string(bad));
        ASSERT_FALSE(p) << bad;
        EXPECT_EQ(p.error().code, ErrorCode::InvalidArgument);
        EXPECT_TRUE(contains(p.error().message, kMemoryLimitEnvVar));
    }
}

TEST(MemoryLimit, SanitizersDisableTheLimitAlways) {
    auto p = plan(512, std::nullopt, /*sanitizers=*/true);
    ASSERT_TRUE(p);
    EXPECT_FALSE(p->active);
    EXPECT_EQ(p->source, MemoryLimitSource::Sanitizers);
    EXPECT_EQ(p->limit_mb, 0U);
}

TEST(MemoryLimit, UnsupportedPlatformAndUnknownRam) {
    auto unsupported = plan(std::nullopt, std::nullopt, false, /*supported=*/false);
    ASSERT_TRUE(unsupported);
    EXPECT_FALSE(unsupported->active);
    EXPECT_EQ(unsupported->source, MemoryLimitSource::Unsupported);

    auto unknown = plan(std::nullopt, std::nullopt, false, true, /*physical=*/0);
    ASSERT_TRUE(unknown);
    EXPECT_FALSE(unknown->active);
    EXPECT_EQ(unknown->source, MemoryLimitSource::Unavailable);

    // Con la RAM desconocida, un tope explícito sí se respeta.
    auto explicit_limit = plan(512, std::nullopt, false, true, 0);
    ASSERT_TRUE(explicit_limit);
    EXPECT_TRUE(explicit_limit->active);
}

TEST(MemoryLimit, DescribeMentionsLimitAndSource) {
    auto def = plan(std::nullopt, std::nullopt);
    EXPECT_EQ(describe(*def), "6000 MB (75 % de 8000 MB de RAM)");
    EXPECT_EQ(describe(*plan(512, std::nullopt)), "512 MB (--max-memory-mb)");
    EXPECT_EQ(describe(*plan(std::nullopt, std::string("300"))), "300 MB (URBAN_OS_MAX_MEMORY_MB)");
    EXPECT_EQ(describe(*plan(0, std::nullopt)), "sin tope (desactivado con 0)");
    EXPECT_TRUE(contains(describe(*plan(512, std::nullopt, true)), "sanitizers"));
    EXPECT_TRUE(contains(describe(*plan(512, std::nullopt, false, false)), "no soportado"));
}

TEST(MemoryLimit, SourceNamesAreStableAndDistinct) {
    EXPECT_STREQ(to_string(MemoryLimitSource::Default), "default");
    EXPECT_STREQ(to_string(MemoryLimitSource::Flag), "flag");
    EXPECT_STREQ(to_string(MemoryLimitSource::Environment), "env");
    EXPECT_STREQ(to_string(MemoryLimitSource::Disabled), "disabled");
    EXPECT_STREQ(to_string(MemoryLimitSource::Sanitizers), "sanitizers");
    EXPECT_STREQ(to_string(MemoryLimitSource::Unsupported), "unsupported");
    EXPECT_STREQ(to_string(MemoryLimitSource::Unavailable), "unavailable");
    EXPECT_STREQ(to_string(MemoryLimitSource::NotApplied), "not_applied");
}

TEST(MemoryLimit, PlatformQueries) {
    if (memory_limit_supported()) {
        EXPECT_GT(physical_memory_mb(), 0U);
    }
    // El proceso de pruebas nunca aplica el tope (run_app sin apply_process_limits).
    EXPECT_EQ(current_memory_limit().source, MemoryLimitSource::NotApplied);
    EXPECT_FALSE(current_memory_limit().active);
}

}  // namespace
