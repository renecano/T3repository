// Registro del Módulo 3 – Infraestructura y evacuación.
// Para agregar un algoritmo: crea su .cpp en esta carpeta, agrégalo a
// CMakeLists.txt de esta carpeta y regístralo aquí. No toques main.cpp.

#include "urban/modules/infrastructure.hpp"

namespace urban::modules {

namespace {

using core::InputKind;
using core::ParamSpec;
using core::ParamType;

core::AlgorithmInfo kruskal_info() {
    core::AlgorithmInfo info;
    info.name = "kruskal";
    info.module = kInfrastructureModule;
    info.description =
        "Árbol de expansión mínima de la red vial y presupuesto total (Kruskal + Union-Find)";
    info.time_complexity = "O(E log E)";
    info.space_complexity = "O(V + E)";
    info.inputs = {InputKind::Nodes, InputKind::Streets};
    info.run = &infrastructure::run_kruskal;
    return info;
}

core::AlgorithmInfo max_flow_info() {
    core::AlgorithmInfo info;
    info.name = "max_flow_edmonds_karp";
    info.module = kInfrastructureModule;
    info.description = "Flujo máximo de evacuación entre fuente y sumidero (Edmonds-Karp)";
    info.time_complexity = "O(V * E^2)";
    info.space_complexity = "O(V + E)";
    info.inputs = {InputKind::Nodes, InputKind::Capacities};

    ParamSpec source;
    source.name = "source";
    source.type = ParamType::Integer;
    source.description = "ID del nodo fuente (zona a evacuar, columna ID de nodos.csv)";
    ParamSpec sink;
    sink.name = "sink";
    sink.type = ParamType::Integer;
    sink.description = "ID del nodo sumidero (refugio o salida, columna ID de nodos.csv)";
    info.params = {source, sink};

    info.run = &infrastructure::run_max_flow_edmonds_karp;
    return info;
}

}  // namespace

core::Status register_infrastructure(core::Registry& registry) {
    core::ModuleInfo module;
    module.key = kInfrastructureModule;
    module.number = 3;
    module.title = "Infraestructura y evacuación";
    if (core::Status st = registry.add_module(module); !st) {
        return st;
    }
    if (core::Status st = registry.add(kruskal_info()); !st) {
        return st;
    }
    return registry.add(max_flow_info());
}

}  // namespace urban::modules
