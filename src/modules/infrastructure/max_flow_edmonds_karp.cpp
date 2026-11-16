// Módulo 3 – Infraestructura y evacuación · max_flow_edmonds_karp (STUB)
//
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/max_flow_edmonds_karp.
// Usa la estructura de grafo compartida de Core 1 (lista de adyacencia propia).
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.nodes()       -> NodeRecord
//   ctx.data.capacities()  -> CapacityRecord (arco dirigido u->v, vehículos/hora)
//   ctx.params.integer("source"), ctx.params.integer("sink")
// calles.csv NO trae capacidades: la red de flujo viene de capacidades.csv
// (contrato en docs/data-contracts.md). Fuente decidida: OSM, carriles ×
// capacidad por carril según el tipo de vía (valores de referencia del Highway
// Capacity Manual); Data & QA genera el archivo.
//
// Salida esperada (AlgorithmOutput):
//   input_size      = {n = |nodos|, m = |arcos de capacidad|}
//   solution        = flujo máximo (vehículos/hora), flujo por arco y el corte mínimo
//   metrics         = p. ej. caminos aumentantes encontrados (BFS ejecutados)
//
// Complejidad esperada (justificar en el PR):
//   Tiempo:  O(V · E²): a lo más O(V · E) aumentos (cada BFS encuentra el
//            camino más corto en aristas) y cada BFS cuesta O(V + E).
//   Espacio: O(V + E): grafo residual con arcos inversos + cola y padres del BFS.

#include "urban/modules/infrastructure.hpp"

namespace urban::modules::infrastructure {

core::Expected<core::AlgorithmOutput> run_max_flow_edmonds_karp(const core::RunContext& /*ctx*/) {
    return core::not_implemented("max_flow_edmonds_karp", "Módulo 3");
}

}  // namespace urban::modules::infrastructure
