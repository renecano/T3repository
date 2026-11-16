#include "urban/core/text.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>

namespace {

using namespace urban::core;

TEST(Text, TrimRemovesAsciiWhitespace) {
    EXPECT_EQ(trim("  a b \t\r\n"), "a b");
    EXPECT_EQ(trim(""), "");
    EXPECT_EQ(trim(" \t "), "");
    EXPECT_EQ(trim("x"), "x");
}

TEST(Text, ParseInt64AcceptsValidIntegers) {
    EXPECT_EQ(parse_int64("0"), 0);
    EXPECT_EQ(parse_int64("42"), 42);
    EXPECT_EQ(parse_int64("-7"), -7);
    EXPECT_EQ(parse_int64("+15"), 15);
    EXPECT_EQ(parse_int64("  12  "), 12);
    EXPECT_EQ(parse_int64("9223372036854775807"), std::numeric_limits<std::int64_t>::max());
    EXPECT_EQ(parse_int64("-9223372036854775808"), std::numeric_limits<std::int64_t>::min());
}

TEST(Text, ParseInt64RejectsInvalidText) {
    for (const char* text : {"", " ", "1.0", "1e3", "abc", "12a", "1 2", "+-1", "--1", "+",
                             "9223372036854775808", "0x10"}) {
        EXPECT_FALSE(parse_int64(text).has_value()) << "'" << text << "'";
    }
}

TEST(Text, ParseDoubleAcceptsDecimalAndScientific) {
    EXPECT_DOUBLE_EQ(*parse_double("19.2925"), 19.2925);
    EXPECT_DOUBLE_EQ(*parse_double("-99.6569"), -99.6569);
    EXPECT_DOUBLE_EQ(*parse_double("+2.5"), 2.5);
    EXPECT_DOUBLE_EQ(*parse_double("1e3"), 1000.0);
    EXPECT_DOUBLE_EQ(*parse_double(" 250 "), 250.0);
    EXPECT_DOUBLE_EQ(*parse_double(".5"), 0.5);
}

TEST(Text, ParseDoubleRejectsNonFiniteAndLocaleFormats) {
    for (const char* text :
         {"", "1,5", "nan", "NaN", "inf", "-inf", "1e999", "0x1p3", "abc", "1.2.3", "+-1"}) {
        EXPECT_FALSE(parse_double(text).has_value()) << "'" << text << "'";
    }
}

TEST(Text, ParseBool) {
    EXPECT_EQ(parse_bool("True"), true);
    EXPECT_EQ(parse_bool("TRUE"), true);
    EXPECT_EQ(parse_bool("1"), true);
    EXPECT_EQ(parse_bool(" false "), false);
    EXPECT_EQ(parse_bool("0"), false);
    EXPECT_FALSE(parse_bool("si").has_value());
    EXPECT_FALSE(parse_bool("").has_value());
    EXPECT_FALSE(parse_bool("yes").has_value());
}

TEST(Text, Utf8ValidSequences) {
    EXPECT_TRUE(is_valid_utf8(""));
    EXPECT_TRUE(is_valid_utf8("Toluca"));
    EXPECT_TRUE(is_valid_utf8("Estaci\xC3\xB3n Ju\xC3\xA1rez \xC3\xB1"));
    EXPECT_TRUE(is_valid_utf8("\xE2\x80\x93"));      // guion largo (3 bytes)
    EXPECT_TRUE(is_valid_utf8("\xF0\x9F\x9A\x92"));  // emoji (4 bytes)
    EXPECT_TRUE(is_valid_utf8("\xF4\x8F\xBF\xBF"));  // U+10FFFF
    EXPECT_EQ(utf8_sequence_length("\xC3\xB3", 0), 2U);
}

TEST(Text, Utf8InvalidSequences) {
    EXPECT_FALSE(is_valid_utf8("\x80"));              // continuación suelta
    EXPECT_FALSE(is_valid_utf8("\xC0\x80"));          // sobrelarga
    EXPECT_FALSE(is_valid_utf8("\xE0\x80\x80"));      // sobrelarga de 3 bytes
    EXPECT_FALSE(is_valid_utf8("\xED\xA0\x80"));      // sustituto
    EXPECT_FALSE(is_valid_utf8("\xF4\x90\x80\x80"));  // > U+10FFFF
    EXPECT_FALSE(is_valid_utf8("\xC3"));              // truncada
    EXPECT_FALSE(is_valid_utf8("Estaci\xF3n"));       // Latin-1
    EXPECT_EQ(utf8_sequence_length("abc", 5), 0U);
}

TEST(Text, CsvEscape) {
    EXPECT_EQ(csv_escape("simple"), "simple");
    EXPECT_EQ(csv_escape(""), "");
    EXPECT_EQ(csv_escape("a,b"), "\"a,b\"");
    EXPECT_EQ(csv_escape("dijo \"hola\""), "\"dijo \"\"hola\"\"\"");
    EXPECT_EQ(csv_escape("l1\nl2"), "\"l1\nl2\"");
    EXPECT_EQ(csv_escape(" borde"), "\" borde\"");
    EXPECT_EQ(csv_escape("a;b", ';'), "\"a;b\"");
    EXPECT_EQ(csv_escape("a,b", ';'), "a,b");
}

}  // namespace
