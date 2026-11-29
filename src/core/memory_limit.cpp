#include "urban/core/memory_limit.hpp"

#include <cstdlib>

#include "urban/core/text.hpp"

#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <sys/resource.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#include <sys/types.h>
#endif

namespace urban::core {

namespace {

constexpr std::uint64_t kBytesPerMb = 1024ULL * 1024ULL;

MemoryLimit& state() {
    static MemoryLimit limit;
    return limit;
}

std::string mb_text(std::uint64_t mb) {
    return std::to_string(mb) + " MB";
}

}  // namespace

const char* to_string(MemoryLimitSource source) noexcept {
    switch (source) {
        case MemoryLimitSource::NotApplied: return "not_applied";
        case MemoryLimitSource::Default: return "default";
        case MemoryLimitSource::Flag: return "flag";
        case MemoryLimitSource::Environment: return "env";
        case MemoryLimitSource::Disabled: return "disabled";
        case MemoryLimitSource::Sanitizers: return "sanitizers";
        case MemoryLimitSource::Unsupported: return "unsupported";
        case MemoryLimitSource::Unavailable: return "unavailable";
    }
    return "not_applied";
}

std::optional<std::uint64_t> parse_memory_limit_mb(std::string_view text) noexcept {
    const auto value = parse_int64(text);
    if (!value || *value < 0) {
        return std::nullopt;
    }
    const auto mb = static_cast<std::uint64_t>(*value);
    if (mb != 0 && (mb < kMinMemoryLimitMb || mb > kMaxMemoryLimitMb)) {
        return std::nullopt;
    }
    return mb;
}

Expected<MemoryLimit> plan_memory_limit(const MemoryLimitRequest& request,
                                        std::uint64_t physical_mb, bool sanitizers,
                                        bool platform_supported) {
    MemoryLimit plan;
    plan.physical_mb = physical_mb;

    // 1) Origen y valor pedidos (el entorno se valida aunque luego no se use,
    //    para que un valor mal escrito nunca pase desapercibido).
    std::optional<std::uint64_t> env_mb;
    if (request.env_value) {
        env_mb = parse_memory_limit_mb(*request.env_value);
        if (!env_mb) {
            return make_error(
                ErrorCode::InvalidArgument,
                std::string(kMemoryLimitEnvVar) + " debe ser 0 (sin tope) o un entero de " +
                    std::to_string(kMinMemoryLimitMb) + " a " + std::to_string(kMaxMemoryLimitMb) +
                    " MB; se recibió '" + *request.env_value + "'");
        }
    }
    if (request.flag_mb) {
        plan.source = MemoryLimitSource::Flag;
        plan.limit_mb = *request.flag_mb;
    } else if (env_mb) {
        plan.source = MemoryLimitSource::Environment;
        plan.limit_mb = *env_mb;
    } else {
        plan.source = MemoryLimitSource::Default;
        plan.limit_mb = physical_mb * kDefaultMemoryPercent / 100;
    }

    // 2) Situaciones que desactivan el tope.
    if (sanitizers) {
        plan.source = MemoryLimitSource::Sanitizers;
        plan.limit_mb = 0;
        return plan;
    }
    if (!platform_supported) {
        plan.source = MemoryLimitSource::Unsupported;
        plan.limit_mb = 0;
        return plan;
    }
    if (plan.limit_mb == 0) {
        if (plan.source == MemoryLimitSource::Default) {
            plan.source = MemoryLimitSource::Unavailable;
            plan.detail = "no se pudo detectar la RAM física";
        } else {
            plan.source = MemoryLimitSource::Disabled;
        }
        return plan;
    }
    plan.active = true;
    return plan;
}

const MemoryLimit& apply_memory_limit(const MemoryLimit& plan) {
    MemoryLimit& current = state();
    if (current.source != MemoryLimitSource::NotApplied) {
        return current;  // una sola vez por proceso
    }
    current = plan;
    if (!plan.active) {
        return current;
    }
    const std::uint64_t bytes = plan.limit_mb * kBytesPerMb;
#if defined(_WIN32)
    // El handle se queda abierto toda la vida del proceso: cerrar el job no
    // quita el límite, pero conservarlo deja claro que el tope sigue vigente.
    static HANDLE job = nullptr;
    job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    info.ProcessMemoryLimit = static_cast<SIZE_T>(bytes);
    if (job == nullptr ||
        !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info)) ||
        !AssignProcessToJobObject(job, GetCurrentProcess())) {
        current.active = false;
        current.source = MemoryLimitSource::Unavailable;
        current.detail =
            "Windows rechazó el Job Object (error " + std::to_string(GetLastError()) + ")";
    }
