#include "urban/core/loaders.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <stdexcept>
#include <system_error>
#include <tuple>

#include "urban/core/csv.hpp"
#include "urban/core/platform.hpp"
#include "urban/core/text.hpp"
#include "urban/core/timer.hpp"

namespace urban::core {

namespace fs = std::filesystem;

namespace {

// --- Utilidades comunes ------------------------------------------------------

std::string join(const std::vector<std::string>& items, std::string_view sep) {
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out += sep;
        }
        out += items[i];
    }
    return out;
}

// Índices de las columnas requeridas, en el orden pedido.
Expected<std::vector<std::size_t>> require_columns(const CsvReader& reader,
                                                   std::initializer_list<std::string_view> names) {
    std::vector<std::size_t> indices;
    std::vector<std::string> missing;
    for (const std::string_view name : names) {
        if (const auto index = reader.find_column(name)) {
            indices.push_back(*index);
        } else {
            missing.emplace_back(name);
        }
    }
    if (!missing.empty()) {
        return make_error(ErrorCode::ValidationError,
                          "faltan columnas requeridas: " + join(missing, ", ") +
                              ". Encabezado encontrado: " + join(reader.header(), ","),
                          reader.source(), 1);
    }
    return indices;
}

Error field_error(const CsvReader& reader, std::string_view column, std::string_view value,
                  std::string_view expected) {
    return make_error(ErrorCode::ValidationError,
                      "columna '" + std::string(column) + "': valor '" + std::string(value) +
                          "' inválido; se esperaba " + std::string(expected),
                      reader.source(), reader.row_line());
}

Error row_error(const CsvReader& reader, std::string message) {
    return make_error(ErrorCode::ValidationError, std::move(message), reader.source(),
                      reader.row_line());
}

Error empty_file_error(const CsvReader& reader) {
    return make_error(ErrorCode::ValidationError,
                      "el archivo no tiene filas de datos (solo encabezado)", reader.source(), 0);
}

Expected<std::int64_t> read_int(const CsvReader& reader, std::string_view column,
                                const std::string& raw, std::string_view expected) {
    if (const auto value = parse_int64(raw)) {
        return *value;
    }
    return field_error(reader, column, raw, expected);
}

Expected<double> read_real(const CsvReader& reader, std::string_view column, const std::string& raw,
                           std::string_view expected) {
    if (const auto value = parse_double(raw)) {
        return *value;
    }
    return field_error(reader, column, raw, expected);
}

Expected<std::string> read_text(const CsvReader& reader, std::string_view column,
                                const std::string& raw, bool allow_empty) {
    std::string value(trim(raw));
    if (!is_valid_utf8(value)) {
        return row_error(reader, "columna '" + std::string(column) +
                                     "': el texto no es UTF-8 válido (convierte el archivo a "
                                     "UTF-8; p. ej. los CSV del DENUE suelen venir en Latin-1)");
    }
    if (!allow_empty && value.empty()) {
        return row_error(reader,
                         "columna '" + std::string(column) + "': el valor no puede estar vacío");
    }
    return value;
}

Status check_coordinates(const CsvReader& reader, double latitude, double longitude,
                         const std::string& raw_lat, const std::string& raw_lon) {
    if (latitude < -90.0 || latitude > 90.0) {
        return field_error(reader, columns::kLatitude, raw_lat, "una latitud en [-90, 90]");
    }
    if (longitude < -180.0 || longitude > 180.0) {
        return field_error(reader, columns::kLongitude, raw_lon, "una longitud en [-180, 180]");
    }
    return Status::success();
}

// Recorta la lista de advertencias a kMaxDetailedWarnings + una línea resumen.
void cap_warnings(std::vector<std::string>& warnings) {
    if (warnings.size() <= kMaxDetailedWarnings) {
        return;
    }
    const std::size_t extra = warnings.size() - kMaxDetailedWarnings;
    warnings.resize(kMaxDetailedWarnings);
    warnings.push_back("... y " + std::to_string(extra) + " advertencias más del mismo archivo");
}

std::string location(const std::string& source, std::size_t line) {
    return source + ":" + std::to_string(line);
}

