#include "urban/core/registry.hpp"

#include <algorithm>
#include <stdexcept>

#include "urban/core/text.hpp"

namespace urban::core {

const char* to_string(ParamType type) noexcept {
    switch (type) {
        case ParamType::Integer: return "entero";
        case ParamType::Real: return "real";
        case ParamType::Text: return "texto";
    }
    return "texto";
}

// --- ParamMap ----------------------------------------------------------------

void ParamMap::set(std::string name, std::string value) {
    for (auto& entry : entries_) {
        if (entry.first == name) {
            entry.second = std::move(value);
            return;
        }
    }
    entries_.emplace_back(std::move(name), std::move(value));
}

bool ParamMap::has(std::string_view name) const noexcept {
    return std::any_of(entries_.begin(), entries_.end(),
                       [name](const auto& entry) { return entry.first == name; });
}

const std::string& ParamMap::text(std::string_view name) const {
    for (const auto& entry : entries_) {
        if (entry.first == name) {
            return entry.second;
        }
    }
    throw std::logic_error("parámetro no declarado o sin valor: " + std::string(name));
}

std::int64_t ParamMap::integer(std::string_view name) const {
    const auto value = parse_int64(text(name));
    if (!value) {
        throw std::logic_error("el parámetro '" + std::string(name) + "' no es entero");
    }
    return *value;
}

double ParamMap::real(std::string_view name) const {
    const auto value = parse_double(text(name));
    if (!value) {
        throw std::logic_error("el parámetro '" + std::string(name) + "' no es real");
    }
    return *value;
}

Status validate_param_value(const ParamSpec& spec, std::string_view value) {
    switch (spec.type) {
        case ParamType::Integer:
            if (!parse_int64(value)) {
                return make_error(ErrorCode::InvalidArgument,
                                  "el parámetro '" + spec.name + "' debe ser entero; se recibió '" +
                                      std::string(value) + "'");
            }
            break;
        case ParamType::Real:
            if (!parse_double(value)) {
                return make_error(ErrorCode::InvalidArgument,
                                  "el parámetro '" + spec.name +
                                      "' debe ser un número real (punto decimal); se recibió '" +
                                      std::string(value) + "'");
            }
            break;
        case ParamType::Text:
            if (trim(value).empty() || !is_valid_utf8(value)) {
                return make_error(ErrorCode::InvalidArgument,
                                  "el parámetro '" + spec.name + "' requiere texto UTF-8 no vacío");
            }
            break;
    }
    if (!spec.choices.empty()) {
        const std::string_view trimmed = trim(value);
        if (std::find(spec.choices.begin(), spec.choices.end(), trimmed) == spec.choices.end()) {
            std::string allowed;
            for (const std::string& choice : spec.choices) {
                allowed += allowed.empty() ? choice : " | " + choice;
            }
            return make_error(ErrorCode::InvalidArgument,
                              "el parámetro '" + spec.name + "' debe ser uno de: " + allowed +
                                  "; se recibió '" + std::string(value) + "'");
        }
    }
    return Status::success();
}

Expected<ParamMap> resolve_params(const std::vector<ParamSpec>& specs,
                                  const std::vector<std::pair<std::string, std::string>>& given) {
    ParamMap params;
    for (const auto& [name, value] : given) {
        // C++17 no permite capturar un structured binding en una lambda (es
        // extensión de C++20; Clang lo marca con -Wc++20-extensions): se captura
        // una referencia normal.
        const std::string& wanted = name;
        const auto spec = std::find_if(specs.begin(), specs.end(),
                                       [&wanted](const ParamSpec& s) { return s.name == wanted; });
        if (spec == specs.end()) {
            std::string known;
            for (const ParamSpec& s : specs) {
                known += known.empty() ? s.name : ", " + s.name;
            }
            return make_error(ErrorCode::InvalidArgument,
                              "parámetro desconocido '" + name + "'. Parámetros válidos: " +
                                  (known.empty() ? std::string("ninguno") : known));
        }
        if (params.has(name)) {
            return make_error(ErrorCode::InvalidArgument,
                              "el parámetro '" + name + "' se indicó más de una vez");
        }
        if (Status st = validate_param_value(*spec, value); !st) {
            return st.error();
        }
        params.set(name, std::string(trim(value)));
    }
    for (const ParamSpec& spec : specs) {
        if (params.has(spec.name)) {
            continue;
        }
        if (spec.required) {
            return make_error(ErrorCode::InvalidArgument,
                              "falta el parámetro requerido '" + spec.name + "' (" +
                                  to_string(spec.type) + "): " + spec.description +
                                  ". Usa --param " + spec.name + "=<valor>");
        }
        if (!spec.default_value.empty()) {
            params.set(spec.name, spec.default_value);
        }
    }
    return params;
}

// --- Registry ----------------------------------------------------------------

bool is_valid_identifier(std::string_view name) noexcept {
    if (name.empty() || name.front() < 'a' || name.front() > 'z') {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    });
}

