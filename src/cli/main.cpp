// urban_os: punto de entrada del ejecutable.
//
// Responsabilidades (solo plataforma):
//   - En Windows: consola en UTF-8 y argumentos leídos como UTF-16 y
//     convertidos a UTF-8 (rutas con acentos funcionan sin depender de la
//     página de códigos del sistema).
//   - Última barrera contra excepciones: el programa nunca termina abortado.
// Toda la lógica vive en urban_cli (app.cpp) para poder probarla.

#include <exception>
#include <iostream>
#include <new>
#include <string>
#include <vector>

#include "cli/app.hpp"
#include "cli/args.hpp"
#include "cli/runner.hpp"

#ifdef _WIN32
#include <windows.h>

// shellapi.h requiere que windows.h se incluya antes (bloque aparte para que
// clang-format no los reordene).
#include <shellapi.h>
#endif

namespace {

std::vector<std::string> collect_arguments(int argc, char** argv) {
#ifdef _WIN32
    int wide_count = 0;
    LPWSTR* wide_args = CommandLineToArgvW(GetCommandLineW(), &wide_count);
    if (wide_args != nullptr) {
        std::vector<std::string> args;
        for (int i = 1; i < wide_count; ++i) {
            const int bytes =
                WideCharToMultiByte(CP_UTF8, 0, wide_args[i], -1, nullptr, 0, nullptr, nullptr);
            std::string arg(bytes > 0 ? static_cast<std::size_t>(bytes) : 0U, '\0');
            if (bytes > 0) {
                WideCharToMultiByte(CP_UTF8, 0, wide_args[i], -1, arg.data(), bytes, nullptr,
                                    nullptr);
                arg.resize(static_cast<std::size_t>(bytes) - 1);  // quita el '\0' final
            }
            args.push_back(std::move(arg));
        }
        LocalFree(wide_args);
        return args;
    }
#endif
    return std::vector<std::string>(argv + (argc > 0 ? 1 : 0), argv + argc);
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    try {
        return urban::cli::run_app(collect_arguments(argc, argv), std::cin, std::cout, std::cerr,
                                   /*apply_process_limits=*/true);
    } catch (const std::bad_alloc&) {
        // Agotar la memoria fuera de un algoritmo (p. ej. al validar un CSV enorme).
        // Mismo mensaje y código que dentro del runner. Construir el mensaje pide
        // poca memoria: la que se liberó al desenredar la pila basta.
        try {
            urban::cli::print_error(urban::cli::out_of_memory_error("en urban_os"), std::cerr);
        } catch (...) {
            std::cerr << "error (memoria insuficiente) [out_of_memory]\n";
        }
        return urban::cli::kExitOutOfMemory;
    } catch (const std::exception& ex) {
        std::cerr << "error (error interno): " << ex.what() << " [internal]\n";
    } catch (...) {
        std::cerr << "error (error interno): excepción desconocida [internal]\n";
    }
    return urban::cli::kExitInternal;
}
