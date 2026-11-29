#pragma once

// Ejecución de comandos compartida por el modo interactivo y el no interactivo.
// Nunca lanza: todo error se reporta en `err` con un código de salida.

#include <ostream>
#include <string>

#include "cli/args.hpp"
#include "urban/core/registry.hpp"
#include "urban/core/result.hpp"

namespace urban::cli {

// "Módulo 2 – Ruteo de emergencias"
std::string module_label(const core::ModuleInfo& module);

// Valida parámetros, carga entradas, mide `repeat` corridas y arma el Result.
// No exporta. Atrapa cualquier excepción del algoritmo y la convierte en Error.
core::Expected<core::Result> execute_run(const core::Registry& registry, const RunOptions& options);

// Error estándar al agotar la memoria: incluye el tope vigente y cómo ajustarlo.
// `during` describe el momento: "durante 'dijkstra'", "al cargar los datos"...
core::Error out_of_memory_error(const std::string& during);

void print_result(const core::Result& result, std::ostream& out);
void print_error(const core::Error& error, std::ostream& err);

int command_run(const core::Registry& registry, const RunOptions& options, std::ostream& out,
                std::ostream& err);
int command_list(const core::Registry& registry, const std::string& module, std::ostream& out,
                 std::ostream& err);
int command_validate(const RunOptions& options, std::ostream& out, std::ostream& err);

}  // namespace urban::cli
