#pragma once

// Utilidades de texto independientes de la configuración regional (locale):
// recorte de espacios, conversión estricta de números y validación de UTF-8.
// Se usan en la ingesta (CSV), en los parámetros del CLI y en el escritor JSON.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace urban::core {

// Quita espacios ASCII (' ', '\t', '\r', '\n', '\v', '\f') de ambos extremos.
std::string_view trim(std::string_view text) noexcept;

// Entero decimal con signo opcional ('+' o '-'). Rechaza texto vacío, espacios
// internos, decimales y desbordamiento. Ignora espacios en los extremos.
std::optional<std::int64_t> parse_int64(std::string_view text) noexcept;

// Real en notación decimal o científica ("1.5", "-2e3"). Rechaza vacío, NaN,
// infinito, hexadecimal y comas decimales. Ignora espacios en los extremos.
std::optional<double> parse_double(std::string_view text) noexcept;

// Booleano: "true"/"false"/"1"/"0" sin distinguir mayúsculas.
std::optional<bool> parse_bool(std::string_view text) noexcept;

// Longitud en bytes de la secuencia UTF-8 válida que inicia en `pos`, o 0 si la
// secuencia es inválida (incluye sobrelargas, sustitutos y > U+10FFFF).
std::size_t utf8_sequence_length(std::string_view text, std::size_t pos) noexcept;

bool is_valid_utf8(std::string_view text) noexcept;

// Escapa un campo para CSV (RFC 4180): lo encierra en comillas si contiene el
// delimitador, comillas, CR, LF o espacios en los extremos.
std::string csv_escape(std::string_view field, char delimiter = ',');

}  // namespace urban::core
