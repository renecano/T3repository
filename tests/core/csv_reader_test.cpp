#include "urban/core/csv.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "support/test_support.hpp"

namespace {

using urban::core::CsvOptions;
using urban::core::CsvReader;
using urban::core::CsvRow;
using urban::core::ErrorCode;
using urban::core::Expected;

Expected<CsvReader> reader_for(const std::string& text, CsvOptions options = {}) {
    return CsvReader::from_stream(std::make_unique<std::istringstream>(text), "mem.csv", options);
}

// Lee todas las filas; falla la prueba si hay error.
std::vector<CsvRow> read_all(CsvReader& reader) {
    std::vector<CsvRow> rows;
    CsvRow row;
    for (;;) {
        auto more = reader.next(row);
        EXPECT_TRUE(more.has_value()) << (more ? "" : more.error().message);
        if (!more || !*more) {
            break;
        }
        rows.push_back(row);
    }
    return rows;
}

// Error de la primera fila inválida.
urban::core::Error first_error(CsvReader& reader) {
    CsvRow row;
    for (;;) {
        auto more = reader.next(row);
        if (!more) {
            return more.error();
        }
        if (!*more) {
            ADD_FAILURE() << "se esperaba un error y el archivo terminó sin errores";
            return {};
        }
    }
}

TEST(CsvReader, ReadsHeaderAndRows) {
    auto reader = reader_for("a,b,c\n1,2,3\n4,5,6\n");
    ASSERT_TRUE(reader);
    EXPECT_EQ(reader->header(), (CsvRow{"a", "b", "c"}));
    const auto rows = read_all(*reader);
    ASSERT_EQ(rows.size(), 2U);
    EXPECT_EQ(rows[0], (CsvRow{"1", "2", "3"}));
    EXPECT_EQ(rows[1], (CsvRow{"4", "5", "6"}));
    EXPECT_EQ(reader->rows_read(), 2U);
}

TEST(CsvReader, HandlesCrLfLineEndings) {
    auto reader = reader_for("a,b\r\n1,2\r\n3,4\r\n");
    ASSERT_TRUE(reader);
    const auto rows = read_all(*reader);
    ASSERT_EQ(rows.size(), 2U);
    EXPECT_EQ(rows[1], (CsvRow{"3", "4"}));
    EXPECT_EQ(reader->header().back(), "b");  // sin '\r' residual
}

TEST(CsvReader, HandlesBareCrAndMixedLineEndings) {
    auto reader = reader_for("a,b\r1,2\n3,4\r\n5,6");
    ASSERT_TRUE(reader);
    const auto rows = read_all(*reader);
    ASSERT_EQ(rows.size(), 3U);
    EXPECT_EQ(rows[2], (CsvRow{"5", "6"}));
}

TEST(CsvReader, LastRowWithoutTrailingNewline) {
    auto reader = reader_for("a,b\n1,2");
    ASSERT_TRUE(reader);
    const auto rows = read_all(*reader);
    ASSERT_EQ(rows.size(), 1U);
    EXPECT_EQ(rows[0], (CsvRow{"1", "2"}));
}

TEST(CsvReader, SkipsUtf8Bom) {
    auto reader = reader_for("\xEF\xBB\xBFID,Nombre\n1,Estaci\xC3\xB3n\n");
    ASSERT_TRUE(reader);
    EXPECT_EQ(reader->header().front(), "ID");
    EXPECT_TRUE(reader->find_column("ID").has_value());
    const auto rows = read_all(*reader);
    ASSERT_EQ(rows.size(), 1U);
    EXPECT_EQ(rows[0][1], "Estaci\xC3\xB3n");
}

TEST(CsvReader, RejectsIncompleteBom) {
    auto reader = reader_for(
        "\xEF\xBB"
        "a,b\n");
    ASSERT_FALSE(reader);
    EXPECT_EQ(reader.error().code, ErrorCode::ParseError);
    EXPECT_EQ(reader.error().line, 1U);
}

TEST(CsvReader, QuotedFieldsWithDelimiterQuotesAndNewlines) {
    auto reader = reader_for(
        "id,texto\n"
        "1,\"hola, mundo\"\n"
        "2,\"dijo \"\"alto\"\"\"\n"
        "3,\"linea1\r\nlinea2\"\n"
        "4,\"\"\n"
        "5,fin\n");
    ASSERT_TRUE(reader);
    CsvRow row;
    ASSERT_TRUE(*reader->next(row));
    EXPECT_EQ(row[1], "hola, mundo");
    ASSERT_TRUE(*reader->next(row));
    EXPECT_EQ(row[1], "dijo \"alto\"");
    ASSERT_TRUE(*reader->next(row));
    EXPECT_EQ(row[1], "linea1\nlinea2");  // CRLF interno normalizado
    EXPECT_EQ(reader->row_line(), 4U);
    ASSERT_TRUE(*reader->next(row));
    EXPECT_EQ(row[1], "");
    EXPECT_EQ(reader->row_line(), 6U);  // la fila 3 ocupó dos líneas
    ASSERT_TRUE(*reader->next(row));
    EXPECT_EQ(row[1], "fin");
    EXPECT_EQ(reader->row_line(), 7U);
}

TEST(CsvReader, EmptyFieldsArePreserved) {
    auto reader = reader_for("a,b,c\n1,,3\n,,\n,2,\n");
    ASSERT_TRUE(reader);
    const auto rows = read_all(*reader);
    ASSERT_EQ(rows.size(), 3U);
    EXPECT_EQ(rows[0], (CsvRow{"1", "", "3"}));
    EXPECT_EQ(rows[1], (CsvRow{"", "", ""}));
    EXPECT_EQ(rows[2], (CsvRow{"", "2", ""}));
}

TEST(CsvReader, SkipsBlankLinesAndTracksLineNumbers) {
    auto reader = reader_for("a,b\n\n1,2\r\n\r\n\n3,4\n\n");
    ASSERT_TRUE(reader);
    CsvRow row;
    ASSERT_TRUE(*reader->next(row));
    EXPECT_EQ(reader->row_line(), 3U);
    ASSERT_TRUE(*reader->next(row));
    EXPECT_EQ(row, (CsvRow{"3", "4"}));
    EXPECT_EQ(reader->row_line(), 6U);
    auto end = reader->next(row);
    ASSERT_TRUE(end);
    EXPECT_FALSE(*end);
}

TEST(CsvReader, ColumnCountMismatchReportsLine) {
    auto reader = reader_for("a,b,c\n1,2,3\n4,5\n");
    ASSERT_TRUE(reader);
    const auto error = first_error(*reader);
    EXPECT_EQ(error.code, ErrorCode::ParseError);
    EXPECT_EQ(error.line, 3U);
    EXPECT_EQ(error.source, "mem.csv");
    EXPECT_NE(error.message.find("se esperaban 3"), std::string::npos);
}

TEST(CsvReader, UnterminatedQuoteIsAnError) {
    auto reader = reader_for("a,b\n1,\"abierto\n2,3\n");
    ASSERT_TRUE(reader);
    const auto error = first_error(*reader);
    EXPECT_EQ(error.code, ErrorCode::ParseError);
    EXPECT_EQ(error.line, 2U);
    EXPECT_NE(error.message.find("comillas sin cerrar"), std::string::npos);
}

TEST(CsvReader, QuoteInsideUnquotedFieldIsAnError) {
    auto reader = reader_for("a,b\n1,ab\"c\n");
    ASSERT_TRUE(reader);
    const auto error = first_error(*reader);
    EXPECT_EQ(error.code, ErrorCode::ParseError);
    EXPECT_EQ(error.line, 2U);
}

TEST(CsvReader, TextAfterClosingQuoteIsAnError) {
    auto reader = reader_for("a,b\n1,\"ab\"c\n");
    ASSERT_TRUE(reader);
    const auto error = first_error(*reader);
    EXPECT_EQ(error.code, ErrorCode::ParseError);
    EXPECT_NE(error.message.find("después de la comilla"), std::string::npos);
}

TEST(CsvReader, EmptyInputHasNoHeader) {
    for (const std::string text : {"", "\n\n", "\xEF\xBB\xBF"}) {
        auto reader = reader_for(text);
        ASSERT_FALSE(reader) << "entrada: '" << text << "'";
        EXPECT_EQ(reader.error().code, ErrorCode::ParseError);
        EXPECT_NE(reader.error().message.find("encabezado"), std::string::npos);
    }
}

TEST(CsvReader, HeaderOnlyHasNoRows) {
    auto reader = reader_for("a,b\n");
    ASSERT_TRUE(reader);
    CsvRow row;
    auto more = reader->next(row);
    ASSERT_TRUE(more);
    EXPECT_FALSE(*more);
    EXPECT_EQ(reader->rows_read(), 0U);
}

TEST(CsvReader, RejectsDuplicateAndEmptyHeaderNames) {
    auto duplicate = reader_for("a,b,a\n");
    ASSERT_FALSE(duplicate);
    EXPECT_NE(duplicate.error().message.find("duplicada"), std::string::npos);

    auto empty = reader_for("a,,c\n");
    ASSERT_FALSE(empty);
    EXPECT_NE(empty.error().message.find("sin nombre"), std::string::npos);
}

TEST(CsvReader, TrimsHeaderNamesAndFindsColumns) {
    auto reader = reader_for(" ID , Nombre\t\n1,x\n");
    ASSERT_TRUE(reader);
    EXPECT_EQ(reader->header(), (CsvRow{"ID", "Nombre"}));
    EXPECT_EQ(reader->find_column("Nombre"), 1U);
    EXPECT_FALSE(reader->find_column("nombre").has_value());  // sensible a mayúsculas
}

TEST(CsvReader, EnforcesMaxRecordBytes) {
    CsvOptions options;
    options.max_record_bytes = 16;
    auto reader = reader_for("a\n" + std::string(64, 'x') + "\n", options);
    ASSERT_TRUE(reader);
    const auto error = first_error(*reader);
    EXPECT_EQ(error.code, ErrorCode::ParseError);
    EXPECT_NE(error.message.find("excede"), std::string::npos);
}

TEST(CsvReader, SupportsCustomDelimiter) {
    CsvOptions options;
    options.delimiter = ';';
    auto reader = reader_for("a;b\n1,5;\"x;y\"\n", options);
    ASSERT_TRUE(reader);
    const auto rows = read_all(*reader);
    ASSERT_EQ(rows.size(), 1U);
    EXPECT_EQ(rows[0], (CsvRow{"1,5", "x;y"}));
}

TEST(CsvReader, RejectsInvalidDelimiter) {
    CsvOptions options;
    options.delimiter = '"';
    auto reader = reader_for("a\n", options);
    ASSERT_FALSE(reader);
    EXPECT_EQ(reader.error().code, ErrorCode::InvalidArgument);
}

TEST(CsvReader, OpenReportsMissingFileAndDirectory) {
    urban::test::TempDir dir;
    auto missing = CsvReader::open(dir.path() / "no_existe.csv");
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, ErrorCode::FileNotFound);

