#pragma once

// Medición de tiempos con reloj monótono (std::chrono::steady_clock).
//
// `measure` ejecuta `warmup` corridas sin medir (calientan cachés y el
// asignador de memoria) y luego `repetitions` corridas medidas. Reporta
// mediana, mínimo y máximo en milisegundos; la mediana es robusta ante
// interrupciones del sistema operativo, por eso es la métrica principal.
//
// La variante con `prepare` lo llama antes de cada corrida, FUERA del reloj.
// El runner lo usa para liberar la salida de la corrida anterior antes de
// calcular la siguiente: así nunca conviven dos soluciones en memoria y su
// destrucción no se cuenta como tiempo del algoritmo.

#include <chrono>
#include <cstddef>
#include <utility>
#include <vector>

#include "urban/core/errors.hpp"

namespace urban::core {

static_assert(std::chrono::steady_clock::is_steady, "steady_clock debe ser monótono");

class Stopwatch {
public:
    Stopwatch() noexcept : start_(std::chrono::steady_clock::now()) {}

    void restart() noexcept { start_ = std::chrono::steady_clock::now(); }

    double elapsed_ms() const noexcept {
        const auto delta = std::chrono::steady_clock::now() - start_;
        return std::chrono::duration<double, std::milli>(delta).count();
    }

private:
    std::chrono::steady_clock::time_point start_;
};

struct TimingStats {
    std::size_t repetitions = 0;  // corridas medidas
    std::size_t warmup = 0;       // corridas de calentamiento (no medidas)
    double median_ms = 0.0;
    double min_ms = 0.0;
    double max_ms = 0.0;
    std::vector<double> samples_ms;  // en orden de ejecución
};

// Calcula mediana (promedio de los dos centrales si n es par), mínimo y máximo.
// Con `samples_ms` vacío devuelve todo en cero.
TimingStats summarize(std::vector<double> samples_ms, std::size_t warmup = 0);

// Límite superior razonable para --repeat (evita corridas de horas por error).
inline constexpr std::size_t kMaxRepetitions = 100000;

// Ejecuta fn() (que devuelve Status) `warmup` + `repetitions` veces; antes de
// cada una llama a prepare() sin medirlo. Se detiene en el primer error y lo
// devuelve.
template <typename Fn, typename Prepare>
Expected<TimingStats> measure(std::size_t repetitions, std::size_t warmup, Fn&& fn,
                              Prepare&& prepare) {
    if (repetitions == 0 || repetitions > kMaxRepetitions) {
        return make_error(
            ErrorCode::InvalidArgument,
            "el número de repeticiones debe estar entre 1 y " + std::to_string(kMaxRepetitions));
    }
    if (warmup > kMaxRepetitions) {
        return make_error(ErrorCode::InvalidArgument,
                          "el calentamiento no puede exceder " + std::to_string(kMaxRepetitions));
    }
    for (std::size_t i = 0; i < warmup; ++i) {
        prepare();
        Status status = fn();
        if (!status) {
            return status.error();
        }
    }
    std::vector<double> samples;
    samples.reserve(repetitions);
    for (std::size_t i = 0; i < repetitions; ++i) {
        prepare();
        Stopwatch watch;
        Status status = fn();
        const double elapsed = watch.elapsed_ms();
        if (!status) {
            return status.error();
        }
        samples.push_back(elapsed);
    }
    return summarize(std::move(samples), warmup);
}

// Igual, sin preparación entre corridas.
template <typename Fn>
Expected<TimingStats> measure(std::size_t repetitions, std::size_t warmup, Fn&& fn) {
    return measure(repetitions, warmup, std::forward<Fn>(fn), [] {});
}

}  // namespace urban::core
