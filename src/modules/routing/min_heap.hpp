// Min-heap binario propio de Dijkstra (Módulo 2) · declaración.
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/dijkstra.
//
// El reto pide implementarlo a mano (no std::priority_queue).
// Se guarda en un arreglo: los hijos de la posición i están en 2i+1 y 2i+2, y
// su papá en (i-1)/2. Cada papá es menor o igual que sus hijos, así que el
// menor de todos siempre está en la posición 0.
//
// Tiempo:  push y pop O(log n) (a lo más recorren la altura del árbol);
//          empty y size O(1).
// Espacio: O(n), n = elementos guardados. En Dijkstra, con inserción perezosa,
//          n <= E.
#pragma once
#include <cstddef>
#include <vector>

namespace urban::modules::routing {

// Un elemento del heap: "llegar a `node` cuesta `distance`".
struct HeapItem {
    double distance;   // distancia desde el origen, en metros
    std::size_t node;  // posición en el grafo (no ID)
};

class MinHeap {
public:
    void push(HeapItem item);  // O(log n)
    HeapItem pop();            // saca el menor. O(log n). Precondición: !empty()
    bool empty() const;        // O(1)
    std::size_t size() const;  // O(1)

private:
    void sift_up(std::size_t i);    // sube el elemento i mientras sea menor que su papá
    void sift_down(std::size_t i);  // baja el elemento i mientras algún hijo sea menor
    std::vector<HeapItem> items_;   // el árbol guardado por niveles
};

}  // namespace urban::modules::routing
