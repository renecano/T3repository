// Pruebas del min-heap propio de Dijkstra (Módulo 2).
// Responsable: Vanessa Hermosillo.

#include "modules/routing/min_heap.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <random>
#include <vector>

namespace {

using urban::modules::routing::HeapItem;
using urban::modules::routing::MinHeap;

// Saca todo del heap y regresa las distancias en el orden en que salieron.
std::vector<double> pop_all(MinHeap& heap) {
    std::vector<double> out;
    while (!heap.empty()) {
        out.push_back(heap.pop().distance);
    }
    return out;
}

// Un heap nuevo está vacío; push y pop cambian el tamaño.
TEST(MinHeap, EmptyAndSize) {
    MinHeap heap;
    EXPECT_TRUE(heap.empty());
    EXPECT_EQ(heap.size(), 0u);

    heap.push({4.0, 0});
    heap.push({2.0, 1});
    EXPECT_FALSE(heap.empty());
    EXPECT_EQ(heap.size(), 2u);

    heap.pop();
    EXPECT_EQ(heap.size(), 1u);
    heap.pop();
    EXPECT_TRUE(heap.empty());
}

// Lo que entra desordenado sale de menor a mayor.
TEST(MinHeap, PopsInAscendingOrder) {
    MinHeap heap;
    const std::vector<double> values = {50.0, 10.0, 40.0, 30.0, 20.0, 60.0, 5.0};
    for (std::size_t i = 0; i < values.size(); ++i) {
        heap.push({values[i], i});
    }

    std::vector<double> expected = values;
    std::sort(expected.begin(), expected.end());
    EXPECT_EQ(pop_all(heap), expected);
}

// Cada distancia sale junto con su nodo (los intercambios mueven la pareja completa).
TEST(MinHeap, KeepsEachNodeWithItsDistance) {
    MinHeap heap;
    heap.push({300.0, 7});
    heap.push({100.0, 3});
    heap.push({200.0, 5});

    HeapItem first = heap.pop();
    EXPECT_DOUBLE_EQ(first.distance, 100.0);
    EXPECT_EQ(first.node, 3u);
    HeapItem second = heap.pop();
    EXPECT_DOUBLE_EQ(second.distance, 200.0);
    EXPECT_EQ(second.node, 5u);
    HeapItem third = heap.pop();
    EXPECT_DOUBLE_EQ(third.distance, 300.0);
    EXPECT_EQ(third.node, 7u);
}

// Distancias repetidas: no se pierde ninguna.
TEST(MinHeap, HandlesRepeatedDistances) {
    MinHeap heap;
    heap.push({5.0, 0});
    heap.push({5.0, 1});
    heap.push({1.0, 2});
    heap.push({5.0, 3});
    EXPECT_EQ(pop_all(heap), (std::vector<double>{1.0, 5.0, 5.0, 5.0}));
}

// Mezclando push y pop (como en Dijkstra), siempre sale el menor que hay en ese momento.
TEST(MinHeap, InterleavedPushAndPop) {
    MinHeap heap;
    heap.push({5.0, 0});
    heap.push({3.0, 1});
    EXPECT_DOUBLE_EQ(heap.pop().distance, 3.0);

    heap.push({1.0, 2});
    heap.push({4.0, 3});
    EXPECT_DOUBLE_EQ(heap.pop().distance, 1.0);
    EXPECT_DOUBLE_EQ(heap.pop().distance, 4.0);
    EXPECT_DOUBLE_EQ(heap.pop().distance, 5.0);
    EXPECT_TRUE(heap.empty());
}

// 10 000 distancias al azar (semilla fija, siempre las mismas): el orden de
// salida debe ser igual al de ordenarlas con std::sort.
TEST(MinHeap, MatchesSortOnManyRandomValues) {
    std::mt19937 rng(12345);
    std::uniform_real_distribution<double> distance(0.0, 10000.0);

    MinHeap heap;
    std::vector<double> values;
    for (std::size_t i = 0; i < 10000; ++i) {
        const double d = distance(rng);
        values.push_back(d);
        heap.push({d, i});
    }

    std::sort(values.begin(), values.end());
    EXPECT_EQ(pop_all(heap), values);
}

}  // namespace