    auto directory = CsvReader::open(dir.path());
    ASSERT_FALSE(directory);
    EXPECT_EQ(directory.error().code, ErrorCode::IoError);
}

TEST(CsvReader, OpenReadsProfessorSampleWithCrLfAndUtf8) {
    auto reader = CsvReader::open(urban::test::sample_dir() / "nodos.csv");
    ASSERT_TRUE(reader) << reader.error().message;
    EXPECT_EQ(reader->header(), (CsvRow{"ID", "Latitud", "Longitud", "Nombre"}));
    const auto rows = read_all(*reader);
    ASSERT_EQ(rows.size(), 15U);
    EXPECT_EQ(rows[8][3], "Estaci\xC3\xB3n de Bomberos Sur");
    EXPECT_EQ(rows[14][3], "Museo de Bellas Artes");  // sin '\r' residual
}

TEST(CsvReader, StreamsManyRowsWithConstantRowBuffer) {
    std::string text = "id,valor\n";
    constexpr int kRows = 50000;
    for (int i = 0; i < kRows; ++i) {
        text += std::to_string(i) + ',' + std::to_string(i * 2) + "\r\n";
    }
    auto reader = reader_for(text);
    ASSERT_TRUE(reader);
    CsvRow row;
    int count = 0;
    while (*reader->next(row)) {
        ASSERT_EQ(row[0], std::to_string(count));
        ++count;
    }
    EXPECT_EQ(count, kRows);
    // Tras EOF, row_line() y la fila conservan el último registro leído.
    EXPECT_EQ(reader->row_line(), static_cast<std::size_t>(kRows) + 1);
    EXPECT_EQ(row[0], std::to_string(kRows - 1));
}

}  // namespace
