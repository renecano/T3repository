#include "urban/core/platform.hpp"

#include <cstdint>
#include <cstdio>
#include <string>

#ifndef URBAN_VERSION
#define URBAN_VERSION "0.0.0"
#endif
#ifndef URBAN_BUILD_TYPE
#define URBAN_BUILD_TYPE ""
#endif

namespace urban::core {

namespace {

struct CivilDate {
    std::int64_t year;
    unsigned month;
    unsigned day;
};

// Días desde 1970-01-01 -> fecha civil (calendario gregoriano proléptico).
// Algoritmo de H. Hinnant, "chrono-Compatible Low-Level Date Algorithms".
CivilDate civil_from_days(std::int64_t days) noexcept {
    days += 719468;
    const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const auto doe = static_cast<std::uint64_t>(days - era * 146097);
    const std::uint64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const std::int64_t year = static_cast<std::int64_t>(yoe) + era * 400;
    const std::uint64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const std::uint64_t mp = (5 * doy + 2) / 153;
    const auto day = static_cast<unsigned>(doy - (153 * mp + 2) / 5 + 1);
    const auto month = static_cast<unsigned>(mp < 10 ? mp + 3 : mp - 9);
    return CivilDate{month <= 2 ? year + 1 : year, month, day};
}

std::string detect_compiler() {
#if defined(__clang__)
    return std::string("Clang ") + __clang_version__;
#elif defined(__GNUC__)
    return std::string("GCC ") + __VERSION__;
#elif defined(_MSC_VER)
    return "MSVC " + std::to_string(_MSC_FULL_VER);
#else
    return "desconocido";
#endif
}

std::string detect_platform() {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#else
    return "desconocida";
#endif
}

}  // namespace

std::filesystem::path path_from_utf8(std::string_view utf8) {
    // std::filesystem::u8path está obsoleta en C++20, pero es la vía portable
    // en C++17 para interpretar la cadena como UTF-8 también en Windows.
    return std::filesystem::u8path(utf8.begin(), utf8.end());
}

std::string path_to_utf8(const std::filesystem::path& path) {
    // En C++17 u8string() devuelve std::string con contenido UTF-8.
    return path.generic_u8string();
}

UtcTimestamp format_utc(std::chrono::system_clock::time_point time) {
    using namespace std::chrono;
    const auto ms_since_epoch = duration_cast<milliseconds>(time.time_since_epoch()).count();
    std::int64_t days = ms_since_epoch / 86400000;
    std::int64_t ms_of_day = ms_since_epoch % 86400000;
    if (ms_of_day < 0) {
        ms_of_day += 86400000;
        --days;
    }
    const CivilDate date = civil_from_days(days);
    const auto hour = static_cast<int>(ms_of_day / 3600000);
    const auto minute = static_cast<int>((ms_of_day / 60000) % 60);
    const auto second = static_cast<int>((ms_of_day / 1000) % 60);
    const auto millis = static_cast<int>(ms_of_day % 1000);
    const auto year = static_cast<long long>(date.year);
    const auto month = static_cast<int>(date.month);
    const auto day = static_cast<int>(date.day);

    char iso[64];
    char compact[64];
    std::snprintf(iso, sizeof(iso), "%04lld-%02d-%02dT%02d:%02d:%02d.%03dZ", year, month, day, hour,
                  minute, second, millis);
    std::snprintf(compact, sizeof(compact), "%04lld%02d%02dT%02d%02d%02d%03dZ", year, month, day,
                  hour, minute, second, millis);
    return UtcTimestamp{iso, compact};
}

UtcTimestamp utc_now() {
    return format_utc(std::chrono::system_clock::now());
}

const BuildInfo& build_info() {
    static const BuildInfo info{
        URBAN_VERSION, std::string(URBAN_BUILD_TYPE).empty() ? "desconocido" : URBAN_BUILD_TYPE,
        detect_compiler(), detect_platform()};
    return info;
}

}  // namespace urban::core
