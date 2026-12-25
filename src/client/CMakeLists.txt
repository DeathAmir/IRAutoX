add_library(irautox-client SHARED client.cpp remote_ped.cpp)
target_include_directories(irautox-client PRIVATE ${PROJECT_SOURCE_DIR}/src/shared)
target_link_libraries(irautox-client PRIVATE ws2_32 advapi32)
set_target_properties(irautox-client PROPERTIES OUTPUT_NAME "IRAutoXClient")
