// Benchmark de Dijkstra con heap (motor, Core 1) contra sin heap (referencia
// de QA) · Data & QA (Alberto Guillen). Lo usa scripts/bench.py.
//
//   urban_qa_bench_dijkstra --impl heap|naive|build (--input <dir> | --dense <n>)
//                           [--weights random|adversarial] [--seed 42] [--repeat 5] [--warmup 1]
//
// Siempre mide el PEOR caso: se agrega en memoria una esquina aislada como
// destino, así que ambos recorren todo lo alcanzable desde el origen (el primer
// nodo). Los archivos no se modifican. --dense arma en memoria un grafo
// completo de n esquinas (E = n(n-1)/2 calles de doble sentido) con pesos al
// azar de 1-1000 m, o "adversarial": w(i,i+1) = 1 y w(i,j) = 2n - 2i si j > i+1.
// Así las esquinas se fijan en orden 0,1,2,... y cada una MEJORA la distancia de
// todas las siguientes (i + 2n - 2i baja con i): Θ(V²) inserciones al heap.
//
// Salida (una línea): impl,n,m,muestra_ms;muestra_ms;...
// Cada muestra incluye armar el grafo, igual que `urban_os run dijkstra`;
// --impl build mide solo eso, para separar el costo O(V + E) del algoritmo.

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "naive_dijkstra.hpp"
#include "urban/core/loaders.hpp"
#include "urban/core/registry.hpp"
#include "urban/modules/graph.hpp"
#include "urban/modules/routing.hpp"

namespace {

using namespace urban::core;

Dataset dense_graph(std::size_t n, unsigned seed, bool adversarial) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> length(1, 1000);
    std::vector<NodeRecord> nodes;
    for (std::size_t i = 0; i < n; ++i) {
        nodes.push_back({static_cast<NodeId>(i + 1), 19.0, -99.0, "", 0});
    }
    std::vector<StreetRecord> streets;
    streets.reserve(n * (n - 1) / 2);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            const double weight = !adversarial ? length(rng)
                                  : j == i + 1 ? 1.0
                                               : static_cast<double>(2 * n - 2 * i);
            streets.push_back({nodes[i].id, nodes[j].id, weight, false, 0});
        }
    }
    Dataset data;
    data.set_nodes(std::move(nodes));
    data.set_streets(std::move(streets));
    return data;
}

int usage() {
    std::cerr
        << "uso: urban_qa_bench_dijkstra --impl heap|naive|build (--input <dir> | --dense <n>) "
           "[--weights random|adversarial] [--seed S] [--repeat R] [--warmup W]\n";
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    std::string impl;
    std::string input;
    std::string weights = "random";
    std::size_t dense = 0;
    unsigned seed = 42;
    int repeat = 5;
    int warmup = 1;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string key = argv[i];
        const std::string value = argv[i + 1];
        if (key == "--impl") {
            impl = value;
        } else if (key == "--input") {
            input = value;
        } else if (key == "--dense") {
            dense = std::strtoull(value.c_str(), nullptr, 10);
        } else if (key == "--weights") {
            weights = value;
        } else if (key == "--seed") {
            seed = static_cast<unsigned>(std::strtoul(value.c_str(), nullptr, 10));
        } else if (key == "--repeat") {
            repeat = std::atoi(value.c_str());
        } else if (key == "--warmup") {
            warmup = std::atoi(value.c_str());
        } else {
            return usage();
        }
    }
    if ((impl != "heap" && impl != "naive" && impl != "build") || input.empty() == (dense < 2) ||
        repeat < 1 || warmup < 0 || (weights != "random" && weights != "adversarial")) {
        return usage();
    }

    Dataset data;
    if (!input.empty()) {
        auto loaded = load_dataset({input, {}}, {InputKind::Nodes, InputKind::Streets});
        if (!loaded) {
            std::cerr << format_error(loaded.error()) << '\n';
            return 3;
        }
        data = std::move(*loaded);
    } else {
        data = dense_graph(dense, seed, weights == "adversarial");
    }

    // Peor caso: destino aislado (inalcanzable), agregado solo en memoria.
    std::vector<NodeRecord> nodes = data.nodes();
    NodeId isolated = 0;
    for (const NodeRecord& node : nodes) {
        isolated = std::max(isolated, node.id);
    }
    ++isolated;
    nodes.push_back({isolated, 0.0, 0.0, "", 0});
    data.set_nodes(std::move(nodes));
    const NodeId origin = data.nodes().front().id;

    std::vector<double> samples;
    for (int run = 0; run < warmup + repeat; ++run) {
        const auto start = std::chrono::steady_clock::now();
        bool reachable = false;
        if (impl == "heap") {
            ParamMap params;
            params.set("origin", std::to_string(origin));
            params.set("destination", std::to_string(isolated));
            auto out = urban::modules::routing::run_dijkstra(RunContext{data, params});
            if (!out) {
                std::cerr << format_error(out.error()) << '\n';
                return 1;
            }
            reachable = out->solution.find("reachable")->as_bool();
        } else {
            auto g = urban::modules::graph::Graph::build(data.nodes(), data.streets());
            if (!g) {
                std::cerr << format_error(g.error()) << '\n';
                return 1;
            }
            if (impl == "naive") {
                reachable =
                    urban::qa::naive_dijkstra(*g, g->index_of(origin), g->index_of(isolated)) <
                    std::numeric_limits<double>::infinity();
            }
        }
        const std::chrono::duration<double, std::milli> elapsed =
            std::chrono::steady_clock::now() - start;
        if (reachable) {
            std::cerr << "error: el destino aislado salió alcanzable\n";
            return 1;
        }
        if (run >= warmup) {
            samples.push_back(elapsed.count());
        }
    }

    std::cout << impl << ',' << data.nodes().size() << ',' << data.streets().size() << ',';
    for (std::size_t i = 0; i < samples.size(); ++i) {
        std::cout << (i ? ";" : "") << samples[i];
    }
    std::cout << '\n';
    return 0;
}