// Detecta claves repetidas. `keys` = (clave, línea). Devuelve la primera
// repetición como Error si `fatal`, o agrega advertencias si no.
template <typename Key>
Status check_unique(std::vector<std::pair<Key, std::size_t>> keys, const std::string& source,
                    const std::string& what, bool fatal, std::vector<std::string>& warnings,
                    std::string (*describe)(const Key&)) {
    std::sort(keys.begin(), keys.end());
    for (std::size_t i = 1; i < keys.size(); ++i) {
        if (keys[i].first == keys[i - 1].first) {
            const std::string message = what + " repetido " + describe(keys[i].first) +
                                        " (líneas " + std::to_string(keys[i - 1].second) + " y " +
                                        std::to_string(keys[i].second) + ")";
            if (fatal) {
                return make_error(ErrorCode::ValidationError, message, source, keys[i].second);
            }
            warnings.push_back(location(source, keys[i].second) + ": " + message);
        }
    }
    return Status::success();
}

std::string describe_id(const NodeId& id) {
    return std::to_string(id);
}
std::string describe_text(const std::string& text) {
    return "'" + text + "'";
}
std::string describe_arc(const std::pair<NodeId, NodeId>& arc) {
    return std::to_string(arc.first) + " -> " + std::to_string(arc.second);
}
std::string describe_point(const std::pair<double, double>& point) {
    return "(" + std::to_string(point.first) + ", " + std::to_string(point.second) + ")";
}

// Plantilla común de lectura: abre, exige columnas y procesa fila por fila.
template <typename Record, typename ParseRow>
Expected<Loaded<std::vector<Record>>> load_table(const fs::path& path,
                                                 std::initializer_list<std::string_view> required,
                                                 ParseRow&& parse_row) {
    auto reader = CsvReader::open(path);
    if (!reader) {
        return reader.error();
    }
    auto cols = require_columns(*reader, required);
    if (!cols) {
        return cols.error();
    }
    Loaded<std::vector<Record>> loaded;
    CsvRow row;
    for (;;) {
        auto more = reader->next(row);
        if (!more) {
            return more.error();
        }
        if (!*more) {
            break;
        }
        Expected<Record> record = parse_row(*reader, *cols, row);
        if (!record) {
            return record.error();
        }
        record->source_line = reader->row_line();
        loaded.data.push_back(std::move(record.value()));
    }
    if (loaded.data.empty()) {
        return empty_file_error(*reader);
    }
    return loaded;
}

// Arcos dirigidos (origen, destino, línea) -> advertencias por arcos repetidos.
void warn_duplicate_arcs(std::vector<std::pair<std::pair<NodeId, NodeId>, std::size_t>> arcs,
                         const std::string& source, std::vector<std::string>& warnings) {
    (void)check_unique<std::pair<NodeId, NodeId>>(std::move(arcs), source,
                                                  "arco dirigido (posible arista paralela)", false,
                                                  warnings, &describe_arc);
}

Expected<std::vector<std::string>> check_references(
    const std::vector<NodeRecord>& nodes,
    const std::vector<std::tuple<NodeId, NodeId, std::size_t>>& arcs, const std::string& source,
    const std::string& relation) {
    std::vector<NodeId> ids;
    ids.reserve(nodes.size());
    for (const NodeRecord& node : nodes) {
        ids.push_back(node.id);
    }
    std::sort(ids.begin(), ids.end());
    std::vector<bool> referenced(ids.size(), false);

    std::size_t missing_count = 0;
    std::optional<Error> first_missing;
    const auto lookup = [&](NodeId id, std::string_view column, std::size_t line) {
        const auto it = std::lower_bound(ids.begin(), ids.end(), id);
        if (it != ids.end() && *it == id) {
            referenced[static_cast<std::size_t>(it - ids.begin())] = true;
            return;
        }
        ++missing_count;
        if (!first_missing) {
            first_missing = make_error(ErrorCode::ValidationError,
                                       "columna '" + std::string(column) + "': el nodo " +
                                           std::to_string(id) + " no existe en el archivo de nodos",
                                       source, line);
        }
    };
    for (const auto& [origin, destination, line] : arcs) {
        lookup(origin, columns::kOrigin, line);
        lookup(destination, columns::kDestination, line);
    }
    if (first_missing) {
        Error error = *first_missing;
        if (missing_count > 1) {
            error.message +=
                " (" + std::to_string(missing_count) + " referencias inválidas en total)";
        }
        return error;
    }

    std::vector<std::string> warnings;
    std::vector<std::string> isolated;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (!referenced[i]) {
            isolated.push_back(std::to_string(ids[i]));
        }
    }
    if (!isolated.empty()) {
        const std::size_t total = isolated.size();
        if (isolated.size() > kMaxDetailedWarnings) {
            isolated.resize(kMaxDetailedWarnings);
            isolated.emplace_back("...");
        }
        warnings.push_back(std::to_string(total) + " nodo(s) sin " + relation +
                           " (aislados): " + join(isolated, ", "));
    }
    return warnings;
}

}  // namespace

