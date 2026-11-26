// Min-heap binario propio de Dijkstra (Módulo 2) · implementación.
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/dijkstra.
#include "min_heap.hpp"
#include <cassert>
#include <utility>

namespace urban::modules::routing {

// Se agrega al final (el único lugar libre que no rompe el árbol) y se sube
// hasta su lugar. O(log n).
void MinHeap::push(HeapItem item) {
    items_.push_back(item);
    sift_up(items_.size() - 1);
}

// Mientras sea menor que su papá, se intercambian. Cada vuelta sube un nivel:
// como mucho log n vueltas.
void MinHeap::sift_up(std::size_t i) {
    while (i > 0) {
        const std::size_t parent = (i - 1) / 2;
        if (items_[i].distance < items_[parent].distance) {
            std::swap(items_[i], items_[parent]);  // el hijo es menor: sube
            i = parent;
        } else {
            return;  // ya está en su lugar
        }
    }
}

bool MinHeap::empty() const {
    return items_.empty();
}

std::size_t MinHeap::size() const {
    return items_.size();
}

// Saca el menor (posición 0). O(log n).
HeapItem MinHeap::pop() {
    assert(!empty());
    const HeapItem smallest = items_[0];

    // El último pasa a la posición 0 y se quita del final. No se borra la
    // posición 0 directamente: recorrer todo un lugar costaría O(n) y cambiaría
    // quién es hijo de quién (2i+1, 2i+2). Así el árbol sigue completo y solo
    // hay que acomodar un elemento.
    items_[0] = items_.back();
    items_.pop_back();

    // El que quedó arriba probablemente es grande: se baja hasta su lugar.
    if (!items_.empty()) {
        sift_down(0);
    }
    return smallest;
}

// Mientras algún hijo sea menor, se intercambia con el menor de los dos (así
// el nuevo papá es menor que ambos). Cada vuelta baja un nivel: como mucho
// log n vueltas.
void MinHeap::sift_down(std::size_t i) {
    while (true) {
        std::size_t smallest = i;
        const std::size_t left = 2 * i + 1;
        const std::size_t right = 2 * i + 2;

        // primero se revisa que el hijo exista, luego que sea menor
        if (left < items_.size() && items_[left].distance < items_[smallest].distance) {
            smallest = left;
        }
        if (right < items_.size() && items_[right].distance < items_[smallest].distance) {
            smallest = right;
        }

        // ningún hijo es menor: ya está en su lugar
        if (smallest == i) {
            return;
        }

        std::swap(items_[i], items_[smallest]);
        i = smallest;
    }
}

}  // namespace urban::modules::routing
