#include "urban/core/timer.hpp"

#include <algorithm>

namespace urban::core {

TimingStats summarize(std::vector<double> samples_ms, std::size_t warmup) {
    TimingStats stats;
    stats.warmup = warmup;
    stats.repetitions = samples_ms.size();
    if (samples_ms.empty()) {
        return stats;
    }
    std::vector<double> sorted = samples_ms;
    std::sort(sorted.begin(), sorted.end());
    const std::size_t n = sorted.size();
    stats.min_ms = sorted.front();
    stats.max_ms = sorted.back();
    stats.median_ms = (n % 2 == 1) ? sorted[n / 2] : (sorted[n / 2 - 1] + sorted[n / 2]) / 2.0;
    stats.samples_ms = std::move(samples_ms);
    return stats;
}

}  // namespace urban::core
