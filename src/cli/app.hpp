#pragma once

// Punto de entrada testeable del CLI: arma el registro con todos los módulos y
// despacha el comando. main.cpp solo adapta argv/E-S de la plataforma.

#include <istream>
#include <ostream>
#include <string>
#include <vector>

namespace urban::cli {

// `args` excluye argv[0]. Devuelve el código de salida del proceso.
// `apply_process_limits`: aplica el tope de memoria al proceso (solo main.cpp;
// las pruebas lo dejan en false para no limitar al proceso de pruebas).
int run_app(const std::vector<std::string>& args, std::istream& in, std::ostream& out,
            std::ostream& err, bool apply_process_limits = false);

}  // namespace urban::cli
