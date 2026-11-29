#include "cli/args.hpp"

#include <optional>
#include <string_view>

#include "urban/core/memory_limit.hpp"
#include "urban/core/records.hpp"
#include "urban/core/text.hpp"
#include "urban/core/timer.hpp"

namespace urban::cli {

namespace {

using core::ErrorCode;
using core::make_error;

core::Error usage_error(std::string message) {
    return make_error(ErrorCode::InvalidArgument, std::move(message) + ". Usa `urban_os help`");
}

// Iterador simple sobre los argumentos que soporta "--opcion valor" y "--opcion=valor".
class ArgCursor {
public:
    explicit ArgCursor(const std::vector<std::string>& args, std::size_t start)
        : args_(args), index_(start) {}

    bool done() const noexcept { return index_ >= args_.size(); }
    const std::string& peek() const { return args_[index_]; }
    std::string take() { return args_[index_++]; }

    // Valor de una opción: "--input=x" (inline) o "--input x" (siguiente argumento).
    core::Expected<std::string> value_for(const std::string& option,
                                          const std::optional<std::string>& inline_value) {
        if (inline_value) {
            if (inline_value->empty()) {
                return usage_error("la opción " + option + " requiere un valor");
            }
            return *inline_value;
        }
        if (done() || (peek().size() > 1 && peek().rfind("--", 0) == 0)) {
            return usage_error("la opción " + option + " requiere un valor");
        }
        return take();
    }

private:
    const std::vector<std::string>& args_;
    std::size_t index_;
};

// Separa "--opcion=valor" en ("--opcion", "valor").
std::pair<std::string, std::optional<std::string>> split_option(const std::string& arg) {
    const auto eq = arg.find('=');
    if (arg.rfind("--", 0) == 0 && eq != std::string::npos) {
        return {arg.substr(0, eq), arg.substr(eq + 1)};
    }
    return {arg, std::nullopt};
}

core::Expected<KeyValue> parse_key_value(const std::string& option, const std::string& text) {
    const auto eq = text.find('=');
    if (eq == std::string::npos) {
        return usage_error(option + " espera <clave>=<valor> y se recibió '" + text + "'");
    }
    const std::string key(core::trim(std::string_view(text).substr(0, eq)));
    const std::string value(core::trim(std::string_view(text).substr(eq + 1)));
    if (key.empty()) {
        return usage_error(option + " tiene una clave vacía: '" + text + "'");
    }
    if (value.empty()) {
        return usage_error(option + " tiene un valor vacío para '" + key + "'");
    }
    return KeyValue{key, value};
}

core::Expected<std::size_t> parse_count(const std::string& option, const std::string& text,
                                        std::size_t min_value) {
    const auto value = core::parse_int64(text);
    if (!value || *value < static_cast<std::int64_t>(min_value) ||
        *value > static_cast<std::int64_t>(core::kMaxRepetitions)) {
        return usage_error(option + " debe ser un entero entre " + std::to_string(min_value) +
                           " y " + std::to_string(core::kMaxRepetitions) + "; se recibió '" + text +
                           "'");
    }
    return static_cast<std::size_t>(*value);
}

// Opciones compartidas por run y validate. Devuelve true si consumió la opción.
core::Expected<bool> parse_data_option(const std::string& name,
                                       const std::optional<std::string>& inline_value,
                                       ArgCursor& cursor, RunOptions& options) {
    if (name == "--input") {
        auto value = cursor.value_for(name, inline_value);
        if (!value) return value.error();
        options.input_dir = *value;
        return true;
    }
    if (name == "--file") {
        auto value = cursor.value_for(name, inline_value);
        if (!value) return value.error();
        auto kv = parse_key_value(name, *value);
        if (!kv) return kv.error();
        if (!core::parse_input_kind(kv->first)) {
            std::string valid;
            for (const core::InputKindInfo& info : core::input_kinds()) {
                valid += valid.empty() ? info.key : std::string(", ") + info.key;
            }
            return usage_error("tipo de archivo desconocido '" + kv->first +
                               "' en --file. Tipos: " + valid);
        }
        for (const KeyValue& existing : options.files) {
            if (existing.first == kv->first) {
                return usage_error("--file " + kv->first + " se indicó más de una vez");
            }
        }
        options.files.push_back(std::move(kv.value()));
        return true;
    }
    return false;
}

core::Expected<Command> parse_run(const std::vector<std::string>& args) {
    Command command;
    command.kind = CommandKind::Run;
    RunOptions& options = command.run;
    if (args.size() < 2 || args[1].rfind("--", 0) == 0) {
        return usage_error("falta el nombre del algoritmo: urban_os run <algoritmo> [opciones]");
    }
    options.algorithm = args[1];
    ArgCursor cursor(args, 2);
    while (!cursor.done()) {
        const auto [name, inline_value] = split_option(cursor.take());
        auto consumed = parse_data_option(name, inline_value, cursor, options);
        if (!consumed) return consumed.error();
        if (*consumed) continue;

        if (name == "--param") {
            auto value = cursor.value_for(name, inline_value);
            if (!value) return value.error();
            auto kv = parse_key_value(name, *value);
            if (!kv) return kv.error();
            options.params.push_back(std::move(kv.value()));
        } else if (name == "--repeat") {
            auto value = cursor.value_for(name, inline_value);
            if (!value) return value.error();
            auto count = parse_count(name, *value, 1);
            if (!count) return count.error();
            options.repeat = *count;
        } else if (name == "--warmup") {
            auto value = cursor.value_for(name, inline_value);
            if (!value) return value.error();
            auto count = parse_count(name, *value, 0);
            if (!count) return count.error();
            options.warmup = *count;
        } else if (name == "--out") {
            auto value = cursor.value_for(name, inline_value);
            if (!value) return value.error();
            options.out_dir = *value;
        } else if (name == "--no-export") {
            if (inline_value) {
                return usage_error("--no-export no acepta valor");
            }
            options.export_results = false;
        } else {
            return usage_error("opción desconocida para run: '" + name + "'");
        }
    }
    return command;
}

core::Expected<Command> parse_validate(const std::vector<std::string>& args) {
    Command command;
    command.kind = CommandKind::Validate;
    ArgCursor cursor(args, 1);
    while (!cursor.done()) {
        const auto [name, inline_value] = split_option(cursor.take());
        auto consumed = parse_data_option(name, inline_value, cursor, command.run);
        if (!consumed) return consumed.error();
        if (!*consumed) {
            return usage_error("opción desconocida para validate: '" + name + "'");
        }
    }
    return command;
}

core::Expected<Command> parse_list(const std::vector<std::string>& args) {
    Command command;
    command.kind = CommandKind::List;
    ArgCursor cursor(args, 1);
    while (!cursor.done()) {
        const auto [name, inline_value] = split_option(cursor.take());
        if (name == "--module") {
            auto value = cursor.value_for(name, inline_value);
            if (!value) return value.error();
            command.module = *value;
        } else {
            return usage_error("opción desconocida para list: '" + name + "'");
        }
    }
    return command;
}

core::Expected<Command> simple(CommandKind kind, const std::vector<std::string>& args) {
    if (args.size() > 1) {
        return usage_error("'" + args[0] + "' no acepta argumentos adicionales");
    }
    Command command;
    command.kind = kind;
    return command;
}

core::Expected<Command> parse_command(const std::vector<std::string>& args) {
    if (args.empty()) {
        return Command{};
    }
    const std::string& verb = args[0];
    if (verb == "help" || verb == "--help" || verb == "-h") {
        return simple(CommandKind::Help, args);
    }
    if (verb == "version" || verb == "--version") {
        return simple(CommandKind::Version, args);
    }
    if (verb == "interactive") {
        return simple(CommandKind::Interactive, args);
    }
    if (verb == "list") {
        return parse_list(args);
    }
    if (verb == "run") {
        return parse_run(args);
    }
    if (verb == "validate") {
        return parse_validate(args);
    }
    return usage_error("comando desconocido '" + verb + "'");
}

}  // namespace

core::Expected<Command> parse_args(const std::vector<std::string>& args) {
    // --max-memory-mb es global: vale en cualquier posición y con cualquier
    // comando (incluido el menú interactivo). Se extrae antes de parsear el resto.
    std::optional<std::uint64_t> max_memory_mb;
    std::vector<std::string> rest;
    rest.reserve(args.size());
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto [name, inline_value] = split_option(args[i]);
        if (name != "--max-memory-mb") {
            rest.push_back(args[i]);
            continue;
        }
        std::string value;
        if (inline_value) {
            value = *inline_value;
        } else if (i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0) {
            value = args[++i];
        } else {
            return usage_error("la opción --max-memory-mb requiere un valor (MB; 0 = sin tope)");
        }
        if (max_memory_mb) {
            return usage_error("--max-memory-mb se indicó más de una vez");
        }
        max_memory_mb = core::parse_memory_limit_mb(value);
        if (!max_memory_mb) {
            return usage_error("--max-memory-mb debe ser 0 (sin tope) o un entero de " +
                               std::to_string(core::kMinMemoryLimitMb) + " a " +
                               std::to_string(core::kMaxMemoryLimitMb) + " MB; se recibió '" +
                               value + "'");
        }
    }
    auto command = parse_command(rest);
    if (command) {
        command->max_memory_mb = max_memory_mb;
    }
    return command;
}