// --- Cargadores --------------------------------------------------------------

Expected<Loaded<std::vector<NodeRecord>>> load_nodes(const fs::path& path) {
    using namespace columns;
    auto loaded = load_table<NodeRecord>(
        path, {kNodeId, kLatitude, kLongitude, kName},
        [](const CsvReader& reader, const std::vector<std::size_t>& c,
           const CsvRow& row) -> Expected<NodeRecord> {
            NodeRecord record;
            auto id = read_int(reader, kNodeId, row[c[0]], "un entero (ID de nodo)");
            if (!id) return id.error();
            auto lat = read_real(reader, kLatitude, row[c[1]], "un número real (grados)");
            if (!lat) return lat.error();
            auto lon = read_real(reader, kLongitude, row[c[2]], "un número real (grados)");
            if (!lon) return lon.error();
            if (Status st = check_coordinates(reader, *lat, *lon, row[c[1]], row[c[2]]); !st) {
                return st.error();
            }
            auto name = read_text(reader, kName, row[c[3]], true);
            if (!name) return name.error();
            record.id = *id;
            record.latitude = *lat;
            record.longitude = *lon;
            record.name = std::move(name.value());
            return record;
        });
    if (!loaded) {
        return loaded.error();
    }
    const std::string source = path_to_utf8(path);
    std::vector<std::pair<NodeId, std::size_t>> ids;
    std::vector<std::pair<std::pair<double, double>, std::size_t>> points;
    ids.reserve(loaded->data.size());
    points.reserve(loaded->data.size());
    for (const NodeRecord& node : loaded->data) {
        ids.emplace_back(node.id, node.source_line);
        points.emplace_back(std::make_pair(node.latitude, node.longitude), node.source_line);
    }
    if (Status st = check_unique<NodeId>(std::move(ids), source, "ID de nodo", true,
                                         loaded->warnings, &describe_id);
        !st) {
        return st.error();
    }
    (void)check_unique<std::pair<double, double>>(std::move(points), source, "coordenada", false,
                                                  loaded->warnings, &describe_point);
    cap_warnings(loaded->warnings);
    return loaded;
}

Expected<Loaded<std::vector<StreetRecord>>> load_streets(const fs::path& path) {
    using namespace columns;
    auto loaded = load_table<StreetRecord>(
        path, {kOrigin, kDestination, kDistance, kOneWay},
        [](const CsvReader& reader, const std::vector<std::size_t>& c,
           const CsvRow& row) -> Expected<StreetRecord> {
            StreetRecord record;
            auto origin = read_int(reader, kOrigin, row[c[0]], "un entero (ID de nodo)");
            if (!origin) return origin.error();
            auto destination = read_int(reader, kDestination, row[c[1]], "un entero (ID de nodo)");
            if (!destination) return destination.error();
            auto distance = read_real(reader, kDistance, row[c[2]], "un número real > 0 (metros)");
            if (!distance) return distance.error();
            if (*distance <= 0.0) {
                return field_error(reader, kDistance, row[c[2]], "un número real > 0 (metros)");
            }
            const auto one_way = parse_bool(row[c[3]]);
            if (!one_way) {
                return field_error(reader, kOneWay, row[c[3]], "True/False (o 1/0)");
            }
            if (*origin == *destination) {
                return row_error(reader, "lazo: origen y destino son el mismo nodo (" +
                                             std::to_string(*origin) + ")");
            }
            record.origin = *origin;
            record.destination = *destination;
            record.distance_m = *distance;
            record.one_way = *one_way;
            return record;
        });
    if (!loaded) {
        return loaded.error();
    }
    // Un tramo de doble sentido equivale a dos arcos dirigidos.
    std::vector<std::pair<std::pair<NodeId, NodeId>, std::size_t>> arcs;
    arcs.reserve(loaded->data.size() * 2);
    for (const StreetRecord& street : loaded->data) {
        arcs.push_back({{street.origin, street.destination}, street.source_line});
        if (!street.one_way) {
            arcs.push_back({{street.destination, street.origin}, street.source_line});
        }
    }
    warn_duplicate_arcs(std::move(arcs), path_to_utf8(path), loaded->warnings);
    cap_warnings(loaded->warnings);
    return loaded;
}

