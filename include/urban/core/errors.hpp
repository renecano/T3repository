#pragma once

// Errores del motor y tipos para propagarlos sin excepciones.
//
// Regla del proyecto: los errores esperables (archivo faltante, dato inválido,
// algoritmo no implementado) viajan como valores `Error` dentro de `Expected<T>`
// o `Status`. Las excepciones quedan para errores de programación
// (std::logic_error) y condiciones irrecuperables (std::bad_alloc); el CLI las
// atrapa en la capa más externa para no colapsar nunca.

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace urban::core {

enum class ErrorCode {
    InvalidArgument,   // argumentos de línea de comandos o parámetros inválidos
    UnknownAlgorithm,  // el nombre no está en el registro
    FileNotFound,      // falta un archivo de entrada
    IoError,           // el archivo existe pero no se pudo leer o escribir
    ParseError,        // el archivo no es un CSV válido (comillas, columnas, ...)
    ValidationError,   // CSV bien formado pero con valores fuera de contrato
    NotImplemented,    // stub: el algoritmo aún no se programa
    AlgorithmError,    // el algoritmo no puede resolver la entrada (p. ej. ciclo en un DAG)
    OutputError,       // no se pudo exportar el resultado
    OutOfMemory,       // se agotó la memoria (o el tope de --max-memory-mb)
    Internal,          // error inesperado (bug)
};

// Nombre estable en inglés (snake_case) para logs y JSON.
const char* to_string(ErrorCode code) noexcept;

// Etiqueta corta en español para mensajes al usuario ("archivo faltante").
const char* user_label(ErrorCode code) noexcept;

struct Error {
    ErrorCode code = ErrorCode::Internal;
    std::string message;   // mensaje para el usuario, en español
    std::string source;    // archivo o componente que originó el error (opcional)
    std::size_t line = 0;  // línea 1-based dentro de `source`; 0 = no aplica
};

Error make_error(ErrorCode code, std::string message, std::string source = {},
                 std::size_t line = 0);

// "data/sample/calles.csv:12: mensaje [validation_error]"
std::string format_error(const Error& error);

// Valor de tipo T o un Error. Equivalente mínimo de std::expected (C++23).
template <typename T>
class [[nodiscard]] Expected {
public:
    Expected(T val) : storage_(std::in_place_index<0>, std::move(val)) {}
    Expected(Error err) : storage_(std::in_place_index<1>, std::move(err)) {}

    bool has_value() const noexcept { return storage_.index() == 0; }
    explicit operator bool() const noexcept { return has_value(); }

    T& value() & { return std::get<0>(storage_); }
    const T& value() const& { return std::get<0>(storage_); }
    T&& value() && { return std::get<0>(std::move(storage_)); }

    const Error& error() const { return std::get<1>(storage_); }

    T* operator->() { return &value(); }
    const T* operator->() const { return &value(); }
    T& operator*() & { return value(); }
    const T& operator*() const& { return value(); }

private:
    std::variant<T, Error> storage_;
};

// Resultado de una operación sin valor de retorno: éxito o Error.
class [[nodiscard]] Status {
public:
    Status() = default;
    Status(Error err) : error_(std::move(err)) {}

    static Status success() { return Status{}; }

    bool ok() const noexcept { return !error_.has_value(); }
    explicit operator bool() const noexcept { return ok(); }
    const Error& error() const { return error_.value(); }

private:
    std::optional<Error> error_;
};

}  // namespace urban::core
