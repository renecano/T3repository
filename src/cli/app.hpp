#pragma once

// Punto de entrada testeable del CLI: arma el registro con todos los módulos y
// despacha el comando. main.cpp solo adapta argv/E-S de la plataforma.

#include <istream>
#include <ostream>
#include <string>
#include <vector>

namespace urban::cli {

// `args` excluye argv[0]. Devuelve el código de salida del proceso.
int run_app(const std::vector<std::string>& args, std::istream& in, std::ostream& out,
            std::ostream& err);

}  // namespace urban::cli