Expected<Loaded<std::vector<CapacityRecord>>> load_capacities(const fs::path& path) {
    using namespace columns;
    auto loaded = load_table<CapacityRecord>(
        path, {kOrigin, kDestination, kCapacity},
        [](const CsvReader& reader, const std::vector<std::size_t>& c,
           const CsvRow& row) -> Expected<CapacityRecord> {
            CapacityRecord record;
            auto origin = read_int(reader, kOrigin, row[c[0]], "un entero (ID de nodo)");
            if (!origin) return origin.error();
            auto destination = read_int(reader, kDestination, row[c[1]], "un entero (ID de nodo)");
            if (!destination) return destination.error();
            auto capacity =
                read_real(reader, kCapacity, row[c[2]], "un número real > 0 (vehículos/hora)");
            if (!capacity) return capacity.error();
            if (*capacity <= 0.0) {
                return field_error(reader, kCapacity, row[c[2]],
                                   "un número real > 0 (vehículos/hora)");
            }
            if (*origin == *destination) {
                return row_error(reader, "lazo: origen y destino son el mismo nodo (" +
                                             std::to_string(*origin) + ")");
            }
            record.origin = *origin;
            record.destination = *destination;
            record.capacity = *capacity;
            return record;
        });
    if (!loaded) {
        return loaded.error();
    }
    std::vector<std::pair<std::pair<NodeId, NodeId>, std::size_t>> arcs;
    arcs.reserve(loaded->data.size());
    for (const CapacityRecord& arc : loaded->data) {
        arcs.push_back({{arc.origin, arc.destination}, arc.source_line});
    }
    warn_duplicate_arcs(std::move(arcs), path_to_utf8(path), loaded->warnings);
    cap_warnings(loaded->warnings);
    return loaded;
}

Expected<Loaded<std::vector<DagEdgeRecord>>> load_dag(const fs::path& path) {
    using namespace columns;
    auto loaded = load_table<DagEdgeRecord>(
        path, {kOrigin, kDestination, kWeight},
        [](const CsvReader& reader, const std::vector<std::size_t>& c,
           const CsvRow& row) -> Expected<DagEdgeRecord> {
            DagEdgeRecord record;
            auto origin = read_int(reader, kOrigin, row[c[0]], "un entero (ID de nodo)");
            if (!origin) return origin.error();
            auto destination = read_int(reader, kDestination, row[c[1]], "un entero (ID de nodo)");
            if (!destination) return destination.error();
            auto weight = read_real(reader, kWeight, row[c[2]], "un número real finito");
            if (!weight) return weight.error();
            if (*origin == *destination) {
                return row_error(reader,
                                 "lazo: un DAG no puede tener aristas de un nodo a sí mismo (" +
                                     std::to_string(*origin) + ")");
            }
            record.origin = *origin;
            record.destination = *destination;
            record.weight = *weight;
            return record;
        });
    if (!loaded) {
        return loaded.error();
    }
    std::vector<std::pair<std::pair<NodeId, NodeId>, std::size_t>> arcs;
    arcs.reserve(loaded->data.size());
    for (const DagEdgeRecord& arc : loaded->data) {
        arcs.push_back({{arc.origin, arc.destination}, arc.source_line});
    }
    warn_duplicate_arcs(std::move(arcs), path_to_utf8(path), loaded->warnings);
    cap_warnings(loaded->warnings);
    return loaded;
}

