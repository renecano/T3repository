// Union-Find propio de Kruskal (Módulo 3) · implementación.
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/kruskal.
#include "union_find.hpp"

#include <utility>  // std::swap

namespace urban::modules::infrastructure {

// Al inicio cada elemento es su propio grupo: se apunta a sí mismo. O(n).
UnionFind::UnionFind(std::size_t n) : parent_(n), rank_(n, 0) {
    for (std::size_t i = 0; i < n; ++i) {
        parent_[i] = i;
    }
}

// Sube por los papás hasta el representante (el que se apunta a sí mismo).
// Compresión de caminos: de regreso, cada elemento visitado queda apuntando
// directo al representante, así el siguiente find es casi inmediato. La
// recursión es segura: con unión por rango la altura es a lo más log2(n).
std::size_t UnionFind::find(std::size_t x) {
    if (x != parent_[x]) {
        parent_[x] = find(parent_[x]);
    }
    return parent_[x];
}

// Unión por rango: el árbol más bajo se cuelga del más alto, así la altura
// no crece. Solo si los dos tenían el mismo rango, el nuevo crece en 1.
bool UnionFind::unite(std::size_t a, std::size_t b) {
    std::size_t root_a = find(a);
    std::size_t root_b = find(b);
    if (root_a == root_b) {
        return false;  // ya estaban en el mismo grupo
    }
    if (rank_[root_a] < rank_[root_b]) {
        std::swap(root_a, root_b);  // root_a queda como el más alto (o igual)
    }
    parent_[root_b] = root_a;
    if (rank_[root_a] == rank_[root_b]) {
        ++rank_[root_a];
    }
    return true;
}

}  // namespace urban::modules::infrastructure
