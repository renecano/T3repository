#pragma once

// Registros planos ("records"): una fila validada de cada archivo de entrada.
//
// Son estructuras de datos sin comportamiento. Los cargadores (loaders.hpp)
// las producen; cada algoritmo construye a partir de ellas sus propias
// estructuras (grafo, matriz, árbol...). El contrato de cada archivo está en
// docs/data-contracts.md.
//
// `source_line` conserva la línea del CSV para que los algoritmos puedan
// reportar errores ubicables ("arista de la línea 12 forma un ciclo").

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace urban::core {

// IDs de nodo de 64 bits: los IDs de OpenStreetMap ya superan 2^32.
using NodeId = std::int64_t;

// nodos.csv — intersección o punto de interés.
struct NodeRecord {
    NodeId id = 0;
    double latitude = 0.0;   // grados decimales WGS84, [-90, 90]
    double longitude = 0.0;  // grados decimales WGS84, [-180, 180]
    std::string name;        // puede estar vacío (intersecciones de OSM)
    std::size_t source_line = 0;
};

// calles.csv — tramo de calle entre dos nodos.
struct StreetRecord {
    NodeId origin = 0;
    NodeId destination = 0;
    double distance_m = 0.0;  // metros, > 0
    bool one_way = false;     // true: solo origen -> destino; false: ambos sentidos
    std::size_t source_line = 0;
};

// capacidades.csv — arco dirigido de la red de flujo (evacuación).
struct CapacityRecord {
    NodeId origin = 0;
    NodeId destination = 0;
    double capacity = 0.0;  // vehículos por hora, > 0
    std::size_t source_line = 0;
};

// dag.csv — arco ponderado de un grafo dirigido acíclico.
struct DagEdgeRecord {
    NodeId origin = 0;
    NodeId destination = 0;
    double weight = 0.0;  // unidad según el problema (minutos, metros...); puede ser negativo
    std::size_t source_line = 0;
};

// suministros.csv — artículo candidato para la mochila 0/1.
struct SupplyRecord {
    std::string id;
    std::string name;
    std::int64_t weight_kg = 0;  // entero > 0 (la programación dinámica indexa por peso)
    double value = 0.0;          // utilidad o prioridad, >= 0
    std::size_t source_line = 0;
};

// matriz_tsp.csv — matriz cuadrada de distancias entre puntos de entrega.
struct TspMatrix {
    std::vector<std::string> labels;  // etiqueta de cada fila/columna, en orden
    std::vector<double> distances;    // n*n en orden por filas; diagonal = 0

    std::size_t size() const noexcept { return labels.size(); }
    double at(std::size_t row, std::size_t col) const { return distances.at(row * size() + col); }
};

// estaciones.csv — estación de servicio de emergencia (p. ej. del DENUE).
struct StationRecord {
    std::string id;
    std::string name;
    std::string category;  // bomberos, hospital, policía... (puede estar vacío)
    double latitude = 0.0;
    double longitude = 0.0;
    std::size_t source_line = 0;
};

// colonias.csv — colonia con su frecuencia de consulta o incidencia.
struct ColonyRecord {
    std::string name;        // clave de búsqueda, única
    double frequency = 0.0;  // >= 0
    std::size_t source_line = 0;
};

// Tipos de archivo de entrada que un algoritmo puede requerir.
enum class InputKind { Nodes, Streets, Capacities, Dag, Supplies, TspMatrix, Stations, Colonies };

struct InputKindInfo {
    InputKind kind;
    const char* key;           // nombre en el CLI: --file streets=ruta.csv
    const char* default_file;  // nombre de archivo esperado dentro del directorio de datos
    const char* description;   // en español, para menús y mensajes
};

// Catálogo completo, en orden estable.
const std::vector<InputKindInfo>& input_kinds();
const InputKindInfo& input_kind_info(InputKind kind);
std::optional<InputKind> parse_input_kind(std::string_view key);

}  // namespace urban::core