std::string usage() {
    std::string kinds;
    for (const core::InputKindInfo& info : core::input_kinds()) {
        kinds += "\n                           " + std::string(info.key) + " (" +
                 info.default_file + ")";
    }
    return "Urban OS — motor algorítmico para una Smart City (TC2038)\n"
           "\n"
           "Uso:\n"
           "  urban_os                         Menú interactivo\n"
           "  urban_os list [--module <clave|número>]\n"
           "  urban_os run <algoritmo> [opciones]\n"
           "  urban_os validate [--input <dir>] [--file <tipo>=<ruta>]...\n"
           "  urban_os help | --version\n"
           "\n"
           "Opciones de run:\n"
           "  --input <dir>            Directorio de datos (por defecto: data/sample)\n"
           "  --file <tipo>=<ruta>     Otro archivo para un tipo de entrada (repetible). Tipos:" +
           kinds +
           "\n"
           "  --param <clave>=<valor>  Parámetro del algoritmo (repetible; ver `list`)\n"
           "  --repeat <N>             Corridas medidas (por defecto: 5)\n"
           "  --warmup <N>             Corridas de calentamiento sin medir (por defecto: 0)\n"
           "  --out <dir>              Directorio de salida (por defecto: output)\n"
           "  --no-export              No escribe el JSON ni la fila de benchmarks.csv\n"
           "\n"
           "Opción global (cualquier comando):\n"
           "  --max-memory-mb <MB>     Tope de memoria del proceso (0 = sin tope). También\n"
           "                           con la variable URBAN_OS_MAX_MEMORY_MB. Por defecto:\n"
           "                           75 % de la RAM física (Windows y Linux).\n"
           "\n"
           "Códigos de salida: 0 ok, 1 error interno, 2 uso incorrecto, 3 datos (archivo\n"
           "faltante o inválido), 4 algoritmo no implementado, 5 el algoritmo no pudo\n"
           "resolver la entrada, 6 error al exportar, 7 memoria insuficiente.\n"
           "\n"
           "Ejemplo:\n"
           "  urban_os run dijkstra --param origin=1 --param destination=5 --repeat 10\n";
}

int exit_code_for(core::ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::InvalidArgument:
        case ErrorCode::UnknownAlgorithm: return kExitUsage;
        case ErrorCode::FileNotFound:
        case ErrorCode::IoError:
        case ErrorCode::ParseError:
        case ErrorCode::ValidationError: return kExitData;
        case ErrorCode::NotImplemented: return kExitNotImplemented;
        case ErrorCode::AlgorithmError: return kExitAlgorithm;
        case ErrorCode::OutputError: return kExitOutput;
        case ErrorCode::OutOfMemory: return kExitOutOfMemory;
        case ErrorCode::Internal: return kExitInternal;
    }
    return kExitInternal;
}

}  // namespace urban::cli
