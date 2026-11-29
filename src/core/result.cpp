#include "urban/core/result.hpp"

#include <fstream>
#include <string_view>
#include <system_error>

#include "urban/core/csv.hpp"
#include "urban/core/text.hpp"

namespace urban::core {

namespace fs = std::filesystem;

json::Value to_json(const Result& result) {
    json::Value files = json::array();
    for (const LoadedFile& file : result.dataset.files) {
        files.push_back(json::object({{"kind", input_kind_info(file.kind).key},
                                      {"path", file.path},
                                      {"rows", file.rows},
                                      {"synthetic", file.synthetic}}));
    }
    json::Value warnings = json::array();
    for (const std::string& warning : result.dataset.warnings) {
        warnings.push_back(warning);
    }
    json::Value params = json::object();
    for (const auto& [name, value] : result.params) {
        params.set(name, value);
    }
    json::Value samples = json::array();
    for (const double sample : result.timing.samples_ms) {
        samples.push_back(sample);
    }
    json::Value summary = json::array();
    for (const std::string& line : result.summary) {
        summary.push_back(line);
    }

    json::Value root = json::object();
    root.set("schema_version", kResultSchemaVersion);
    root.set("algorithm", result.algorithm);
    root.set("module", result.module);
    root.set("module_title", result.module_title);
    root.set("timestamp_utc", result.timestamp.iso8601);
    root.set("dataset", json::object({{"root", result.dataset.root},
                                      {"synthetic", result.dataset.synthetic},
                                      {"files", std::move(files)},
                                      {"warnings", std::move(warnings)}}));
    root.set("params", std::move(params));
    root.set("input_size", json::object({{"n", result.input_size.n}, {"m", result.input_size.m}}));
    root.set("timing", json::object({{"unit", "ms"},
                                     {"repetitions", result.timing.repetitions},
                                     {"warmup", result.timing.warmup},
                                     {"median", result.timing.median_ms},
                                     {"min", result.timing.min_ms},
                                     {"max", result.timing.max_ms},
                                     {"samples", std::move(samples)}}));
    root.set("load_ms", result.load_ms);
    root.set("estimated_bytes", result.estimated_bytes);
    root.set("metrics", json::Value(result.metrics));
    root.set("solution", result.solution);
    root.set("summary", std::move(summary));
    const MemoryLimit& limit = result.memory_limit;
    root.set("memory_limit",
             json::object({{"active", limit.active},
                           {"limit_mb", limit.active ? json::Value(limit.limit_mb) : json::Value()},
                           {"physical_mb",
                            limit.physical_mb > 0 ? json::Value(limit.physical_mb) : json::Value()},
                           {"source", to_string(limit.source)}}));
    root.set("environment", json::object({{"urban_os_version", result.environment.version},
                                          {"build_type", result.environment.build_type},
                                          {"compiler", result.environment.compiler},
                                          {"platform", result.environment.platform}}));
    return root;
}

const std::vector<std::string>& benchmark_columns() {
    static const std::vector<std::string> columns = {"timestamp_utc",
                                                     "algorithm",
                                                     "module",
                                                     "dataset",
                                                     "synthetic",
                                                     "n",
                                                     "m",
                                                     "repetitions",
                                                     "warmup",
                                                     "median_ms",
                                                     "min_ms",
                                                     "max_ms",
                                                     "load_ms",
                                                     "estimated_bytes",
                                                     "build_type",
                                                     "compiler",
                                                     "platform",
                                                     "json_file"};
    return columns;
}

Status write_result_json(const Result& result, const fs::path& file) {
    fs::path temp = file;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return make_error(ErrorCode::OutputError, "no se pudo crear el archivo de salida",
                              path_to_utf8(temp));
        }
        json::JsonWriter writer(out, 2);
        writer.value(to_json(result));
        out << '\n';
        out.flush();
        if (!out) {
            return make_error(ErrorCode::OutputError, "falló la escritura del JSON (¿disco lleno?)",
                              path_to_utf8(temp));
        }
    }
    std::error_code ec;
    fs::rename(temp, file, ec);
    if (ec) {
        fs::remove(temp, ec);
        return make_error(ErrorCode::OutputError, "no se pudo mover el JSON a su nombre final",
                          path_to_utf8(file));
    }
    return Status::success();
}

