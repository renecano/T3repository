# Pruebas de Data & QA (Alberto Guillen). tests/CMakeLists.txt agrega esta carpeta sola.

# Contrato de datos: lo que generan los scripts de scripts/data/ debe pasar
# `urban_os validate` (los mismos cargadores del motor). Sin Python se omite.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME qa.data.synthetic_passes_contract
        COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/scripts/data/generate_synthetic.py"
            --n 1000 --seed 42 --out "${CMAKE_CURRENT_BINARY_DIR}/synthetic_n1000"
            --urban-os "$<TARGET_FILE:urban_os>")
    set_tests_properties(qa.data.synthetic_passes_contract PROPERTIES TIMEOUT 120)
else()
    message(STATUS "Python 3 no encontrado: se omite qa.data.synthetic_passes_contract")
endif()
