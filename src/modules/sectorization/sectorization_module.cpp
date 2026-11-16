// Registro del Módulo 5 – Sectorización.
// Para agregar un algoritmo: crea su .cpp en esta carpeta, agrégalo a
// CMakeLists.txt de esta carpeta y regístralo aquí. No toques main.cpp.

#include "urban/modules/sectorization.hpp"

namespace urban::modules {

namespace {

using core::InputKind;
using core::ParamSpec;
using core::ParamType;

core::AlgorithmInfo voronoi_info() {
    core::AlgorithmInfo info;
    info.name = "voronoi_locate";
    info.module = kSectorizationModule;
    info.description = "Ubica la celda de Voronoi (estación más cercana) de un punto de emergencia";
    info.time_complexity = "O(k) por consulta; O(k log k) si se construye el diagrama";
    info.space_complexity = "O(k)";
    info.inputs = {InputKind::Stations};

    ParamSpec lat;
    lat.name = "lat";
    lat.type = ParamType::Real;
    lat.description = "latitud del punto de emergencia (grados decimales WGS84)";
    ParamSpec lon;
    lon.name = "lon";
    lon.type = ParamType::Real;
    lon.description = "longitud del punto de emergencia (grados decimales WGS84)";
    info.params = {lat, lon};

    info.run = &sectorization::run_voronoi_locate;
    return info;
}

core::AlgorithmInfo optimal_bst_info() {
    core::AlgorithmInfo info;
    info.name = "optimal_bst";
    info.module = kSectorizationModule;
    info.description =
        "Árbol binario de búsqueda óptimo de colonias por frecuencia (Gilbert-Moore) vs. ABB "
        "balanceado";
    info.time_complexity = "O(n^3) (O(n^2) con la optimización de Knuth)";
    info.space_complexity = "O(n^2)";
    info.inputs = {InputKind::Colonies};
    info.run = &sectorization::run_optimal_bst;
    return info;
}

}  // namespace

core::Status register_sectorization(core::Registry& registry) {
    core::ModuleInfo module;
    module.key = kSectorizationModule;
    module.number = 5;
    module.title = "Sectorización";
    if (core::Status st = registry.add_module(module); !st) {
        return st;
    }
    if (core::Status st = registry.add(voronoi_info()); !st) {
        return st;
    }
    return registry.add(optimal_bst_info());
}

}  // namespace urban::modules