namespace {

std::string join_csv_row(const std::vector<std::string>& fields) {
    std::string line;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0) {
            line += ',';
        }
        line += csv_escape(fields[i]);
    }
    return line;
}

Status check_existing_header(const fs::path& csv_file) {
    auto reader = CsvReader::open(csv_file);
    if (!reader) {
        return make_error(ErrorCode::OutputError,
                          "benchmarks.csv existe pero no se puede leer: " + reader.error().message,
                          path_to_utf8(csv_file));
    }
    if (reader->header() != benchmark_columns()) {
        return make_error(ErrorCode::OutputError,
                          "benchmarks.csv tiene un encabezado distinto al esquema actual (v" +
                              std::to_string(kResultSchemaVersion) +
                              "). Renómbralo o muévelo antes de seguir midiendo",
                          path_to_utf8(csv_file));
    }
    return Status::success();
}

}  // namespace

Status append_benchmark_row(const Result& result, const fs::path& csv_file,
                            const std::string& json_file_name) {
    std::error_code ec;
    const bool exists = fs::exists(csv_file, ec) && fs::file_size(csv_file, ec) > 0;
    if (exists) {
        if (Status st = check_existing_header(csv_file); !st) {
            return st;
        }
    }
    std::ofstream out(csv_file, std::ios::out | std::ios::binary | std::ios::app);
    if (!out.is_open()) {
        return make_error(ErrorCode::OutputError, "no se pudo abrir benchmarks.csv para agregar",
                          path_to_utf8(csv_file));
    }
    if (!exists) {
        out << join_csv_row(benchmark_columns()) << '\n';
    }
    const std::vector<std::string> fields = {
        result.timestamp.iso8601,
        result.algorithm,
        result.module,
        result.dataset.root,
        result.dataset.synthetic ? "true" : "false",
        std::to_string(result.input_size.n),
        std::to_string(result.input_size.m),
        std::to_string(result.timing.repetitions),
        std::to_string(result.timing.warmup),
        json::format_number(result.timing.median_ms),
        json::format_number(result.timing.min_ms),
        json::format_number(result.timing.max_ms),
        json::format_number(result.load_ms),
        std::to_string(result.estimated_bytes),
        result.environment.build_type,
        result.environment.compiler,
        result.environment.platform,
        json_file_name,
    };
    out << join_csv_row(fields) << '\n';
    out.flush();
    if (!out) {
        return make_error(ErrorCode::OutputError, "falló la escritura de benchmarks.csv",
                          path_to_utf8(csv_file));
    }
    return Status::success();
}

Expected<ExportPaths> export_result(const Result& result, const fs::path& out_dir) {
    std::error_code ec;
    fs::create_directories(out_dir, ec);
    if (ec || !fs::is_directory(out_dir, ec)) {
        return make_error(ErrorCode::OutputError, "no se pudo crear el directorio de salida",
                          path_to_utf8(out_dir));
    }
    const std::string stem = result.algorithm + "_" + result.timestamp.compact;
    fs::path json_path = out_dir / path_from_utf8(stem + ".json");
    for (int suffix = 2; fs::exists(json_path, ec); ++suffix) {
        json_path = out_dir / path_from_utf8(stem + "_" + std::to_string(suffix) + ".json");
    }
    if (Status st = write_result_json(result, json_path); !st) {
        return st.error();
    }
    ExportPaths paths{json_path, out_dir / "benchmarks.csv"};
    if (Status st =
            append_benchmark_row(result, paths.benchmarks, path_to_utf8(json_path.filename()));
        !st) {
        return st.error();
    }
    return paths;
}

}  // namespace urban::core
