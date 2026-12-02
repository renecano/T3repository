// Módulo 5 – Sectorización · voronoi_locate.
//
// Responsable: Yael (Lead Algorithm Engineer, Core 2).
// Rama: feature/voronoi_locate.
// Revisión e integración: René Cano (Integration Architect).
//
// Dos recorridos sobre las estaciones: O(k) tiempo y O(1) espacio adicional.

#include <cmath>
#include <limits>

#include "urban/modules/sectorization.hpp"

namespace urban::modules::sectorization {

core::Expected<core::AlgorithmOutput> run_voronoi_locate(const core::RunContext& ctx) {
    const double lat = ctx.params.real("lat");
    const double lon = ctx.params.real("lon");
    if (!(lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0)) {
        return core::make_error(core::ErrorCode::InvalidArgument,
                                "lat debe estar en [-90, 90] y lon en [-180, 180]");
    }

    const auto& stations = ctx.data.stations();
    if (stations.empty()) {
        return core::make_error(core::ErrorCode::AlgorithmError, "no hay estaciones para asignar");
    }

    constexpr double radians_per_degree = 3.14159265358979323846 / 180.0;
    constexpr double meters_per_degree = 6371008.8 * radians_per_degree;
    double latitude_sum = 0.0;
    for (const auto& station : stations) {
        latitude_sum += station.latitude;
    }
    const double reference_latitude = latitude_sum / static_cast<double>(stations.size());
    const double longitude_scale =
        std::abs(reference_latitude) == 90.0
            ? 0.0
            : meters_per_degree * std::cos(reference_latitude * radians_per_degree);

    // Proyección equirectangular local con el punto de emergencia como origen.
    // Se comparan distancias cuadradas; en empate gana el ID menor por bytes.
    const core::StationRecord* best = &stations.front();
    double best_squared = std::numeric_limits<double>::infinity();
    for (const auto& station : stations) {
        const double x = std::remainder(station.longitude - lon, 360.0) * longitude_scale;
        const double y = (station.latitude - lat) * meters_per_degree;
        const double squared = x * x + y * y;
        if (squared < best_squared || (squared == best_squared && station.id < best->id)) {
            best = &station;
            best_squared = squared;
        }
    }

    const double distance = std::sqrt(best_squared);
    core::AlgorithmOutput out;
    out.input_size = {stations.size(), 0};
    out.estimated_bytes = 0;  // Sin estructuras dinámicas de trabajo.
    out.solution = core::json::object({{"station_id", best->id},
                                       {"station_name", best->name},
                                       {"station_type", best->category},
                                       {"distance_m", distance}});
    out.summary = {"Estación asignada: " + best->id + " · " + best->name,
                   "Distancia: " + core::json::format_number(distance) + " m"};
    return out;
}

}  // namespace urban::modules::sectorization
