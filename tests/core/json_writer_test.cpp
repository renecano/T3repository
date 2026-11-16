#include "urban/core/json_writer.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace {

namespace json = urban::core::json;
using json::JsonWriter;

TEST(JsonWriter, CompactObjectAndArray) {
    std::ostringstream out;
    JsonWriter writer(out, 0);
    writer.begin_object()
        .key("a")
        .integer(1)
        .key("b")
        .begin_array()
        .boolean(true)
        .null()
        .string("x")
        .end_array()
        .key("c")
        .number(2.5)
        .end_object();
    EXPECT_EQ(out.str(), R"({"a":1,"b":[true,null,"x"],"c":2.5})");
    EXPECT_TRUE(writer.complete());
}

TEST(JsonWriter, PrettyPrintFormat) {
    const json::Value value =
        json::object({{"n", 15}, {"path", json::array({1, 2})}, {"empty", json::object()}});
    EXPECT_EQ(json::to_string(value, 2),
              "{\n"
              "  \"n\": 15,\n"
              "  \"path\": [\n"
              "    1,\n"
              "    2\n"
              "  ],\n"
              "  \"empty\": {}\n"
              "}");
}

TEST(JsonWriter, EmptyContainers) {
    EXPECT_EQ(json::to_string(json::array(), 2), "[]");
    EXPECT_EQ(json::to_string(json::object(), 0), "{}");
}

TEST(JsonWriter, EscapesSpecialCharacters) {
    EXPECT_EQ(json::escape("comillas \" y \\ barra"), "comillas \\\" y \\\\ barra");
    EXPECT_EQ(json::escape("a\nb\tc\rd\be\ff"), "a\\nb\\tc\\rd\\be\\ff");
    EXPECT_EQ(json::escape(std::string("\x01\x1f", 2)), "\\u0001\\u001f");
    EXPECT_EQ(json::escape(std::string("nul\0x", 5)), "nul\\u0000x");
    EXPECT_EQ(json::escape("/"), "/");
}

TEST(JsonWriter, KeepsValidUtf8AndReplacesInvalidBytes) {
    EXPECT_EQ(json::escape("Estaci\xC3\xB3n \xF0\x9F\x9A\x92"), "Estaci\xC3\xB3n \xF0\x9F\x9A\x92");
    EXPECT_EQ(json::escape("Estaci\xF3n"), "Estaci\\ufffdn");  // Latin-1 -> U+FFFD
    EXPECT_EQ(json::escape("\xC3"), "\\ufffd");
}

TEST(JsonWriter, IntegerLimits) {
    EXPECT_EQ(json::to_string(json::Value(std::numeric_limits<std::int64_t>::max()), 0),
              "9223372036854775807");
    EXPECT_EQ(json::to_string(json::Value(std::numeric_limits<std::int64_t>::min()), 0),
              "-9223372036854775808");
    // size_t mayor que INT64_MAX se guarda como real para no desbordar.
    const json::Value huge(std::numeric_limits<std::uint64_t>::max());
    EXPECT_EQ(huge.type(), json::Value::Type::Real);
}

TEST(JsonWriter, RealNumbersRoundTripAndNonFiniteAreNull) {
    EXPECT_EQ(json::format_number(0.1), "0.1");
    EXPECT_EQ(json::format_number(250.0), "250");
    EXPECT_EQ(json::format_number(-99.6569), "-99.6569");
    EXPECT_EQ(json::format_number(1e300), "1e+300");
    EXPECT_EQ(json::format_number(std::nan("")), "null");
    EXPECT_EQ(json::format_number(std::numeric_limits<double>::infinity()), "null");
    EXPECT_EQ(json::to_string(json::Value(-std::numeric_limits<double>::infinity()), 0), "null");
}

TEST(JsonWriter, MisuseThrowsLogicError) {
    {
        std::ostringstream out;
        JsonWriter writer(out);
        writer.begin_object();
        EXPECT_THROW(writer.integer(1), std::logic_error);  // valor sin clave
    }
    {
        std::ostringstream out;
        JsonWriter writer(out);
        writer.begin_array();
        EXPECT_THROW(writer.key("x"), std::logic_error);  // clave dentro de arreglo
    }
    {
        std::ostringstream out;
        JsonWriter writer(out);
        writer.begin_array();
        EXPECT_THROW(writer.end_object(), std::logic_error);  // cierre equivocado
    }
    {
        std::ostringstream out;
        JsonWriter writer(out);
        writer.integer(1);
        EXPECT_THROW(writer.integer(2), std::logic_error);  // dos raíces
    }
    {
        std::ostringstream out;
        JsonWriter writer(out);
        writer.begin_object().key("a");
        EXPECT_THROW(writer.end_object(), std::logic_error);  // clave sin valor
        EXPECT_FALSE(writer.complete());
    }
    {
        std::ostringstream out;
        JsonWriter writer(out);
        writer.begin_object().key("a");
        EXPECT_THROW(writer.key("b"), std::logic_error);  // dos claves seguidas
    }
}

TEST(JsonValue, ObjectPreservesInsertionOrderAndReplaces) {
    json::Value value = json::object();
    value.set("z", 1);
    value.set("a", 2);
    value.set("z", 3);
    EXPECT_EQ(json::to_string(value, 0), R"({"z":3,"a":2})");
    ASSERT_NE(value.find("a"), nullptr);
    EXPECT_EQ(value.find("a")->as_integer(), 2);
    EXPECT_EQ(value.find("missing"), nullptr);
}

TEST(JsonValue, TypesAndAccessors) {
    EXPECT_TRUE(json::Value().is_null());
    EXPECT_EQ(json::Value(true).type(), json::Value::Type::Bool);
    EXPECT_EQ(json::Value(7).type(), json::Value::Type::Integer);
    EXPECT_EQ(json::Value(std::size_t{7}).as_integer(), 7);
    EXPECT_EQ(json::Value(1.5f).type(), json::Value::Type::Real);
    EXPECT_EQ(json::Value("txt").as_string(), "txt");
    json::Value list = json::array();
    list.push_back("a");
    list.push_back(json::object({{"k", nullptr}}));
    EXPECT_EQ(json::to_string(list, 0), R"(["a",{"k":null}])");
    EXPECT_THROW((void)json::Value(1).as_string(), std::bad_variant_access);
}

TEST(JsonValue, NestedStructureSerializesThroughWriter) {
    const json::Value solution = json::object({
        {"distance_m", 1450.5},
        {"path", json::array({1, 3, 4, 5})},
        {"names", json::array({"Palacio", "Estaci\xC3\xB3n \"Sur\""})},
        {"reachable", true},
    });
    EXPECT_EQ(json::to_string(solution, 0),
              R"({"distance_m":1450.5,"path":[1,3,4,5],"names":["Palacio","Estación \"Sur\""],)"
              R"("reachable":true})");
}

}  // namespace
