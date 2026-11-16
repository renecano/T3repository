// Módulo 4 – Logística operativa · knapsack_01 (STUB)
//
// Responsable: Yael (Lead Algorithm Engineer, Core 2).
// Rama: feature/knapsack_01.
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.supplies()           -> SupplyRecord (id, nombre, peso_kg entero > 0, valor >= 0)
//   ctx.params.integer("capacity") -> W en kg. Validar W > 0 y devolver
//                                    ErrorCode::InvalidArgument si no.
//
// Salida esperada (AlgorithmOutput):
//   input_size      = {n = |suministros|, m = W}
//   estimated_bytes = tamaño de la tabla de programación dinámica
//   solution        = valor máximo, peso usado y lista de IDs seleccionados
//
// Complejidad esperada (justificar en el PR):
//   Tiempo:  O(n · W): una celda de la tabla por (artículo, capacidad).
//   Espacio: O(n · W) para reconstruir la selección (O(W) si solo se
//            pidiera el valor). Es pseudo-polinomial: depende del valor
//            numérico de W, no de su tamaño en bits. Documentar el límite
//            de memoria para W grandes (laptop de 8 GB).

#include "urban/modules/logistics.hpp"

namespace urban::modules::logistics {

core::Expected<core::AlgorithmOutput> run_knapsack_01(const core::RunContext& /*ctx*/) {
    return core::not_implemented("knapsack_01", "Módulo 4");
}

}  // namespace urban::modules::logistics
