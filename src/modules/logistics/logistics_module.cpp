// Registro del Módulo 4 – Logística operativa.
// Para agregar un algoritmo: crea su .cpp en esta carpeta, agrégalo a
// CMakeLists.txt de esta carpeta y regístralo aquí. No toques main.cpp.

#include "urban/modules/logistics.hpp"

namespace urban::modules {

namespace {

using core::InputKind;
using core::ParamSpec;
using core::ParamType;

core::AlgorithmInfo knapsack_info() {
    core::AlgorithmInfo info;
    info.name = "knapsack_01";
    info.module = kLogisticsModule;
    info.description =
        "Selección de suministros que maximiza el valor sin exceder la capacidad (mochila 0/1)";
    info.time_complexity = "O(n * W)";
    info.space_complexity = "O(n * W)";
    info.inputs = {InputKind::Supplies};

    ParamSpec capacity;
    capacity.name = "capacity";
    capacity.type = ParamType::Integer;
    capacity.description = "capacidad del vehículo en kilogramos (entero > 0)";
    info.params = {capacity};

    info.run = &logistics::run_knapsack_01;
    return info;
}

core::AlgorithmInfo tsp_info() {
    core::AlgorithmInfo info;
    info.name = "tsp_branch_and_bound";
    info.module = kLogisticsModule;
    info.description =
        "Ruta de reparto óptima que visita cada punto una vez (TSP por ramificación y poda)";
    info.time_complexity = "O(n! * n) peor caso";
    info.space_complexity = "O(n^2)";
    info.inputs = {InputKind::TspMatrix};
    info.run = &logistics::run_tsp_branch_and_bound;
    return info;
}

}  // namespace

core::Status register_logistics(core::Registry& registry) {
    core::ModuleInfo module;
    module.key = kLogisticsModule;
    module.number = 4;
    module.title = "Logística operativa";
    if (core::Status st = registry.add_module(module); !st) {
        return st;
    }
    if (core::Status st = registry.add(knapsack_info()); !st) {
        return st;
    }
    return registry.add(tsp_info());
}

}  // namespace urban::modules
