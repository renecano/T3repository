// Módulo 2 – Ruteo de emergencias · dijkstra (STUB)
//
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/dijkstra.
// Usa la estructura de grafo compartida de Core 1 (lista de adyacencia propia).
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.nodes()    -> NodeRecord   (ID, latitud, longitud, nombre)
//   ctx.data.streets()  -> StreetRecord (origen, destino, distancia_m, one_way)
//   ctx.params.integer("origin"), ctx.params.integer("destination")
// Interpretación de calles (SUPUESTO pendiente de confirmar con el profesor):
//   one_way = true -> solo origen->destino; one_way = false -> arcos en ambos
//   sentidos con la misma distancia (ver docs/data-contracts.md).
//
// Salida esperada (AlgorithmOutput):
//   input_size      = {n = |nodos|, m = |calles|}
//   estimated_bytes = memoria de lista de adyacencia + distancias + heap
//   solution        = distancia total (m) y ruta como lista de IDs, o
//                     indicación explícita de "sin ruta" si no es alcanzable
//   metrics         = p. ej. nodos extraídos del heap, relajaciones
//
// Complejidad esperada (justificar en el PR):
//   Tiempo:  O((V + E) log V) con min-heap binario: cada nodo se extrae una
//            vez y cada relajación inserta en el heap en O(log V).
//   Espacio: O(V + E): lista de adyacencia O(V + E), distancias y
//            predecesores O(V), heap O(E) con inserción perezosa.
//
// Requisitos del reto: min-heap y lista de adyacencia propios (no
// std::priority_queue). Pesos negativos no aplican (distancias > 0).

#include "urban/modules/routing.hpp"

namespace urban::modules::routing {

core::Expected<core::AlgorithmOutput> run_dijkstra(const core::RunContext& /*ctx*/) {
    return core::not_implemented("dijkstra", "Módulo 2");
}

}  // namespace urban::modules::routing
