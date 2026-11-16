#pragma once

// Módulo 5 – Sectorización.
// Algoritmos: voronoi_locate, optimal_bst.

#include "urban/core/registry.hpp"

namespace urban::modules {

inline constexpr const char* kSectorizationModule = "sectorization";

core::Status register_sectorization(core::Registry& registry);

namespace sectorization {

core::Expected<core::AlgorithmOutput> run_voronoi_locate(const core::RunContext& ctx);
core::Expected<core::AlgorithmOutput> run_optimal_bst(const core::RunContext& ctx);

}  // namespace sectorization
}  // namespace urban::modules