Expected<Loaded<std::vector<SupplyRecord>>> load_supplies(const fs::path& path) {
    using namespace columns;
    auto loaded = load_table<SupplyRecord>(
        path, {kSupplyId, kName, kWeightKg, kValue},
        [](const CsvReader& reader, const std::vector<std::size_t>& c,
           const CsvRow& row) -> Expected<SupplyRecord> {
            SupplyRecord record;
            auto id = read_text(reader, kSupplyId, row[c[0]], false);
            if (!id) return id.error();
            auto name = read_text(reader, kName, row[c[1]], true);
            if (!name) return name.error();
            auto weight = read_int(reader, kWeightKg, row[c[2]], "un entero > 0 (kilogramos)");
            if (!weight) return weight.error();
            if (*weight <= 0) {
                return field_error(reader, kWeightKg, row[c[2]], "un entero > 0 (kilogramos)");
            }
            auto value = read_real(reader, kValue, row[c[3]], "un número real >= 0");
            if (!value) return value.error();
            if (*value < 0.0) {
                return field_error(reader, kValue, row[c[3]], "un número real >= 0");
            }
            record.id = std::move(id.value());
            record.name = std::move(name.value());
            record.weight_kg = *weight;
            record.value = *value;
            return record;
        });
    if (!loaded) {
        return loaded.error();
    }
    std::vector<std::pair<std::string, std::size_t>> ids;
    ids.reserve(loaded->data.size());
    for (const SupplyRecord& supply : loaded->data) {
        ids.emplace_back(supply.id, supply.source_line);
    }
    if (Status st =
            check_unique<std::string>(std::move(ids), path_to_utf8(path), "ID de suministro", true,
                                      loaded->warnings, &describe_text);
        !st) {
        return st.error();
    }
    return loaded;
}

Expected<Loaded<TspMatrix>> load_tsp_matrix(const fs::path& path) {
    auto reader = CsvReader::open(path);
    if (!reader) {
        return reader.error();
    }
    const CsvRow& header = reader->header();
    if (header.size() < 3) {
        return make_error(ErrorCode::ValidationError,
                          "la matriz necesita al menos 2 puntos: encabezado 'ID,<p1>,<p2>,...'",
                          reader->source(), 1);
    }
    Loaded<TspMatrix> loaded;
    TspMatrix& matrix = loaded.data;
    matrix.labels.assign(header.begin() + 1, header.end());
    for (const std::string& label : matrix.labels) {
        if (!is_valid_utf8(label)) {
            return make_error(
                ErrorCode::ValidationError,
                "etiqueta de columna no es UTF-8 válido: convierte el archivo a UTF-8",
                reader->source(), 1);
        }
    }
    const std::size_t n = matrix.labels.size();
    matrix.distances.reserve(n * n);

    CsvRow row;
    std::size_t row_index = 0;
    for (;;) {
        auto more = reader->next(row);
        if (!more) {
            return more.error();
        }
        if (!*more) {
            break;
        }
        if (row_index >= n) {
            return row_error(*reader, "hay más filas que columnas: la matriz debe ser cuadrada (" +
                                          std::to_string(n) + "x" + std::to_string(n) + ")");
        }
        const std::string label(trim(row[0]));
        if (label != matrix.labels[row_index]) {
            return row_error(*reader, "la fila " + std::to_string(row_index + 1) + " es '" + label +
                                          "' pero la columna correspondiente es '" +
                                          matrix.labels[row_index] +
                                          "' (filas y columnas deben ir en el mismo orden)");
        }
        for (std::size_t col = 0; col < n; ++col) {
            const std::string& raw = row[col + 1];
            const std::string& column = matrix.labels[col];
            auto value = read_real(*reader, column, raw, "una distancia real >= 0");
            if (!value) {
                return value.error();
            }
            if (*value < 0.0) {
                return field_error(*reader, column, raw, "una distancia real >= 0");
            }
            if (col == row_index && *value != 0.0) {
                return field_error(*reader, column, raw, "0 en la diagonal");
            }
            matrix.distances.push_back(*value);
        }
        ++row_index;
    }
    if (row_index != n) {
        return make_error(ErrorCode::ValidationError,
                          "faltan filas: la matriz debe ser cuadrada (" + std::to_string(n) + "x" +
                              std::to_string(n) + ") y tiene " + std::to_string(row_index) +
                              " filas",
                          reader->source(), 0);
    }
    std::size_t asymmetric = 0;
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            if (matrix.at(i, j) != matrix.at(j, i)) {
                ++asymmetric;
            }
        }
    }
    if (asymmetric > 0) {
        loaded.warnings.push_back(reader->source() + ": matriz asimétrica (" +
                                  std::to_string(asymmetric) +
                                  " pares con d(i,j) != d(j,i)); válido para calles de un sentido");
    }
    return loaded;
}

