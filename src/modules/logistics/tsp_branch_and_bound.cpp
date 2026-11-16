// Módulo 4 – Logística operativa · tsp_branch_and_bound (STUB)
//
// Responsable: Yael (Lead Algorithm Engineer, Core 2).
// Rama: feature/tsp_branch_and_bound.
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.tsp_matrix() -> TspMatrix (n x n, diagonal 0, distancias >= 0;
//                            puede ser asimétrica). El reto pide n entre 10 y
//                            15: validar el rango y devolver
//                            ErrorCode::InvalidArgument si no se cumple.
// El recorrido inicia y termina en la primera etiqueta de la matriz.
//
// Salida esperada (AlgorithmOutput):
//   input_size      = {n = puntos, m = n·(n-1) arcos}
//   solution        = costo del recorrido óptimo y orden de visita (etiquetas)
//   metrics         = OBLIGATORIO: "pruned_branches" (ramas podadas) y
//                     "explored_nodes" (nodos del árbol de búsqueda visitados)
//
// Complejidad esperada (justificar en el PR):
//   Tiempo:  peor caso O(n! · n): sin poda efectiva se exploran todas las
//            permutaciones y la cota de cada nodo cuesta O(n) (O(n²) si se usa
//            reducción de matriz). La poda reduce mucho el caso típico, pero
//            no la cota asintótica del peor caso.
//   Espacio: O(n²) para la matriz + O(n) de la pila en búsqueda en
//            profundidad. Una búsqueda "best-first" con cola de prioridad
//            puede requerir memoria exponencial: justificar la elección.

#include "urban/modules/logistics.hpp"

namespace urban::modules::logistics {

core::Expected<core::AlgorithmOutput> run_tsp_branch_and_bound(const core::RunContext& /*ctx*/) {
    return core::not_implemented("tsp_branch_and_bound", "Módulo 4");
}

}  // namespace urban::modules::logistics
