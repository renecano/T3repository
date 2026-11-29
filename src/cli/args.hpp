#pragma once

// Parseo de argumentos del modo no interactivo (para QA y CI).
//
//   urban_os                                   -> menú interactivo
//   urban_os list [--module <clave|número>]
//   urban_os run <algoritmo> [--input <dir>] [--file <tipo>=<ruta>]...
//                [--param <clave>=<valor>]... [--repeat N] [--warmup N]
//                [--out <dir>] [--no-export]
//   urban_os validate [--input <dir>] [--file <tipo>=<ruta>]...
//   urban_os help | --help | -h
//   urban_os version | --version

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "urban/core/errors.hpp"

namespace urban::cli {

inline constexpr const char* kDefaultInputDir = "data/sample";
inline constexpr const char* kDefaultOutputDir = "output";
inline constexpr std::size_t kDefaultRepeat = 5;
inline constexpr std::size_t kDefaultWarmup = 0;

using KeyValue = std::pair<std::string, std::string>;

struct RunOptions {
    std::string algorithm;
    std::string input_dir = kDefaultInputDir;
    std::vector<KeyValue> files;   // --file tipo=ruta
    std::vector<KeyValue> params;  // --param clave=valor
    std::size_t repeat = kDefaultRepeat;
    std::size_t warmup = kDefaultWarmup;
    std::string out_dir = kDefaultOutputDir;
    bool export_results = true;
};

enum class CommandKind { Interactive, Help, Version, List, Validate, Run };

struct Command {
    CommandKind kind = CommandKind::Interactive;
    RunOptions run;                              // run y validate (input_dir, files)
    std::string module;                          // list --module
    std::optional<std::uint64_t> max_memory_mb;  // --max-memory-mb (opción global)
};

// `args` excluye el nombre del programa (argv[0]).
core::Expected<Command> parse_args(const std::vector<std::string>& args);

std::string usage();

// Códigos de salida del proceso (documentados en README y en `help`).
inline constexpr int kExitOk = 0;
inline constexpr int kExitInternal = 1;
inline constexpr int kExitUsage = 2;
inline constexpr int kExitData = 3;
inline constexpr int kExitNotImplemented = 4;
inline constexpr int kExitAlgorithm = 5;
inline constexpr int kExitOutput = 6;
inline constexpr int kExitOutOfMemory = 7;

int exit_code_for(core::ErrorCode code) noexcept;

}  // namespace urban::cli
