add_executable(irautox-server main.cpp)
target_include_directories(irautox-server PRIVATE ${PROJECT_SOURCE_DIR}/src/shared)
target_link_libraries(irautox-server PRIVATE ws2_32)
