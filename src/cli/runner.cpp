#include "cli/runner.hpp"

#include <algorithm>
#include <exception>
#include <iomanip>
#include <new>
#include <optional>
#include <sstream>
#include <system_error>

#include "urban/core/loaders.hpp"
#include "urban/core/memory_limit.hpp"
#include "urban/core/platform.hpp"
#include "urban/core/timer.hpp"

namespace urban::cli {

namespace {

using core::ErrorCode;
using core::make_error;

std::string format_ms(double ms) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(4) << ms;
    return out.str();
}

std::string join_names(const std::vector<const core::AlgorithmInfo*>& algorithms) {
    std::string names;
    for (const core::AlgorithmInfo* algorithm : algorithms) {
        names += names.empty() ? algorithm->name : ", " + algorithm->name;
    }
    return names;
}

std::string describe_inputs(const std::vector<core::InputKind>& inputs) {
    std::string out;
    for (const core::InputKind kind : inputs) {
        const core::InputKindInfo& info = core::input_kind_info(kind);
        if (!out.empty()) {
            out += ", ";
        }
        out += std::string(info.key) + " (" + info.default_file + ")";
    }
    return out.empty() ? "ninguna" : out;
}

core::Expected<core::AlgorithmOutput> invoke_safely(const core::AlgorithmInfo& algorithm,
                                                    const core::RunContext& ctx) {
    try {
        return algorithm.run(ctx);
    } catch (const std::bad_alloc&) {
        return out_of_memory_error("durante '" + algorithm.name + "'");
    } catch (const std::exception& ex) {
        return make_error(ErrorCode::Internal,
                          "excepción no controlada en '" + algorithm.name + "': " + ex.what());
    } catch (...) {
        return make_error(ErrorCode::Internal, "excepción desconocida en '" + algorithm.name + "'");
    }
}

core::Expected<core::DatasetSpec> build_spec(const RunOptions& options,
                                             const core::AlgorithmInfo* algorithm) {
    core::DatasetSpec spec;
    spec.root = core::path_from_utf8(options.input_dir);
    for (const auto& [key, path] : options.files) {
        const auto kind = core::parse_input_kind(key);
        if (!kind) {
            return make_error(ErrorCode::InvalidArgument,
                              "tipo de archivo desconocido '" + key + "'");
        }
        if (algorithm != nullptr && std::find(algorithm->inputs.begin(), algorithm->inputs.end(),
                                              *kind) == algorithm->inputs.end()) {
            return make_error(ErrorCode::InvalidArgument,
                              "'" + algorithm->name + "' no usa la entrada '" + key +
                                  "'. Requiere: " + describe_inputs(algorithm->inputs));
        }
        spec.overrides.emplace_back(*kind, core::path_from_utf8(path));
    }
    return spec;
}

}  // namespace

core::Error out_of_memory_error(const std::string& during) {
    const core::MemoryLimit& limit = core::current_memory_limit();
    std::string message = "se agotó la memoria " + during;
    if (limit.active) {
        message += " con el tope de " + core::describe(limit) +
                   ". Reduce la entrada o sube el tope con --max-memory-mb o " +
                   core::kMemoryLimitEnvVar;
    } else {
        message += " (" + core::describe(limit) + "). Reduce el tamaño de la entrada";
    }
    return make_error(ErrorCode::OutOfMemory, std::move(message));
}

std::string module_label(const core::ModuleInfo& module) {
    return "Módulo " + std::to_string(module.number) + " – " + module.title;
}

core::Expected<core::Result> execute_run(const core::Registry& registry,
                                         const RunOptions& options) {
    const core::AlgorithmInfo* algorithm = registry.find(options.algorithm);
    if (algorithm == nullptr) {
        return make_error(ErrorCode::UnknownAlgorithm,
                          "no existe el algoritmo '" + options.algorithm +
                              "'. Disponibles: " + join_names(registry.algorithms()));
    }
    auto params = core::resolve_params(algorithm->params, options.params);
    if (!params) {
        return params.error();
    }
    auto spec = build_spec(options, algorithm);
    if (!spec) {
        return spec.error();
    }
    std::optional<core::Expected<core::Dataset>> loaded;
    try {
        loaded.emplace(core::load_dataset(*spec, algorithm->inputs));
    } catch (const std::bad_alloc&) {
        return out_of_memory_error("al cargar los datos de '" + algorithm->name + "'");
    }
    auto& dataset = *loaded;
    if (!dataset) {
        return dataset.error();
    }

    const core::RunContext ctx{*dataset, *params};
    // Solo se conserva la salida de la última corrida. Se libera la anterior antes
    // de cada corrida (fuera del reloj): si no, la solución previa sigue viva
    // mientras se calcula la nueva y el pico de memoria tiene dos copias.
    core::AlgorithmOutput last;
    auto timing = core::measure(
        options.repeat, options.warmup,
        [&]() -> core::Status {
            auto output = invoke_safely(*algorithm, ctx);
            if (!output) {
                return output.error();
            }
            last = std::move(output.value());
            return core::Status::success();
        },
        [&] { last = core::AlgorithmOutput{}; });
    if (!timing) {
        return timing.error();
    }

    const core::ModuleInfo* module = registry.find_module(algorithm->module);
    core::Result result;
    result.algorithm = algorithm->name;
    result.module = algorithm->module;
    result.module_title = module != nullptr ? module_label(*module) : algorithm->module;
    result.timestamp = core::utc_now();
    result.dataset.root = dataset->root();
    result.dataset.files = dataset->files();
    result.dataset.synthetic = dataset->synthetic();
    result.dataset.warnings = dataset->warnings();
    result.params = params->entries();
    result.input_size = last.input_size;
    result.timing = std::move(timing.value());
    result.load_ms = dataset->load_ms();
    result.estimated_bytes = last.estimated_bytes;
    result.metrics = std::move(last.metrics);
    result.solution = std::move(last.solution);
    result.summary = std::move(last.summary);
    result.environment = core::build_info();
    result.memory_limit = core::current_memory_limit();
    return result;
}

