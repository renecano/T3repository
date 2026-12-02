# Cada rama de logística añade su prueba sin modificar esta lista.
file(GLOB logistics_tests CONFIGURE_DEPENDS "*_test.cpp")
urban_add_test(urban_logistics_tests ${logistics_tests})
