#pragma once

// Modo interactivo: menú de texto por módulo y algoritmo construido desde el
// registro. Lee de `in` (std::cin en producción, std::istringstream en
// pruebas). Fin de entrada (EOF / Ctrl+Z / Ctrl+D) termina limpio con código 0.

#include <istream>
#include <ostream>

#include "urban/core/registry.hpp"

namespace urban::cli {

int run_interactive(const core::Registry& registry, std::istream& in, std::ostream& out,
                    std::ostream& err);

}  // namespace urban::cli
