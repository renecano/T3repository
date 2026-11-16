// Registro del Módulo 2 – Ruteo de emergencias.
// Para agregar un algoritmo: crea su .cpp en esta carpeta, agrégalo a
// CMakeLists.txt de esta carpeta y regístralo aquí. No toques main.cpp.

#include "urban/modules/routing.hpp"

namespace urban::modules {

namespace {

using core::InputKind;
using core::ParamSpec;
using core::ParamType;

core::AlgorithmInfo dijkstra_info() {
    core::AlgorithmInfo info;
    info.name = "dijkstra";
    info.module = kRoutingModule;
    info.description =
        "Ruta más corta entre dos nodos de la red vial (Dijkstra con min-heap propio)";
    info.time_complexity = "O((V + E) log V)";
    info.space_complexity = "O(V + E)";
    info.inputs = {InputKind::Nodes, InputKind::Streets};

    ParamSpec origin;
    origin.name = "origin";
    origin.type = ParamType::Integer;
    origin.description = "ID del nodo de origen (columna ID de nodos.csv)";
    ParamSpec destination;
    destination.name = "destination";
    destination.type = ParamType::Integer;
    destination.description = "ID del nodo de destino (columna ID de nodos.csv)";
    info.params = {origin, destination};

    info.run = &routing::run_dijkstra;
    return info;
}

core::AlgorithmInfo dag_shortest_path_info() {
    core::AlgorithmInfo info;
    info.name = "dag_shortest_path";
    info.module = kRoutingModule;
    info.description = "Camino mínimo o crítico (máximo) en un DAG usando orden topológico";
    info.time_complexity = "O(V + E)";
    info.space_complexity = "O(V + E)";
    info.inputs = {InputKind::Dag};

    ParamSpec source;
    source.name = "source";
    source.type = ParamType::Integer;
    source.description = "ID del nodo inicial (columna Origen_ID/Destino_ID de dag.csv)";
    ParamSpec target;
    target.name = "target";
    target.type = ParamType::Integer;
    target.required = false;
    target.description = "ID del nodo final; si se omite, se reportan todos los alcanzables";
    ParamSpec mode;
    mode.name = "mode";
    mode.type = ParamType::Text;
    mode.required = false;
    mode.default_value = "shortest";
    mode.choices = {"shortest", "critical"};
    mode.description = "shortest = camino mínimo; critical = camino crítico (máximo)";
    info.params = {source, target, mode};

    info.run = &routing::run_dag_shortest_path;
    return info;
}

}  // namespace

core::Status register_routing(core::Registry& registry) {
    core::ModuleInfo module;
    module.key = kRoutingModule;
    module.number = 2;
    module.title = "Ruteo de emergencias";
    if (core::Status st = registry.add_module(module); !st) {
        return st;
    }
    if (core::Status st = registry.add(dijkstra_info()); !st) {
        return st;
    }
    return registry.add(dag_shortest_path_info());
}

}  // namespace urban::modules