Expected<Loaded<std::vector<StationRecord>>> load_stations(const fs::path& path) {
    using namespace columns;
    auto loaded = load_table<StationRecord>(
        path, {kStationId, kName, kCategory, kLatitude, kLongitude},
        [](const CsvReader& reader, const std::vector<std::size_t>& c,
           const CsvRow& row) -> Expected<StationRecord> {
            StationRecord record;
            auto id = read_text(reader, kStationId, row[c[0]], false);
            if (!id) return id.error();
            auto name = read_text(reader, kName, row[c[1]], true);
            if (!name) return name.error();
            auto category = read_text(reader, kCategory, row[c[2]], true);
            if (!category) return category.error();
            auto lat = read_real(reader, kLatitude, row[c[3]], "un número real (grados)");
            if (!lat) return lat.error();
            auto lon = read_real(reader, kLongitude, row[c[4]], "un número real (grados)");
            if (!lon) return lon.error();
            if (Status st = check_coordinates(reader, *lat, *lon, row[c[3]], row[c[4]]); !st) {
                return st.error();
            }
            record.id = std::move(id.value());
            record.name = std::move(name.value());
            record.category = std::move(category.value());
            record.latitude = *lat;
            record.longitude = *lon;
            return record;
        });
    if (!loaded) {
        return loaded.error();
    }
    const std::string source = path_to_utf8(path);
    std::vector<std::pair<std::string, std::size_t>> ids;
    std::vector<std::pair<std::pair<double, double>, std::size_t>> points;
    for (const StationRecord& station : loaded->data) {
        ids.emplace_back(station.id, station.source_line);
        points.emplace_back(std::make_pair(station.latitude, station.longitude),
                            station.source_line);
    }
    if (Status st = check_unique<std::string>(std::move(ids), source, "ID de estación", true,
                                              loaded->warnings, &describe_text);
        !st) {
        return st.error();
    }
    // Dos estaciones en el mismo punto vuelven degenerada la celda de Voronoi.
    (void)check_unique<std::pair<double, double>>(std::move(points), source,
                                                  "coordenada de estación", false, loaded->warnings,
                                                  &describe_point);
    cap_warnings(loaded->warnings);
    return loaded;
}

Expected<Loaded<std::vector<ColonyRecord>>> load_colonies(const fs::path& path) {
    using namespace columns;
    auto loaded = load_table<ColonyRecord>(
        path, {kColony, kFrequency},
        [](const CsvReader& reader, const std::vector<std::size_t>& c,
           const CsvRow& row) -> Expected<ColonyRecord> {
            ColonyRecord record;
            auto name = read_text(reader, kColony, row[c[0]], false);
            if (!name) return name.error();
            auto frequency = read_real(reader, kFrequency, row[c[1]], "un número real >= 0");
            if (!frequency) return frequency.error();
            if (*frequency < 0.0) {
                return field_error(reader, kFrequency, row[c[1]], "un número real >= 0");
            }
            record.name = std::move(name.value());
            record.frequency = *frequency;
            return record;
        });
    if (!loaded) {
        return loaded.error();
    }
    const std::string source = path_to_utf8(path);
    std::vector<std::pair<std::string, std::size_t>> names;
    double total = 0.0;
    for (const ColonyRecord& colony : loaded->data) {
        names.emplace_back(colony.name, colony.source_line);
        total += colony.frequency;
    }
    if (Status st = check_unique<std::string>(std::move(names), source, "nombre de colonia", true,
                                              loaded->warnings, &describe_text);
        !st) {
        return st.error();
    }
    if (total == 0.0) {
        loaded->warnings.push_back(source +
                                   ": todas las frecuencias son 0; cualquier árbol tiene costo 0");
    }
    return loaded;
}

// --- Validación cruzada ------------------------------------------------------

Expected<std::vector<std::string>> check_street_references(const std::vector<NodeRecord>& nodes,
                                                           const std::vector<StreetRecord>& streets,
                                                           const std::string& streets_source) {
    std::vector<std::tuple<NodeId, NodeId, std::size_t>> arcs;
    arcs.reserve(streets.size());
    for (const StreetRecord& street : streets) {
        arcs.emplace_back(street.origin, street.destination, street.source_line);
    }
    return check_references(nodes, arcs, streets_source, "calles");
}

