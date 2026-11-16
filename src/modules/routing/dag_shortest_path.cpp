// Módulo 2 – Ruteo de emergencias · dag_shortest_path (STUB)
//
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/dag_shortest_path.
// Usa la estructura de grafo compartida de Core 1 (lista de adyacencia propia).
// Revisión e integración: René Cano (Integration Architect).
//
// Entradas (ya validadas por el núcleo):
//   ctx.data.dag_edges() -> DagEdgeRecord (origen, destino, peso)
//   ctx.params.integer("source")
//   ctx.params.has("target") ? ctx.params.integer("target") : todos los alcanzables
//   ctx.params.text("mode")  -> "shortest" (camino mínimo) | "critical" (máximo)
// Modelo: dependencias de obras públicas como "actividad en la arista".
//   Cada fila u->v es una actividad o dependencia; Peso = duración en días.
//   mode=critical da el camino crítico (duración mínima del proyecto).
//   En mode=critical una duración negativa es InvalidArgument (el cargador
//   la acepta porque en mode=shortest es válida).
// Los IDs de dag.csv son propios de ese archivo (no se cruzan con nodos.csv).
//
// DETECCIÓN DE CICLOS (obligatoria por contrato): el núcleo NO verifica
// aciclicidad. Si el orden topológico (Kahn: quedan vértices con grado de
// entrada > 0; DFS: arista de retroceso) no cubre todos los vértices, regresar
// ErrorCode::AlgorithmError (código de salida 5) con un mensaje que nombre al
// menos un vértice del ciclo y cuántos vértices quedaron sin ordenar, p. ej.
// "dag.csv contiene un ciclo: 3 vértices sin orden topológico (incluye 12)".
// Nunca un resultado parcial.
// Nota: data/sample/calles.csv tiene ciclos dirigidos (ver
// docs/data-findings.md), por eso este algoritmo usa dag.csv.
//
// Salida esperada (AlgorithmOutput):
//   input_size      = {n = |vértices|, m = |arcos|}
//   solution        = costo y camino (lista de IDs) por destino, y el orden topológico
//   metrics         = p. ej. vértices alcanzables desde source
//
// Complejidad esperada (justificar en el PR):
//   Tiempo:  O(V + E): orden topológico O(V + E) + una relajación por arco.
//   Espacio: O(V + E): lista de adyacencia, grados de entrada, distancias,
//            predecesores y la cola/pila del orden topológico.

#include "urban/modules/routing.hpp"

namespace urban::modules::routing {

core::Expected<core::AlgorithmOutput> run_dag_shortest_path(const core::RunContext& /*ctx*/) {
    return core::not_implemented("dag_shortest_path", "Módulo 2");
}

}  // namespace urban::modules::routing
