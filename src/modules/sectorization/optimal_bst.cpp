// Módulo 5 – Sectorización · optimal_bst (STUB)
//
// Responsable: Yael (Lead Algorithm Engineer, Core 2).
// Rama: feature/optimal_bst.
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.colonies() -> ColonyRecord (nombre único, frecuencia >= 0)
// Las claves se ordenan por comparación de bytes UTF-8 (std::string::operator<);
// documentar si se usa otro orden.
//
// Salida esperada (AlgorithmOutput):
//   input_size      = {n = |colonias|, m = 0}
//   solution        = costo esperado de búsqueda del árbol óptimo, su
//                     estructura (raíz y subárboles) y el costo del ABB
//                     balanceado construido con las mismas claves
//   metrics         = OBLIGATORIO: "optimal_cost", "balanced_cost" y la mejora
//                     relativa, para la comparación que pide el reto
//
// Complejidad esperada (justificar en el PR):
//   Tiempo:  O(n³) con la programación dinámica clásica (Gilbert-Moore);
//            O(n²) con la optimización de Knuth (raíces monótonas).
//            El ABB balanceado: O(n log n) por el ordenamiento.
//   Espacio: O(n²) para las tablas de costo y raíces.

#include "urban/modules/sectorization.hpp"

namespace urban::modules::sectorization {

core::Expected<core::AlgorithmOutput> run_optimal_bst(const core::RunContext& /*ctx*/) {
    return core::not_implemented("optimal_bst", "Módulo 5");
}

}  // namespace urban::modules::sectorization