Expected<std::vector<std::string>> check_capacity_references(
    const std::vector<NodeRecord>& nodes, const std::vector<CapacityRecord>& capacities,
    const std::string& capacities_source) {
    std::vector<std::tuple<NodeId, NodeId, std::size_t>> arcs;
    arcs.reserve(capacities.size());
    for (const CapacityRecord& arc : capacities) {
        arcs.emplace_back(arc.origin, arc.destination, arc.source_line);
    }
    return check_references(nodes, arcs, capacities_source, "arcos de capacidad");
}

// --- Dataset -----------------------------------------------------------------

namespace {

template <typename T>
const T& require_loaded(const std::optional<T>& data, InputKind kind) {
    if (!data) {
        throw std::logic_error(std::string("el algoritmo pidió la entrada '") +
                               input_kind_info(kind).key +
                               "' sin declararla en AlgorithmInfo::inputs");
    }
    return *data;
}

}  // namespace

bool Dataset::has(InputKind kind) const noexcept {
    switch (kind) {
        case InputKind::Nodes: return nodes_.has_value();
        case InputKind::Streets: return streets_.has_value();
        case InputKind::Capacities: return capacities_.has_value();
        case InputKind::Dag: return dag_edges_.has_value();
        case InputKind::Supplies: return supplies_.has_value();
        case InputKind::TspMatrix: return tsp_matrix_.has_value();
        case InputKind::Stations: return stations_.has_value();
        case InputKind::Colonies: return colonies_.has_value();
    }
    return false;
}

const std::vector<NodeRecord>& Dataset::nodes() const {
    return require_loaded(nodes_, InputKind::Nodes);
}
const std::vector<StreetRecord>& Dataset::streets() const {
    return require_loaded(streets_, InputKind::Streets);
}
const std::vector<CapacityRecord>& Dataset::capacities() const {
    return require_loaded(capacities_, InputKind::Capacities);
}
const std::vector<DagEdgeRecord>& Dataset::dag_edges() const {
    return require_loaded(dag_edges_, InputKind::Dag);
}
const std::vector<SupplyRecord>& Dataset::supplies() const {
    return require_loaded(supplies_, InputKind::Supplies);
}
const TspMatrix& Dataset::tsp_matrix() const {
    return require_loaded(tsp_matrix_, InputKind::TspMatrix);
}
const std::vector<StationRecord>& Dataset::stations() const {
    return require_loaded(stations_, InputKind::Stations);
}
const std::vector<ColonyRecord>& Dataset::colonies() const {
    return require_loaded(colonies_, InputKind::Colonies);
}

bool Dataset::synthetic() const noexcept {
    return std::any_of(files_.begin(), files_.end(),
                       [](const LoadedFile& file) { return file.synthetic; });
}

fs::path resolve_input(const DatasetSpec& spec, InputKind kind) {
    for (const auto& [override_kind, path] : spec.overrides) {
        if (override_kind == kind) {
            return path;
        }
    }
    return spec.root / input_kind_info(kind).default_file;
}

bool is_synthetic_location(const fs::path& file) {
    std::error_code ec;
    const fs::path parent = file.parent_path();
    const fs::path marker = parent.empty() ? fs::path(kSyntheticMarker) : parent / kSyntheticMarker;
    return fs::exists(marker, ec);
}

