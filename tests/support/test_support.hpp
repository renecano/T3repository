#pragma once

// Utilidades compartidas por las pruebas: rutas del repositorio y directorios
// temporales únicos (las pruebas pueden correr en paralelo con ctest -j).

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <system_error>

#ifndef URBAN_SOURCE_DIR
#error "URBAN_SOURCE_DIR debe definirse desde CMake"
#endif

namespace urban::test {

inline std::filesystem::path source_dir() {
    return std::filesystem::u8path(URBAN_SOURCE_DIR);
}
inline std::filesystem::path sample_dir() {
    return source_dir() / "data" / "sample";
}
inline std::filesystem::path fixtures_dir() {
    return source_dir() / "data" / "fixtures";
}

// Directorio temporal propio que se borra al destruirse.
class TempDir {
public:
    TempDir() {
        static std::atomic<unsigned> counter{0};
        std::random_device device;
        const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
        std::ostringstream name;
        name << "urban_os_test_" << device() << '_' << ticks << '_' << counter++;
        path_ = std::filesystem::temp_directory_path() / name.str();
        std::filesystem::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const std::filesystem::path& path() const { return path_; }

    // Escribe bytes exactos (modo binario: no altera CRLF/LF).
    std::filesystem::path write(const std::string& name, const std::string& bytes) const {
        const auto file = path_ / std::filesystem::u8path(name);
        std::filesystem::create_directories(file.parent_path());
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << bytes;
        return file;
    }

private:
    std::filesystem::path path_;
};

inline std::string read_file(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

inline bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

}  // namespace urban::test