void print_error(const core::Error& error, std::ostream& err) {
    err << "error (" << core::user_label(error.code) << "): " << core::format_error(error) << '\n';
}

void print_result(const core::Result& result, std::ostream& out) {
    out << "\n== " << result.algorithm << " · " << result.module_title << " ==\n";
    out << "Datos:          " << (result.dataset.root.empty() ? "." : result.dataset.root) << '\n';
    for (const core::LoadedFile& file : result.dataset.files) {
        out << "                " << core::input_kind_info(file.kind).key << ": " << file.path
            << " (" << file.rows << " filas" << (file.synthetic ? ", SINTÉTICO" : "") << ")\n";
    }
    if (!result.params.empty()) {
        out << "Parámetros:     ";
        for (std::size_t i = 0; i < result.params.size(); ++i) {
            out << (i > 0 ? ", " : "") << result.params[i].first << '=' << result.params[i].second;
        }
        out << '\n';
    }
    out << "Tamaño:         n = " << result.input_size.n << ", m = " << result.input_size.m << '\n';
    out << "Tiempo (ms):    mediana " << format_ms(result.timing.median_ms) << " | mín "
        << format_ms(result.timing.min_ms) << " | máx " << format_ms(result.timing.max_ms) << "  ("
        << result.timing.repetitions << " repeticiones, " << result.timing.warmup
        << " de calentamiento)\n";
    out << "Ingesta (ms):   " << format_ms(result.load_ms) << '\n';
    out << "Memoria est.:   " << result.estimated_bytes << " bytes\n";
    out << "Tope memoria:   " << core::describe(result.memory_limit) << '\n';
    if (!result.metrics.empty()) {
        out << "Métricas:\n";
        for (const core::json::Member& metric : result.metrics) {
            out << "  " << metric.key << " = " << core::json::to_string(metric.value, 0) << '\n';
        }
    }
    if (!result.summary.empty()) {
        out << "Resultado:\n";
        for (const std::string& line : result.summary) {
            out << "  " << line << '\n';
        }
    }
    if (!result.dataset.warnings.empty()) {
        out << "Advertencias de datos (" << result.dataset.warnings.size() << "):\n";
        for (const std::string& warning : result.dataset.warnings) {
            out << "  - " << warning << '\n';
        }
    }
    if (result.dataset.synthetic) {
        out << "AVISO: se usaron datos SINTÉTICOS (directorio con SYNTHETIC.md). Sirven para "
               "pruebas, no como "
               "evidencia de resultados.\n";
    }
    if (result.environment.build_type == "Debug") {
        out << "AVISO: binario Debug; los tiempos no son representativos. Compila en Release para "
               "medir.\n";
    }
}

int command_run(const core::Registry& registry, const RunOptions& options, std::ostream& out,
                std::ostream& err) {
    out << "Ejecutando '" << options.algorithm << "' (" << options.repeat << " repeticiones";
    if (options.warmup > 0) {
        out << " + " << options.warmup << " de calentamiento";
    }
    out << ")...\n";
    auto result = execute_run(registry, options);
    if (!result) {
        print_error(result.error(), err);
        return exit_code_for(result.error().code);
    }
    print_result(*result, out);
    if (!options.export_results) {
        return kExitOk;
    }
    auto paths = core::export_result(*result, core::path_from_utf8(options.out_dir));
    if (!paths) {
        print_error(paths.error(), err);
        return kExitOutput;
    }
    out << "Exportado:      " << core::path_to_utf8(paths->json) << '\n'
        << "                " << core::path_to_utf8(paths->benchmarks) << " (fila agregada)\n";
    return kExitOk;
}

