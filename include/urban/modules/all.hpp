#pragma once

// Registro de todos los módulos del equipo. Solo cambia si se agrega un
// módulo completo; agregar un algoritmo nunca toca este archivo.

#include "urban/core/registry.hpp"

namespace urban::modules {

core::Status register_all_modules(core::Registry& registry);

}  // namespace urban::modules
