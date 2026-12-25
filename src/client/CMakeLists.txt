add_library(irautox-client SHARED client.cpp)
target_link_libraries(irautox-client PRIVATE ws2_32 advapi32)
set_target_properties(irautox-client PROPERTIES OUTPUT_NAME "IRAutoXClient")