int command_list(const core::Registry& registry, const std::string& module_filter,
                 std::ostream& out, std::ostream& err) {
    std::vector<const core::ModuleInfo*> modules = registry.modules();
    if (!module_filter.empty()) {
        const auto it =
            std::find_if(modules.begin(), modules.end(), [&](const core::ModuleInfo* m) {
                return m->key == module_filter || std::to_string(m->number) == module_filter;
            });
        if (it == modules.end()) {
            print_error(make_error(ErrorCode::InvalidArgument,
                                   "módulo desconocido '" + module_filter +
                                       "' (usa la clave, p. ej. routing, o el número, p. ej. 2)"),
                        err);
            return kExitUsage;
        }
        modules = {*it};
    }
    out << "Algoritmos registrados: " << registry.algorithms().size() << "\n";
    for (const core::ModuleInfo* module : modules) {
        out << '\n' << module_label(*module) << "  [" << module->key << "]\n";
        for (const core::AlgorithmInfo* algorithm : registry.algorithms_in(module->key)) {
            out << "  " << algorithm->name << " — " << algorithm->description << '\n';
            out << "      entradas:     " << describe_inputs(algorithm->inputs) << '\n';
            if (algorithm->params.empty()) {
                out << "      parámetros:   ninguno\n";
            } else {
                for (std::size_t i = 0; i < algorithm->params.size(); ++i) {
                    const core::ParamSpec& spec = algorithm->params[i];
                    out << (i == 0 ? "      parámetros:   " : "                    ") << spec.name
                        << " (" << core::to_string(spec.type);
                    if (spec.required) {
                        out << ", requerido";
                    } else if (!spec.default_value.empty()) {
                        out << ", por defecto " << spec.default_value;
                    } else {
                        out << ", opcional";
                    }
                    out << "): " << spec.description << '\n';
                }
            }
            out << "      complejidad:  tiempo " << algorithm->time_complexity << " · espacio "
                << algorithm->space_complexity << '\n';
        }
    }
    return kExitOk;
}

int command_validate(const RunOptions& options, std::ostream& out, std::ostream& err) {
    auto spec = build_spec(options, nullptr);
    if (!spec) {
        print_error(spec.error(), err);
        return exit_code_for(spec.error().code);
    }
    out << "Validando datos en '" << options.input_dir << "' según docs/data-contracts.md\n";
    std::vector<std::pair<core::InputKind, core::Dataset>> present;
    std::size_t errors = 0;
    for (const core::InputKindInfo& info : core::input_kinds()) {
        const auto path = core::resolve_input(*spec, info.kind);
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            out << "  [--]    " << info.key << ": " << info.default_file << " no encontrado\n";
            continue;
        }
        auto single = core::load_dataset(*spec, {info.kind});
        if (!single) {
            ++errors;
            out << "  [ERROR] " << info.key << ": " << core::path_to_utf8(path) << '\n';
            print_error(single.error(), err);
            continue;
        }
        const core::LoadedFile& file = single->files().front();
        out << "  [ok]    " << info.key << ": " << file.path << " (" << file.rows << " filas"
            << (file.synthetic ? ", SINTÉTICO" : "") << ")\n";
        for (const std::string& warning : single->warnings()) {
            out << "          advertencia: " << warning << '\n';
        }
        present.emplace_back(info.kind, std::move(single.value()));
    }
    if (present.empty() && errors == 0) {
        print_error(
            make_error(ErrorCode::FileNotFound,
                       "no se encontró ningún archivo de entrada reconocido", options.input_dir),
            err);
        return kExitData;
    }

    // Referencias cruzadas (calles/capacidades -> nodos).
    const auto find_set = [&present](core::InputKind kind) -> const core::Dataset* {
        for (const auto& entry : present) {
            if (entry.first == kind) {
                return &entry.second;
            }
        }
        return nullptr;
    };
    const core::Dataset* nodes = find_set(core::InputKind::Nodes);
    const auto report_references = [&](const char* key,
                                       const core::Expected<std::vector<std::string>>& check) {
        if (!check) {
            ++errors;
            out << "  [ERROR] referencias " << key << " -> nodes\n";
            print_error(check.error(), err);
            return;
        }
        out << "  [ok]    referencias " << key << " -> nodes\n";
        for (const std::string& warning : check.value()) {
            out << "          advertencia: " << warning << '\n';
        }
    };
    if (const core::Dataset* streets = find_set(core::InputKind::Streets); nodes && streets) {
        report_references("streets",
                          core::check_street_references(nodes->nodes(), streets->streets(),
                                                        streets->files().front().path));
    }
    if (const core::Dataset* caps = find_set(core::InputKind::Capacities); nodes && caps) {
        report_references("capacities",
                          core::check_capacity_references(nodes->nodes(), caps->capacities(),
                                                          caps->files().front().path));
    }
    out << (errors == 0 ? "Resultado: datos válidos.\n"
                        : "Resultado: " + std::to_string(errors) + " archivo(s) con errores.\n");
    return errors == 0 ? kExitOk : kExitData;
}

}  // namespace urban::cli
