#pragma once

// Lector CSV por streaming (RFC 4180 con tolerancias documentadas).
//
// - Lee byte a byte desde un std::streambuf: memoria O(tamaño del registro más
//   grande), nunca O(tamaño del archivo).
// - Primera fila = encabezado (obligatorio, nombres únicos, se recortan espacios).
// - Campos entre comillas con "" como comilla escapada; pueden contener el
//   delimitador y saltos de línea (estos se normalizan a '\n').
// - Fin de línea: CRLF, LF o CR solo. BOM UTF-8 inicial: se descarta.
// - Campos vacíos permitidos ("a,,b" -> 3 campos). Líneas vacías: se omiten.
// - Errores con número de línea: comillas sin cerrar, comilla dentro de un
//   campo sin comillas, texto tras la comilla de cierre, número de columnas
//   distinto del encabezado, registro más grande que `max_record_bytes`.

#include <cstddef>
#include <filesystem>
#include <istream>
#include <memory>
#include <optional>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

#include "urban/core/errors.hpp"

namespace urban::core {

using CsvRow = std::vector<std::string>;

struct CsvOptions {
    char delimiter = ',';
    // Tope de bytes por registro: protege la memoria ante archivos corruptos o
    // binarios (p. ej. una comilla sin cerrar al inicio de un archivo de 2 GB).
    std::size_t max_record_bytes = std::size_t{1} << 20;
};

class CsvReader {
public:
    // Abre un archivo en modo binario y lee el encabezado.
    static Expected<CsvReader> open(const std::filesystem::path& path, CsvOptions options = {});

    // Usa un flujo ya abierto (p. ej. std::istringstream en pruebas).
    // `source_name` aparece en los mensajes de error.
    static Expected<CsvReader> from_stream(std::unique_ptr<std::istream> stream,
                                           std::string source_name, CsvOptions options = {});

    CsvReader(CsvReader&&) noexcept = default;
    CsvReader& operator=(CsvReader&&) noexcept = default;
    CsvReader(const CsvReader&) = delete;
    CsvReader& operator=(const CsvReader&) = delete;
    ~CsvReader() = default;

    const CsvRow& header() const noexcept { return header_; }

    // Índice de la columna con ese nombre exacto (tras recortar espacios).
    std::optional<std::size_t> find_column(std::string_view name) const noexcept;

    // Lee la siguiente fila de datos. Devuelve true si leyó una fila, false al
    // llegar al final, o un Error (ParseError) con la línea del registro.
    Expected<bool> next(CsvRow& row);

    // Línea (1-based) donde comenzó el último registro leído.
    std::size_t row_line() const noexcept { return record_line_; }

    // Filas de datos leídas (sin contar el encabezado).
    std::size_t rows_read() const noexcept { return rows_read_; }

    const std::string& source() const noexcept { return source_; }

private:
    CsvReader(std::unique_ptr<std::istream> stream, std::string source_name, CsvOptions options);

    Status skip_bom();
    Status read_header();
    // Lee un registro crudo (sin validar columnas). true = leído, false = EOF.
    Expected<bool> read_record(CsvRow& row);
    void consume_line_break(int first);
    Error parse_error(std::string message, std::size_t line) const;

    std::unique_ptr<std::istream> stream_;
    std::streambuf* buffer_ = nullptr;
    std::string source_;
    CsvOptions options_;
    CsvRow header_;
    std::size_t line_ = 1;         // línea actual del cursor
    std::size_t record_line_ = 0;  // línea donde inició el último registro
    std::size_t rows_read_ = 0;
};

}  // namespace urban::core