namespace {

template <typename T>
Status absorb(Expected<Loaded<T>>&& loaded, Dataset& dataset, InputKind kind, const fs::path& path,
              std::size_t rows, void (Dataset::*setter)(T)) {
    if (!loaded) {
        return loaded.error();
    }
    for (std::string& warning : loaded->warnings) {
        dataset.add_warning(std::move(warning));
    }
    dataset.add_file(LoadedFile{kind, path_to_utf8(path), rows, is_synthetic_location(path)});
    (dataset.*setter)(std::move(loaded->data));
    return Status::success();
}

template <typename T>
std::size_t row_count(const Expected<Loaded<std::vector<T>>>& loaded) {
    return loaded ? loaded->data.size() : 0;
}

Status load_one(Dataset& dataset, InputKind kind, const fs::path& path) {
    switch (kind) {
        case InputKind::Nodes: {
            auto loaded = load_nodes(path);
            const std::size_t rows = row_count(loaded);
            return absorb(std::move(loaded), dataset, kind, path, rows, &Dataset::set_nodes);
        }
        case InputKind::Streets: {
            auto loaded = load_streets(path);
            const std::size_t rows = row_count(loaded);
            return absorb(std::move(loaded), dataset, kind, path, rows, &Dataset::set_streets);
        }
        case InputKind::Capacities: {
            auto loaded = load_capacities(path);
            const std::size_t rows = row_count(loaded);
            return absorb(std::move(loaded), dataset, kind, path, rows, &Dataset::set_capacities);
        }
        case InputKind::Dag: {
            auto loaded = load_dag(path);
            const std::size_t rows = row_count(loaded);
            return absorb(std::move(loaded), dataset, kind, path, rows, &Dataset::set_dag_edges);
        }
        case InputKind::Supplies: {
            auto loaded = load_supplies(path);
            const std::size_t rows = row_count(loaded);
            return absorb(std::move(loaded), dataset, kind, path, rows, &Dataset::set_supplies);
        }
        case InputKind::TspMatrix: {
            auto loaded = load_tsp_matrix(path);
            const std::size_t rows = loaded ? loaded->data.size() : 0;
            return absorb(std::move(loaded), dataset, kind, path, rows, &Dataset::set_tsp_matrix);
        }
        case InputKind::Stations: {
            auto loaded = load_stations(path);
            const std::size_t rows = row_count(loaded);
            return absorb(std::move(loaded), dataset, kind, path, rows, &Dataset::set_stations);
        }
        case InputKind::Colonies: {
            auto loaded = load_colonies(path);
            const std::size_t rows = row_count(loaded);
            return absorb(std::move(loaded), dataset, kind, path, rows, &Dataset::set_colonies);
        }
    }
    return make_error(ErrorCode::Internal, "tipo de entrada desconocido");
}

std::string path_of(const Dataset& dataset, InputKind kind) {
    for (const LoadedFile& file : dataset.files()) {
        if (file.kind == kind) {
            return file.path;
        }
    }
    return {};
}

}  // namespace

Expected<Dataset> load_dataset(const DatasetSpec& spec, const std::vector<InputKind>& kinds) {
    Stopwatch watch;
    Dataset dataset;
    dataset.set_root(path_to_utf8(spec.root));

    std::vector<InputKind> unique_kinds;
    for (const InputKind kind : kinds) {
        if (std::find(unique_kinds.begin(), unique_kinds.end(), kind) == unique_kinds.end()) {
            unique_kinds.push_back(kind);
        }
    }

    for (const InputKind kind : unique_kinds) {
        const fs::path path = resolve_input(spec, kind);
        std::error_code ec;
        if (!fs::exists(path, ec)) {
            const InputKindInfo& info = input_kind_info(kind);
            const bool overridden =
                std::any_of(spec.overrides.begin(), spec.overrides.end(),
                            [kind](const auto& entry) { return entry.first == kind; });
            std::string message = "falta el archivo de entrada '" + std::string(info.default_file) +
                                  "' (" + info.key + ": " + info.description + ").";
            if (!overridden && !spec.root.empty() && !fs::is_directory(spec.root, ec)) {
                message += " Además, el directorio de datos '" + path_to_utf8(spec.root) +
                           "' no existe (¿ejecutas urban_os desde la raíz del repositorio?).";
            }
            message += " Consulta docs/data-contracts.md o indica otra ruta con --file " +
                       std::string(info.key) + "=<ruta>";
            return make_error(ErrorCode::FileNotFound, std::move(message), path_to_utf8(path));
        }
        if (Status st = load_one(dataset, kind, path); !st) {
            return st.error();
        }
    }

    if (dataset.has(InputKind::Nodes) && dataset.has(InputKind::Streets)) {
        auto warnings = check_street_references(dataset.nodes(), dataset.streets(),
                                                path_of(dataset, InputKind::Streets));
        if (!warnings) {
            return warnings.error();
        }
        for (std::string& warning : warnings.value()) {
            dataset.add_warning(std::move(warning));
        }
    }
    if (dataset.has(InputKind::Nodes) && dataset.has(InputKind::Capacities)) {
        auto warnings = check_capacity_references(dataset.nodes(), dataset.capacities(),
                                                  path_of(dataset, InputKind::Capacities));
        if (!warnings) {
            return warnings.error();
        }
        for (std::string& warning : warnings.value()) {
            dataset.add_warning(std::move(warning));
        }
    }
    dataset.set_load_ms(watch.elapsed_ms());
    return Expected<Dataset>(std::move(dataset));
}

}  // namespace urban::core
