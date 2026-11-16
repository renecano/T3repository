#include "urban/core/errors.hpp"

#include <gtest/gtest.h>

#include <iterator>
#include <set>
#include <string>
#include <variant>

namespace {

using namespace urban::core;

TEST(Errors, FormatIncludesSourceLineAndCode) {
    EXPECT_EQ(format_error(make_error(ErrorCode::ValidationError, "dato malo", "calles.csv", 12)),
              "calles.csv:12: dato malo [validation_error]");
    EXPECT_EQ(format_error(make_error(ErrorCode::IoError, "sin línea", "x.csv")),
              "x.csv: sin línea [io_error]");
    EXPECT_EQ(format_error(make_error(ErrorCode::InvalidArgument, "solo mensaje")),
              "solo mensaje [invalid_argument]");
}

TEST(Errors, EveryCodeHasDistinctNamesAndLabels) {
    const ErrorCode codes[] = {ErrorCode::InvalidArgument, ErrorCode::UnknownAlgorithm,
                               ErrorCode::FileNotFound,    ErrorCode::IoError,
                               ErrorCode::ParseError,      ErrorCode::ValidationError,
                               ErrorCode::NotImplemented,  ErrorCode::AlgorithmError,
                               ErrorCode::OutputError,     ErrorCode::Internal};
    std::set<std::string> names;
    std::set<std::string> labels;
    for (const ErrorCode code : codes) {
        names.insert(to_string(code));
        labels.insert(user_label(code));
    }
    EXPECT_EQ(names.size(), std::size(codes));
    EXPECT_EQ(labels.size(), std::size(codes));
    EXPECT_STREQ(to_string(ErrorCode::NotImplemented), "not_implemented");
    EXPECT_STREQ(user_label(ErrorCode::NotImplemented), "no implementado");
}

TEST(Errors, ExpectedHoldsValueOrError) {
    Expected<int> value(42);
    ASSERT_TRUE(value);
    EXPECT_EQ(*value, 42);
    EXPECT_EQ(value.value(), 42);

    Expected<int> error(make_error(ErrorCode::ParseError, "x"));
    ASSERT_FALSE(error);
    EXPECT_EQ(error.error().code, ErrorCode::ParseError);
    EXPECT_THROW((void)error.value(), std::bad_variant_access);

    Expected<std::string> text(std::string("hola"));
    EXPECT_EQ(text->size(), 4U);
    const std::string moved = std::move(text).value();
    EXPECT_EQ(moved, "hola");
}

TEST(Errors, StatusSuccessAndFailure) {
    const Status ok = Status::success();
    EXPECT_TRUE(ok);
    EXPECT_TRUE(ok.ok());
    const Status failed = make_error(ErrorCode::OutputError, "y");
    EXPECT_FALSE(failed);
    EXPECT_EQ(failed.error().code, ErrorCode::OutputError);
}

}  // namespace
