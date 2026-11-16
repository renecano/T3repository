#pragma once

// Módulo 4 – Logística operativa.
// Algoritmos: knapsack_01, tsp_branch_and_bound.

#include "urban/core/registry.hpp"

namespace urban::modules {

inline constexpr const char* kLogisticsModule = "logistics";

core::Status register_logistics(core::Registry& registry);

namespace logistics {

core::Expected<core::AlgorithmOutput> run_knapsack_01(const core::RunContext& ctx);
core::Expected<core::AlgorithmOutput> run_tsp_branch_and_bound(const core::RunContext& ctx);

}  // namespace logistics
}  // namespace urban::modules
