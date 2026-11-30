// Pruebas del Union-Find propio de Kruskal (Módulo 3).
// Responsable: Vanessa Hermosillo.

#include "modules/infrastructure/union_find.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <random>
#include <vector>

namespace {

using urban::modules::infrastructure::UnionFind;

// Al inicio cada elemento es su propio grupo (su propio representante).
TEST(UnionFind, StartsWithSingletons) {
    UnionFind uf(5);
    for (std::size_t i = 0; i < 5; ++i) {
        EXPECT_EQ(uf.find(i), i);
    }
}

// Sin elementos no truena.
TEST(UnionFind, EmptyIsValid) {
    UnionFind uf(0);
    SUCCEED();
}

// unite junta dos grupos y regresa true; repetirla regresa false.
TEST(UnionFind, UniteJoinsOnce) {
    UnionFind uf(4);
    EXPECT_TRUE(uf.unite(0, 1));
    EXPECT_EQ(uf.find(0), uf.find(1));
    EXPECT_FALSE(uf.unite(0, 1));
    EXPECT_FALSE(uf.unite(1, 0));
    EXPECT_NE(uf.find(0), uf.find(2));  // 2 y 3 siguen solos
    EXPECT_NE(uf.find(2), uf.find(3));
}

// Juntar es transitivo: 0-1 y 1-2 ponen a 0 y 2 en el mismo grupo, y unir
// 0-2 después regresa false. Así detecta Kruskal que una calle cerraría un ciclo.
TEST(UnionFind, DetectsCycles) {
    UnionFind uf(3);
    EXPECT_TRUE(uf.unite(0, 1));
    EXPECT_TRUE(uf.unite(1, 2));
    EXPECT_EQ(uf.find(0), uf.find(2));
    EXPECT_FALSE(uf.unite(0, 2));
}

// Dos grupos grandes se juntan con una sola unión entre cualquier par.
TEST(UnionFind, MergesWholeGroups) {
    UnionFind uf(6);
    uf.unite(0, 1);
    uf.unite(1, 2);  // {0, 1, 2}
    uf.unite(3, 4);
    uf.unite(4, 5);  // {3, 4, 5}
    EXPECT_NE(uf.find(0), uf.find(5));

    EXPECT_TRUE(uf.unite(2, 3));
    for (std::size_t i = 1; i < 6; ++i) {
        EXPECT_EQ(uf.find(i), uf.find(0)) << i;
    }
}

// Un millón de elementos unidos en cadena (0-1, 1-2, ...): la unión por rango
// mantiene los árboles bajos, así que el find recursivo no desborda la pila.
TEST(UnionFind, LongChainDoesNotOverflow) {
    const std::size_t n = 1000000;
    UnionFind uf(n);
    for (std::size_t i = 0; i + 1 < n; ++i) {
        ASSERT_TRUE(uf.unite(i, i + 1));
    }
    const std::size_t root = uf.find(0);
    EXPECT_EQ(uf.find(n - 1), root);
    EXPECT_EQ(uf.find(n / 2), root);
}

// 3 000 elementos y 6 000 uniones al azar (semilla fija), comparados contra
// una referencia lenta pero obviamente correcta: una etiqueta de grupo por
// elemento que se reescribe completa en cada unión (O(n) por unión).
TEST(UnionFind, MatchesNaiveReferenceOnRandomUnions) {
    const std::size_t n = 3000;
    std::mt19937 rng(317);
    std::uniform_int_distribution<std::size_t> pick(0, n - 1);

    UnionFind uf(n);
    std::vector<std::size_t> label(n);
    for (std::size_t i = 0; i < n; ++i) {
        label[i] = i;
    }

    for (int step = 0; step < 6000; ++step) {
        const std::size_t a = pick(rng);
        const std::size_t b = pick(rng);
        const bool expected = label[a] != label[b];
        ASSERT_EQ(uf.unite(a, b), expected) << "paso " << step;
        if (expected) {
            const std::size_t old_label = label[b];
            for (std::size_t& l : label) {
                if (l == old_label) {
                    l = label[a];
                }
            }
        }

        // De vez en cuando revisa que "mismo grupo" coincida en pares al azar.
        if (step % 500 == 0) {
            for (int k = 0; k < 200; ++k) {
                const std::size_t x = pick(rng);
                const std::size_t y = pick(rng);
                ASSERT_EQ(uf.find(x) == uf.find(y), label[x] == label[y]);
            }
        }
    }
}

}  // namespace
