// Union-Find propio de Kruskal (Módulo 3) · declaración.
// Responsable: Vanessa Hermosillo (Lead Algorithm Engineer, Core 1).
// Rama: feature/kruskal.
//
// El reto pide implementarlo a mano.
// Guarda grupos disjuntos de posiciones 0..n-1. Cada grupo es un árbol: cada
// elemento apunta a su papá (parent) y el representante se apunta a sí mismo.
// Dos elementos están en el mismo grupo si tienen el mismo representante.
// Unión por rango + compresión de caminos: cada operación es O(α(n)), casi
// constante.
//
// Tiempo:  constructor O(n); find y unite O(α(n)) amortizado.
// Espacio: O(n).
#pragma once
#include <cstddef>
#include <vector>

namespace urban::modules::infrastructure {

class UnionFind {
public:
    explicit UnionFind(std::size_t n);  // n grupos de un elemento cada uno. O(n)

    std::size_t find(std::size_t x);  // representante del grupo de x. O(α(n))
    // Junta los grupos de a y b. Regresa false si ya estaban juntos. O(α(n))
    bool unite(std::size_t a, std::size_t b);

private:
    std::vector<std::size_t> parent_;  // papá de cada elemento
    std::vector<std::size_t> rank_;    // cota de la altura del árbol de cada representante
};

}  // namespace urban::modules::infrastructure
