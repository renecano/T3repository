#include "urban/core/errors.hpp"

namespace urban::core {

const char* to_string(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::InvalidArgument: return "invalid_argument";
        case ErrorCode::UnknownAlgorithm: return "unknown_algorithm";
        case ErrorCode::FileNotFound: return "file_not_found";
        case ErrorCode::IoError: return "io_error";
        case ErrorCode::ParseError: return "parse_error";
        case ErrorCode::ValidationError: return "validation_error";
        case ErrorCode::NotImplemented: return "not_implemented";
        case ErrorCode::AlgorithmError: return "algorithm_error";
        case ErrorCode::OutputError: return "output_error";
        case ErrorCode::OutOfMemory: return "out_of_memory";
        case ErrorCode::Internal: return "internal";
    }
    return "internal";
}

const char* user_label(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::InvalidArgument: return "argumento inválido";
        case ErrorCode::UnknownAlgorithm: return "algoritmo desconocido";
        case ErrorCode::FileNotFound: return "archivo faltante";
        case ErrorCode::IoError: return "error de lectura/escritura";
        case ErrorCode::ParseError: return "CSV mal formado";
        case ErrorCode::ValidationError: return "datos inválidos";
        case ErrorCode::NotImplemented: return "no implementado";
        case ErrorCode::AlgorithmError: return "el algoritmo no pudo resolver la entrada";
        case ErrorCode::OutputError: return "error al exportar";
        case ErrorCode::OutOfMemory: return "memoria insuficiente";
        case ErrorCode::Internal: return "error interno";
    }
    return "error interno";
}

Error make_error(ErrorCode code, std::string message, std::string source, std::size_t line) {
    Error error;
    error.code = code;
    error.message = std::move(message);
    error.source = std::move(source);
    error.line = line;
    return error;
}

std::string format_error(const Error& error) {
    std::string out;
    if (!error.source.empty()) {
        out += error.source;
        if (error.line > 0) {
            out += ':';
            out += std::to_string(error.line);
        }
        out += ": ";
    }
    out += error.message;
    out += " [";
    out += to_string(error.code);
    out += ']';
    return out;
}

}  // namespace urban::core
