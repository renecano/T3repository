#pragma once

// Módulo 3 – Infraestructura y evacuación.
// Algoritmos: kruskal, max_flow_edmonds_karp.

#include "urban/core/registry.hpp"

namespace urban::modules {

inline constexpr const char* kInfrastructureModule = "infrastructure";

core::Status register_infrastructure(core::Registry& registry);

namespace infrastructure {

core::Expected<core::AlgorithmOutput> run_kruskal(const core::RunContext& ctx);
core::Expected<core::AlgorithmOutput> run_max_flow_edmonds_karp(const core::RunContext& ctx);

}  // namespace infrastructure
}  // namespace urban::modules
