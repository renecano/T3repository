#include "urban/core/csv.hpp"

#include <fstream>
#include <set>
#include <system_error>
#include <utility>

#include "urban/core/platform.hpp"
#include "urban/core/text.hpp"

namespace urban::core {

namespace {

using Traits = std::char_traits<char>;

}  // namespace

CsvReader::CsvReader(std::unique_ptr<std::istream> stream, std::string source_name,
                     CsvOptions options)
    : stream_(std::move(stream)),
      buffer_(stream_ ? stream_->rdbuf() : nullptr),
      source_(std::move(source_name)),
      options_(options) {}

Expected<CsvReader> CsvReader::open(const std::filesystem::path& path, CsvOptions options) {
    const std::string display = path_to_utf8(path);
    std::error_code ec;
    const auto status = std::filesystem::status(path, ec);
    if (ec || !std::filesystem::exists(status)) {
        return make_error(ErrorCode::FileNotFound, "no existe el archivo", display);
    }
    if (std::filesystem::is_directory(status)) {
        return make_error(ErrorCode::IoError, "se esperaba un archivo y es un directorio", display);
    }
    auto file = std::make_unique<std::ifstream>(path, std::ios::in | std::ios::binary);
    if (!file->is_open()) {
        return make_error(ErrorCode::IoError, "no se pudo abrir el archivo (¿permisos?)", display);
    }
    return from_stream(std::move(file), display, options);
}

Expected<CsvReader> CsvReader::from_stream(std::unique_ptr<std::istream> stream,
                                           std::string source_name, CsvOptions options) {
    if (!stream || stream->rdbuf() == nullptr) {
        return make_error(ErrorCode::IoError, "flujo de entrada inválido", source_name);
    }
    if (options.delimiter == '"' || options.delimiter == '\r' || options.delimiter == '\n') {
        return make_error(ErrorCode::InvalidArgument, "delimitador CSV inválido", source_name);
    }
    CsvReader reader(std::move(stream), std::move(source_name), options);
    if (Status st = reader.skip_bom(); !st) {
        return st.error();
    }
    if (Status st = reader.read_header(); !st) {
        return st.error();
    }
    return Expected<CsvReader>(std::move(reader));
}

Status CsvReader::skip_bom() {
    if (buffer_->sgetc() != 0xEF) {
        return Status::success();
    }
    buffer_->sbumpc();
    const int second = buffer_->sbumpc();
    const int third = buffer_->sbumpc();
    if (second != 0xBB || third != 0xBF) {
        return parse_error("inicio de archivo inválido: BOM UTF-8 incompleto", 1);
    }
    return Status::success();
}

Status CsvReader::read_header() {
    auto read = read_record(header_);
    if (!read) {
        return read.error();
    }
    if (!read.value()) {
        return parse_error("archivo vacío: falta el encabezado", 1);
    }
    std::set<std::string> seen;
    for (std::size_t i = 0; i < header_.size(); ++i) {
        header_[i] = std::string(trim(header_[i]));
        if (header_[i].empty()) {
            return parse_error("el encabezado tiene una columna sin nombre (columna " +
                                   std::to_string(i + 1) + ")",
                               record_line_);
        }
        if (!seen.insert(header_[i]).second) {
            return parse_error("columna duplicada en el encabezado: '" + header_[i] + "'",
                               record_line_);
        }
    }
    return Status::success();
}

std::optional<std::size_t> CsvReader::find_column(std::string_view name) const noexcept {
    for (std::size_t i = 0; i < header_.size(); ++i) {
        if (header_[i] == name) {
            return i;
        }
    }
    return std::nullopt;
}

Expected<bool> CsvReader::next(CsvRow& row) {
    auto read = read_record(row);
    if (!read) {
        return read.error();
    }
    if (!read.value()) {
        return false;
    }
    if (row.size() != header_.size()) {
        return parse_error("se esperaban " + std::to_string(header_.size()) +
                               " columnas (según el encabezado) y se encontraron " +
                               std::to_string(row.size()),
                           record_line_);
    }
    ++rows_read_;
    return true;
}

void CsvReader::consume_line_break(int first) {
    if (first == '\r' && buffer_->sgetc() == '\n') {
        buffer_->sbumpc();
    }
    ++line_;
}

Error CsvReader::parse_error(std::string message, std::size_t line) const {
    return make_error(ErrorCode::ParseError, std::move(message), source_, line);
}

Expected<bool> CsvReader::read_record(CsvRow& row) {
    enum class State { FieldStart, Unquoted, Quoted, QuoteInQuoted };

    // Omite líneas vacías. Al llegar a EOF no se toca `row` ni `record_line_`:
    // conservan la última fila leída.
    for (;;) {
        const int peek = buffer_->sgetc();
        if (Traits::eq_int_type(peek, Traits::eof())) {
            return false;
        }
        if (peek != '\r' && peek != '\n') {
            break;
        }
        consume_line_break(buffer_->sbumpc());
    }
    row.clear();
    record_line_ = line_;

    std::string field;
    std::size_t bytes = 0;
    std::size_t quote_line = 0;
    State state = State::FieldStart;
    for (;;) {
        const int c = buffer_->sbumpc();
        if (Traits::eq_int_type(c, Traits::eof())) {
            if (state == State::Quoted) {
                return parse_error("comillas sin cerrar: el campo abierto en la línea " +
                                       std::to_string(quote_line) + " llega al final del archivo",
                                   record_line_);
            }
            row.push_back(std::move(field));
            return true;
        }
        if (++bytes > options_.max_record_bytes) {
            return parse_error("el registro excede el máximo de " +
                                   std::to_string(options_.max_record_bytes) +
                                   " bytes (¿archivo corrupto o comillas sin cerrar?)",
                               record_line_);
        }
        const char ch = Traits::to_char_type(c);
        switch (state) {
            case State::FieldStart:
                if (ch == '"') {
                    state = State::Quoted;
                    quote_line = line_;
                    break;
                }
                state = State::Unquoted;
                [[fallthrough]];
            case State::Unquoted:
                if (ch == options_.delimiter) {
                    row.push_back(std::move(field));
                    field.clear();
                    state = State::FieldStart;
                } else if (ch == '\r' || ch == '\n') {
                    consume_line_break(c);
                    row.push_back(std::move(field));
                    return true;
                } else if (ch == '"') {
                    return parse_error(
                        "comilla inesperada dentro de un campo sin comillas (campo " +
                            std::to_string(row.size() + 1) + ")",
                        line_);
                } else {
                    field.push_back(ch);
                }
                break;
            case State::Quoted:
                if (ch == '"') {
                    state = State::QuoteInQuoted;
                } else if (ch == '\r' || ch == '\n') {
                    consume_line_break(c);
                    field.push_back('\n');
                } else {
                    field.push_back(ch);
                }
                break;
            case State::QuoteInQuoted:
                if (ch == '"') {
                    field.push_back('"');
                    state = State::Quoted;
                } else if (ch == options_.delimiter) {
                    row.push_back(std::move(field));
                    field.clear();
                    state = State::FieldStart;
                } else if (ch == '\r' || ch == '\n') {
                    consume_line_break(c);
                    row.push_back(std::move(field));
                    return true;
                } else {
                    return parse_error(
                        "carácter inesperado después de la comilla de cierre (campo " +
                            std::to_string(row.size() + 1) + ")",
                        line_);
                }
                break;
        }
    }
}

}  // namespace urban::core
