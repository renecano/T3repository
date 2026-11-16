#include "urban/core/records.hpp"

#include <stdexcept>

namespace urban::core {

const std::vector<InputKindInfo>& input_kinds() {
    static const std::vector<InputKindInfo> kinds = {
        {InputKind::Nodes, "nodes", "nodos.csv", "nodos de la red vial"},
        {InputKind::Streets, "streets", "calles.csv", "calles (aristas con distancia y sentido)"},
        {InputKind::Capacities, "capacities", "capacidades.csv",
         "capacidades de la red de evacuación (vehículos/hora)"},
        {InputKind::Dag, "dag", "dag.csv", "grafo dirigido acíclico ponderado"},
        {InputKind::Supplies, "supplies", "suministros.csv", "suministros para la mochila 0/1"},
        {InputKind::TspMatrix, "tsp_matrix", "matriz_tsp.csv", "matriz de distancias para el TSP"},
        {InputKind::Stations, "stations", "estaciones.csv", "estaciones de emergencia"},
        {InputKind::Colonies, "colonies", "colonias.csv", "colonias con frecuencia de consulta"},
    };
    return kinds;
}

const InputKindInfo& input_kind_info(InputKind kind) {
    for (const InputKindInfo& info : input_kinds()) {
        if (info.kind == kind) {
            return info;
        }
    }
    throw std::logic_error("InputKind sin registrar en input_kinds()");
}

std::optional<InputKind> parse_input_kind(std::string_view key) {
    for (const InputKindInfo& info : input_kinds()) {
        if (key == info.key) {
            return info.kind;
        }
    }
    return std::nullopt;
}

}  // namespace urban::core
