#pragma once

// Cargadores de archivos de entrada -> vectores de registros validados.
//
// Cada cargador lee por streaming con CsvReader, busca las columnas por nombre
// (el orden puede variar y las columnas extra se ignoran), convierte y valida
// cada campo según docs/data-contracts.md. Devuelve:
//   - Error (ParseError / ValidationError) con archivo y línea ante el primer
//     dato que rompe el contrato, o
//   - Loaded<T> con los registros y advertencias no fatales (duplicados,
//     nodos aislados, matriz asimétrica...).
//
// Los cargadores NO construyen grafos ni índices: eso le corresponde a cada
// algoritmo (Core 1 construye la lista de adyacencia a partir de los registros).

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "urban/core/errors.hpp"
#include "urban/core/records.hpp"

namespace urban::core {

// Nombres de columna exactos de cada archivo (ver docs/data-contracts.md).
namespace columns {
inline constexpr std::string_view kNodeId = "ID";
inline constexpr std::string_view kLatitude = "Latitud";
inline constexpr std::string_view kLongitude = "Longitud";
inline constexpr std::string_view kName = "Nombre";
inline constexpr std::string_view kOrigin = "Origen_ID";
inline constexpr std::string_view kDestination = "Destino_ID";
inline constexpr std::string_view kDistance = "Distancia_Metros";
inline constexpr std::string_view kOneWay = "Es_Un_Sentido";
inline constexpr std::string_view kCapacity = "Capacidad";
inline constexpr std::string_view kWeight = "Peso";
inline constexpr std::string_view kSupplyId = "ID";
inline constexpr std::string_view kWeightKg = "Peso_Kg";
inline constexpr std::string_view kValue = "Valor";
inline constexpr std::string_view kStationId = "ID";
inline constexpr std::string_view kCategory = "Tipo";
inline constexpr std::string_view kColony = "Colonia";
inline constexpr std::string_view kFrequency = "Frecuencia";
}  // namespace columns

// Máximo de advertencias detalladas por archivo; el resto se resume en una línea.
inline constexpr std::size_t kMaxDetailedWarnings = 20;

template <typename T>
struct Loaded {
    T data;
    std::vector<std::string> warnings;
};

Expected<Loaded<std::vector<NodeRecord>>> load_nodes(const std::filesystem::path& path);
Expected<Loaded<std::vector<StreetRecord>>> load_streets(const std::filesystem::path& path);
Expected<Loaded<std::vector<CapacityRecord>>> load_capacities(const std::filesystem::path& path);
Expected<Loaded<std::vector<DagEdgeRecord>>> load_dag(const std::filesystem::path& path);
Expected<Loaded<std::vector<SupplyRecord>>> load_supplies(const std::filesystem::path& path);
Expected<Loaded<TspMatrix>> load_tsp_matrix(const std::filesystem::path& path);
Expected<Loaded<std::vector<StationRecord>>> load_stations(const std::filesystem::path& path);
Expected<Loaded<std::vector<ColonyRecord>>> load_colonies(const std::filesystem::path& path);

// Validación cruzada calles -> nodos: toda referencia debe existir (Error si
// no). Devuelve advertencias (p. ej. nodos aislados).
Expected<std::vector<std::string>> check_street_references(const std::vector<NodeRecord>& nodes,
                                                           const std::vector<StreetRecord>& streets,
                                                           const std::string& streets_source);

// Validación cruzada capacidades -> nodos.
Expected<std::vector<std::string>> check_capacity_references(
    const std::vector<NodeRecord>& nodes, const std::vector<CapacityRecord>& capacities,
    const std::string& capacities_source);

// --- Conjuntos de datos ------------------------------------------------------

// Archivo marcador: si existe en el directorio de un archivo de entrada, ese
// archivo se considera SINTÉTICO y el resultado queda marcado como no apto
// para evidencia (ver data/fixtures/).
inline constexpr const char* kSyntheticMarker = "SYNTHETIC.md";

struct DatasetSpec {
    std::filesystem::path root;  // directorio con los archivos por defecto
    std::vector<std::pair<InputKind, std::filesystem::path>> overrides;  // --file kind=ruta
};

// Ruta efectiva de un tipo de entrada: override si existe, si no root/default_file.
std::filesystem::path resolve_input(const DatasetSpec& spec, InputKind kind);

// true si el directorio que contiene `file` tiene el marcador SYNTHETIC.md.
bool is_synthetic_location(const std::filesystem::path& file);

struct LoadedFile {
    InputKind kind;
    std::string path;  // UTF-8, separadores '/'
    std::size_t rows = 0;
    bool synthetic = false;
};

// Entradas ya validadas para una corrida. Los accesores lanzan
// std::logic_error si el algoritmo pide algo que no declaró en `inputs`.
class Dataset {
public:
    bool has(InputKind kind) const noexcept;

    const std::vector<NodeRecord>& nodes() const;
    const std::vector<StreetRecord>& streets() const;
    const std::vector<CapacityRecord>& capacities() const;
    const std::vector<DagEdgeRecord>& dag_edges() const;
    const std::vector<SupplyRecord>& supplies() const;
    const TspMatrix& tsp_matrix() const;
    const std::vector<StationRecord>& stations() const;
    const std::vector<ColonyRecord>& colonies() const;

    // Setters públicos: permiten armar datos en memoria en pruebas unitarias.
    void set_nodes(std::vector<NodeRecord> data) { nodes_ = std::move(data); }
    void set_streets(std::vector<StreetRecord> data) { streets_ = std::move(data); }
    void set_capacities(std::vector<CapacityRecord> data) { capacities_ = std::move(data); }
    void set_dag_edges(std::vector<DagEdgeRecord> data) { dag_edges_ = std::move(data); }
    void set_supplies(std::vector<SupplyRecord> data) { supplies_ = std::move(data); }
    void set_tsp_matrix(TspMatrix data) { tsp_matrix_ = std::move(data); }
    void set_stations(std::vector<StationRecord> data) { stations_ = std::move(data); }
    void set_colonies(std::vector<ColonyRecord> data) { colonies_ = std::move(data); }

    const std::string& root() const noexcept { return root_; }
    const std::vector<LoadedFile>& files() const noexcept { return files_; }
    const std::vector<std::string>& warnings() const noexcept { return warnings_; }
    bool synthetic() const noexcept;
    double load_ms() const noexcept { return load_ms_; }

    void set_root(std::string path) { root_ = std::move(path); }
    void add_file(LoadedFile file) { files_.push_back(std::move(file)); }
    void add_warning(std::string warning) { warnings_.push_back(std::move(warning)); }
    void set_load_ms(double ms) noexcept { load_ms_ = ms; }

private:
    std::optional<std::vector<NodeRecord>> nodes_;
    std::optional<std::vector<StreetRecord>> streets_;
    std::optional<std::vector<CapacityRecord>> capacities_;
    std::optional<std::vector<DagEdgeRecord>> dag_edges_;
    std::optional<std::vector<SupplyRecord>> supplies_;
    std::optional<TspMatrix> tsp_matrix_;
    std::optional<std::vector<StationRecord>> stations_;
    std::optional<std::vector<ColonyRecord>> colonies_;

    std::string root_;
    std::vector<LoadedFile> files_;
    std::vector<std::string> warnings_;
    double load_ms_ = 0.0;
};

// Carga y valida los tipos pedidos (y las referencias cruzadas entre ellos).
Expected<Dataset> load_dataset(const DatasetSpec& spec, const std::vector<InputKind>& kinds);

}  // namespace urban::core
