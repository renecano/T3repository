file(GLOB sectorization_tests CONFIGURE_DEPENDS "*_test.cpp")
urban_add_test(urban_sectorization_tests ${sectorization_tests})
