# Opciones de compilación compartidas por todos los objetivos del proyecto.
#
# Las advertencias se aplican por objetivo (vía urban::project_options) y no de
# forma global, para no exigirle -Wpedantic a dependencias de terceros como
# GoogleTest. Los sanitizadores sí son globales: todo el binario debe estar
# instrumentado para evitar falsos positivos.

add_library(urban_project_options INTERFACE)
add_library(urban::project_options ALIAS urban_project_options)

target_compile_features(urban_project_options INTERFACE cxx_std_17)

if(MSVC)
    # /utf-8: los fuentes y las cadenas de ejecución son UTF-8 (comentarios en español).
    # /permissive-: conformidad estricta con el estándar.
    # /Zc:__cplusplus: reporta el valor real de __cplusplus.
    target_compile_options(urban_project_options INTERFACE
        /W4 /permissive- /utf-8 /Zc:__cplusplus /EHsc)
    if(URBAN_WARNINGS_AS_ERRORS)
        target_compile_options(urban_project_options INTERFACE /WX)
    endif()
    # Evita que <windows.h> defina min/max y arrastre APIs innecesarias.
    target_compile_definitions(urban_project_options INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(urban_project_options INTERFACE -Wall -Wextra -Wpedantic)
    if(URBAN_WARNINGS_AS_ERRORS)
        target_compile_options(urban_project_options INTERFACE -Werror)
    endif()
    if(WIN32)
        target_compile_definitions(urban_project_options INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
endif()

# MinGW: enlaza libstdc++, libgcc y winpthread de forma estática. Así urban_os.exe
# no depende de qué libstdc++-6.dll aparezca primero en el PATH (es común tener
# varias instalaciones de MinGW y que el ejecutable falle al arrancar).
if(MINGW)
    target_link_options(urban_project_options INTERFACE -static)
endif()

if(URBAN_SANITIZERS)
    if(MSVC OR WIN32)
        message(FATAL_ERROR
            "URBAN_SANITIZERS solo esta soportado con GCC o Clang en Linux/macOS.")
    endif()
    set(_urban_san_flags -fsanitize=address,undefined -fno-omit-frame-pointer
                         -fno-sanitize-recover=all)
    add_compile_options(${_urban_san_flags})
    # El tope de memoria (src/core/memory_limit.cpp) se desactiva con sanitizers:
    # ASan reserva terabytes de memoria virtual y chocaría con RLIMIT_AS.
    add_compile_definitions(URBAN_SANITIZERS_ENABLED=1)
    add_link_options(-fsanitize=address,undefined)
    message(STATUS "Urban OS: ASan + UBSan habilitados")
endif()