Status Registry::add_module(ModuleInfo module) {
    if (!is_valid_identifier(module.key)) {
        return make_error(ErrorCode::InvalidArgument,
                          "clave de módulo inválida '" + module.key + "' (usa snake_case)");
    }
    if (module.title.empty()) {
        return make_error(ErrorCode::InvalidArgument,
                          "el módulo '" + module.key + "' no tiene título");
    }
    if (find_module(module.key) != nullptr) {
        return make_error(ErrorCode::InvalidArgument, "módulo duplicado: '" + module.key + "'");
    }
    modules_.push_back(std::make_unique<ModuleInfo>(std::move(module)));
    return Status::success();
}

Status Registry::add(AlgorithmInfo algorithm) {
    const std::string& name = algorithm.name;
    if (!is_valid_identifier(name)) {
        return make_error(ErrorCode::InvalidArgument,
                          "nombre de algoritmo inválido '" + name + "' (usa snake_case)");
    }
    if (find(name) != nullptr) {
        return make_error(ErrorCode::InvalidArgument, "algoritmo duplicado: '" + name + "'");
    }
    if (find_module(algorithm.module) == nullptr) {
        return make_error(ErrorCode::InvalidArgument, "el algoritmo '" + name +
                                                          "' pertenece al módulo no registrado '" +
                                                          algorithm.module + "'");
    }
    if (!algorithm.run) {
        return make_error(ErrorCode::InvalidArgument,
                          "el algoritmo '" + name + "' no tiene función run");
    }
    if (algorithm.description.empty() || algorithm.time_complexity.empty() ||
        algorithm.space_complexity.empty()) {
        return make_error(ErrorCode::InvalidArgument,
                          "el algoritmo '" + name +
                              "' debe declarar descripción y complejidad temporal y espacial");
    }
    for (std::size_t i = 0; i < algorithm.params.size(); ++i) {
        const ParamSpec& spec = algorithm.params[i];
        if (!is_valid_identifier(spec.name)) {
            return make_error(
                ErrorCode::InvalidArgument,
                "el algoritmo '" + name + "' declara un parámetro inválido '" + spec.name + "'");
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (algorithm.params[j].name == spec.name) {
                return make_error(ErrorCode::InvalidArgument,
                                  "el algoritmo '" + name + "' declara dos veces el parámetro '" +
                                      spec.name + "'");
            }
        }
        if (spec.required && !spec.default_value.empty()) {
            return make_error(
                ErrorCode::InvalidArgument,
                "el parámetro '" + spec.name + "' es requerido y no puede tener valor por defecto");
        }
        if (!spec.default_value.empty()) {
            if (Status st = validate_param_value(spec, spec.default_value); !st) {
                return st.error();
            }
        }
    }
    algorithms_.push_back(std::make_unique<AlgorithmInfo>(std::move(algorithm)));
    return Status::success();
}

const AlgorithmInfo* Registry::find(std::string_view name) const noexcept {
    for (const auto& algorithm : algorithms_) {
        if (algorithm->name == name) {
            return algorithm.get();
        }
    }
    return nullptr;
}

const ModuleInfo* Registry::find_module(std::string_view key) const noexcept {
    for (const auto& module : modules_) {
        if (module->key == key) {
            return module.get();
        }
    }
    return nullptr;
}

std::vector<const ModuleInfo*> Registry::modules() const {
    std::vector<const ModuleInfo*> out;
    out.reserve(modules_.size());
    for (const auto& module : modules_) {
        out.push_back(module.get());
    }
    std::stable_sort(out.begin(), out.end(), [](const ModuleInfo* a, const ModuleInfo* b) {
        return a->number < b->number;
    });
    return out;
}

std::vector<const AlgorithmInfo*> Registry::algorithms() const {
    std::vector<const AlgorithmInfo*> out;
    out.reserve(algorithms_.size());
    for (const auto& algorithm : algorithms_) {
        out.push_back(algorithm.get());
    }
    return out;
}

std::vector<const AlgorithmInfo*> Registry::algorithms_in(std::string_view module) const {
    std::vector<const AlgorithmInfo*> out;
    for (const auto& algorithm : algorithms_) {
        if (algorithm->module == module) {
            out.push_back(algorithm.get());
        }
    }
    return out;
}

Error not_implemented(std::string_view algorithm, std::string_view module_title) {
    return make_error(ErrorCode::NotImplemented,
                      "'" + std::string(algorithm) + "' aún no está implementado (stub del " +
                          std::string(module_title) +
                          "). Lo programa el ingeniero responsable en su rama feature/" +
                          std::string(algorithm) + ".");
}

}  // namespace urban::core