#elif defined(__linux__)
    rlimit limit{};
    if (getrlimit(RLIMIT_AS, &limit) == 0) {
        const auto wanted = static_cast<rlim_t>(bytes);
        limit.rlim_cur =
            (limit.rlim_max != RLIM_INFINITY && limit.rlim_max < wanted) ? limit.rlim_max : wanted;
        if (setrlimit(RLIMIT_AS, &limit) == 0) {
            current.limit_mb = static_cast<std::uint64_t>(limit.rlim_cur) / kBytesPerMb;
            return current;
        }
    }
    current.active = false;
    current.source = MemoryLimitSource::Unavailable;
    current.detail = std::string("setrlimit(RLIMIT_AS) falló: ") + std::strerror(errno);
#else
    (void)bytes;
    current.active = false;
    current.source = MemoryLimitSource::Unsupported;
#endif
    return current;
}

const MemoryLimit& current_memory_limit() noexcept {
    return state();
}

std::optional<std::string> memory_limit_env_value() {
#if defined(_MSC_VER)
    // getenv dispara C4996 con /W4; _dupenv_s es la variante segura de MSVC.
    char* buffer = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&buffer, &length, kMemoryLimitEnvVar) != 0 || buffer == nullptr) {
        return std::nullopt;
    }
    std::string value(buffer);
    std::free(buffer);
    return value;
#else
    const char* value = std::getenv(kMemoryLimitEnvVar);
    if (value == nullptr) {
        return std::nullopt;
    }
    return std::string(value);
#endif
}

std::uint64_t physical_memory_mb() noexcept {
#if defined(_WIN32)
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) {
        return static_cast<std::uint64_t>(status.ullTotalPhys) / kBytesPerMb;
    }
    return 0;
#elif defined(__linux__)
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long page_size = sysconf(_SC_PAGE_SIZE);
    if (pages <= 0 || page_size <= 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(pages) * static_cast<std::uint64_t>(page_size) / kBytesPerMb;
#elif defined(__APPLE__)
    std::uint64_t bytes = 0;
    std::size_t size = sizeof(bytes);
    if (sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) == 0) {
        return bytes / kBytesPerMb;
    }
    return 0;
#else
    return 0;
#endif
}

bool sanitizers_enabled() noexcept {
#if defined(URBAN_SANITIZERS_ENABLED) || defined(__SANITIZE_ADDRESS__)
    return true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
    return true;
#else
    return false;
#endif
#else
    return false;
#endif
}

bool memory_limit_supported() noexcept {
#if defined(_WIN32) || defined(__linux__)
    return true;
#else
    return false;
#endif
}

std::string describe(const MemoryLimit& limit) {
    switch (limit.source) {
        case MemoryLimitSource::Default:
            return mb_text(limit.limit_mb) + " (" + std::to_string(kDefaultMemoryPercent) +
                   " % de " + mb_text(limit.physical_mb) + " de RAM)";
        case MemoryLimitSource::Flag: return mb_text(limit.limit_mb) + " (--max-memory-mb)";
        case MemoryLimitSource::Environment:
            return mb_text(limit.limit_mb) + " (" + kMemoryLimitEnvVar + ")";
        case MemoryLimitSource::Disabled: return "sin tope (desactivado con 0)";
        case MemoryLimitSource::Sanitizers: return "sin tope (compilación con sanitizers)";
        case MemoryLimitSource::Unsupported: return "sin tope (no soportado en esta plataforma)";
        case MemoryLimitSource::Unavailable:
            return "sin tope (no se pudo aplicar: " + limit.detail + ")";
        case MemoryLimitSource::NotApplied: return "sin tope (no aplicado en este proceso)";
    }
    return "sin tope";
}

}  // namespace urban::core
