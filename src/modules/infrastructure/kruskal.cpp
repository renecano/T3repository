// Módulo 3 – Infraestructura y evacuación · kruskal (STUB)
//
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/kruskal.
// Usa la estructura de grafo compartida de Core 1 (lista de adyacencia propia).
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.nodes()    -> NodeRecord
//   ctx.data.streets()  -> StreetRecord (el MST ignora el sentido: grafo no dirigido)
// Aristas paralelas: el par 1<->7 de data/sample aparece dos veces (900 m y
// 950 m); Kruskal las maneja de forma natural al ordenar por peso.
//
// Salida esperada (AlgorithmOutput):
//   input_size      = {n = |nodos|, m = |calles|}
//   solution        = aristas del MST y presupuesto total (suma de pesos, metros);
//                     si la red no es conexa, el bosque de expansión y sus componentes
//   metrics         = p. ej. aristas descartadas por formar ciclo
//
// Complejidad esperada (justificar en el PR):
//   Tiempo:  O(E log E) por el ordenamiento de aristas; las operaciones de
//            Union-Find con unión por rango + compresión de caminos cuestan
//            O(E · α(V)), casi lineal.
//   Espacio: O(V + E): copia ordenable de aristas O(E) + padres/rangos O(V).
//
// Requisito del reto: Union-Find propio.

#include "urban/modules/infrastructure.hpp"

namespace urban::modules::infrastructure {

core::Expected<core::AlgorithmOutput> run_kruskal(const core::RunContext& /*ctx*/) {
    return core::not_implemented("kruskal", "Módulo 3");
}

}  // namespace urban::modules::infrastructure
