#include "cli/menu.hpp"

#include <optional>
#include <string>
#include <system_error>

#include "cli/args.hpp"
#include "cli/runner.hpp"
#include "urban/core/loaders.hpp"
#include "urban/core/platform.hpp"
#include "urban/core/text.hpp"
#include "urban/core/timer.hpp"

namespace urban::cli {

namespace {

class Prompter {
public:
    Prompter(std::istream& input, std::ostream& output) : in_(input), out_(output) {}

    // Línea recortada, o nullopt si se terminó la entrada.
    std::optional<std::string> ask(const std::string& prompt) {
        out_ << prompt << std::flush;
        std::string line;
        if (!std::getline(in_, line)) {
            out_ << '\n';
            return std::nullopt;
        }
        return std::string(core::trim(line));
    }

    // Número entre 0 y max (re-pregunta ante entradas inválidas).
    std::optional<std::size_t> choose(const std::string& prompt, std::size_t max) {
        for (;;) {
            auto answer = ask(prompt);
            if (!answer) {
                return std::nullopt;
            }
            const auto value = core::parse_int64(*answer);
            if (value && *value >= 0 && static_cast<std::size_t>(*value) <= max) {
                return static_cast<std::size_t>(*value);
            }
            out_ << "Opción inválida: escribe un número entre 0 y " << max << ".\n";
        }
    }

    std::ostream& out() { return out_; }

private:
    std::istream& in_;
    std::ostream& out_;
};

bool is_yes(const std::string& answer) {
    return answer.empty() || answer == "s" || answer == "S" || answer == "si" || answer == "sí" ||
           answer == "y" || answer == "yes";
}

// Completa RunOptions con preguntas. false = el usuario canceló o terminó la entrada.
bool collect_options(const core::AlgorithmInfo& algorithm, Prompter& p, RunOptions& options,
                     bool& eof) {
    options.algorithm = algorithm.name;

    auto dir = p.ask(std::string("Directorio de datos [") + kDefaultInputDir + "]: ");
    if (!dir) {
        eof = true;
        return false;
    }
    options.input_dir = dir->empty() ? kDefaultInputDir : *dir;

    core::DatasetSpec spec;
    spec.root = core::path_from_utf8(options.input_dir);
    for (const core::InputKind kind : algorithm.inputs) {
        const core::InputKindInfo& info = core::input_kind_info(kind);
        std::error_code ec;
        auto path = core::resolve_input(spec, kind);
        while (!std::filesystem::exists(path, ec)) {
            p.out() << "No se encontró " << core::path_to_utf8(path) << " (" << info.description
                    << ").\n";
            auto alternative =
                p.ask(std::string("Ruta alternativa para '") + info.key + "' (vacío = cancelar): ");
            if (!alternative) {
                eof = true;
                return false;
            }
            if (alternative->empty()) {
                p.out() << "Corrida cancelada.\n";
                return false;
            }
            path = core::path_from_utf8(*alternative);
            if (std::filesystem::exists(path, ec)) {
                options.files.emplace_back(info.key, *alternative);
            }
        }
    }

    for (const core::ParamSpec& spec_param : algorithm.params) {
        std::string prompt = "  " + spec_param.name + " (" + core::to_string(spec_param.type) + ")";
        if (!spec_param.default_value.empty()) {
            prompt += " [" + spec_param.default_value + "]";
        } else if (!spec_param.required) {
            prompt += " [opcional, vacío = omitir]";
        }
        prompt += " — " + spec_param.description + ": ";
        for (;;) {
            auto value = p.ask(prompt);
            if (!value) {
                eof = true;
                return false;
            }
            if (value->empty()) {
                if (spec_param.required) {
                    p.out() << "  Este parámetro es requerido.\n";
                    continue;
                }
                break;  // se aplicará el valor por defecto, si existe
            }
            if (core::Status st = core::validate_param_value(spec_param, *value); !st) {
                p.out() << "  " << st.error().message << '\n';
                continue;
            }
            options.params.emplace_back(spec_param.name, *value);
            break;
        }
    }

    for (;;) {
        auto answer = p.ask("Repeticiones [" + std::to_string(kDefaultRepeat) + "]: ");
        if (!answer) {
            eof = true;
            return false;
        }
        if (answer->empty()) {
            options.repeat = kDefaultRepeat;
            break;
        }
        const auto value = core::parse_int64(*answer);
        if (value && *value >= 1 && static_cast<std::size_t>(*value) <= core::kMaxRepetitions) {
            options.repeat = static_cast<std::size_t>(*value);
            break;
        }
        p.out() << "  Escribe un entero entre 1 y " << core::kMaxRepetitions << ".\n";
    }
    return true;
}

// false = fin de entrada.
bool run_algorithm(const core::Registry& registry, const core::AlgorithmInfo& algorithm,
                   Prompter& p, std::ostream& err) {
    RunOptions options;
    bool eof = false;
    if (!collect_options(algorithm, p, options, eof)) {
        return !eof;
    }
    auto result = execute_run(registry, options);
    if (!result) {
        print_error(result.error(), err);
        return true;
    }
    print_result(*result, p.out());
    auto answer = p.ask(std::string("¿Exportar a ") + kDefaultOutputDir + "/? [S/n]: ");
    if (!answer) {
        return false;
    }
    if (is_yes(*answer)) {
        auto paths = core::export_result(*result, core::path_from_utf8(kDefaultOutputDir));
        if (!paths) {
            print_error(paths.error(), err);
        } else {
            p.out() << "Exportado: " << core::path_to_utf8(paths->json) << " y "
                    << core::path_to_utf8(paths->benchmarks) << '\n';
        }
    }
    return true;
}

}  // namespace

int run_interactive(const core::Registry& registry, std::istream& in, std::ostream& out,
                    std::ostream& err) {
    Prompter p(in, out);
    out << "Urban OS — motor algorítmico para una Smart City (TC2038)\n"
        << "Escribe el número de la opción. Fin de entrada (Ctrl+Z / Ctrl+D) para salir.\n";
    for (;;) {
        const auto modules = registry.modules();
        out << "\nMódulos:\n";
        for (std::size_t i = 0; i < modules.size(); ++i) {
            out << "  " << (i + 1) << ") " << module_label(*modules[i]) << " ("
                << registry.algorithms_in(modules[i]->key).size() << " algoritmos)\n";
        }
        out << "  0) Salir\n";
        const auto module_choice = p.choose("Elige un módulo: ", modules.size());
        if (!module_choice || *module_choice == 0) {
            out << "Hasta luego.\n";
            return kExitOk;
        }
        const core::ModuleInfo& module = *modules[*module_choice - 1];
        const auto algorithms = registry.algorithms_in(module.key);
        out << '\n' << module_label(module) << ":\n";
        for (std::size_t i = 0; i < algorithms.size(); ++i) {
            out << "  " << (i + 1) << ") " << algorithms[i]->name << " — "
                << algorithms[i]->description << '\n';
        }
        out << "  0) Volver\n";
        const auto algorithm_choice = p.choose("Elige un algoritmo: ", algorithms.size());
        if (!algorithm_choice) {
            out << "Hasta luego.\n";
            return kExitOk;
        }
        if (*algorithm_choice == 0) {
            continue;
        }
        if (!run_algorithm(registry, *algorithms[*algorithm_choice - 1], p, err)) {
            out << "Hasta luego.\n";
            return kExitOk;
        }
    }
}

}  // namespace urban::cli
