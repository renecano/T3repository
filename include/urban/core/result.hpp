#pragma once

// Resultado completo de una corrida y su exportación.
//
// Salidas (esquema en docs/data-contracts.md, sección "Salidas"):
//   - <out>/<algoritmo>_<timestamp>.json  -> un archivo por corrida
//   - <out>/benchmarks.csv                -> una fila por corrida (acumulativo)
// La escritura del JSON es atómica (archivo temporal + rename) para que una
// interrupción nunca deje un JSON truncado.

#include <cstddef>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "urban/core/errors.hpp"
#include "urban/core/json_writer.hpp"
#include "urban/core/loaders.hpp"
#include "urban/core/memory_limit.hpp"
#include "urban/core/platform.hpp"
#include "urban/core/registry.hpp"
#include "urban/core/timer.hpp"

namespace urban::core {

// Versión del esquema de salida; súbela si cambian campos o columnas.
// v2: agrega `memory_limit` (tope de memoria aplicado al proceso).
inline constexpr int kResultSchemaVersion = 2;

struct DatasetInfo {
    std::string root;
    std::vector<LoadedFile> files;
    bool synthetic = false;
    std::vector<std::string> warnings;
};

struct Result {
    std::string algorithm;
    std::string module;        // clave: routing, infrastructure...
    std::string module_title;  // "Módulo 2 – Ruteo de emergencias"
    UtcTimestamp timestamp;
    DatasetInfo dataset;
    std::vector<std::pair<std::string, std::string>> params;
    InputSize input_size;
    TimingStats timing;
    double load_ms = 0.0;  // ingesta + validación (una vez, fuera de las repeticiones)
    std::size_t estimated_bytes = 0;
    json::Object metrics;
    json::Value solution;
    std::vector<std::string> summary;
    BuildInfo environment;
    MemoryLimit memory_limit;  // tope de memoria vigente durante la corrida
};

json::Value to_json(const Result& result);

// Columnas de benchmarks.csv, en orden.
const std::vector<std::string>& benchmark_columns();

// Escribe el JSON de forma atómica.
Status write_result_json(const Result& result, const std::filesystem::path& file);

// Agrega una fila a benchmarks.csv (crea el archivo con encabezado si no existe;
// falla si existe con un encabezado distinto para no mezclar esquemas).
Status append_benchmark_row(const Result& result, const std::filesystem::path& csv_file,
                            const std::string& json_file_name);

struct ExportPaths {
    std::filesystem::path json;
    std::filesystem::path benchmarks;
};

// Crea `out_dir` si hace falta, escribe <algoritmo>_<timestamp>.json (con sufijo
// _2, _3... si ya existiera) y agrega la fila a benchmarks.csv.
Expected<ExportPaths> export_result(const Result& result, const std::filesystem::path& out_dir);

}  // namespace urban::core
