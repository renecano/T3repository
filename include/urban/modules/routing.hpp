#pragma once

// Módulo 2 – Ruteo de emergencias.
// Algoritmos: dijkstra, dag_shortest_path.

#include "urban/core/registry.hpp"

namespace urban::modules {

inline constexpr const char* kRoutingModule = "routing";

// Registra el módulo y sus algoritmos. Único punto que se toca al agregar
// un algoritmo de este módulo (junto con su .cpp y el CMakeLists de la carpeta).
core::Status register_routing(core::Registry& registry);

namespace routing {

core::Expected<core::AlgorithmOutput> run_dijkstra(const core::RunContext& ctx);
core::Expected<core::AlgorithmOutput> run_dag_shortest_path(const core::RunContext& ctx);

}  // namespace routing
}  // namespace urban::modules
