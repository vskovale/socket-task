add_library(string_processor SHARED string_processor.cpp)

target_include_directories(string_processor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

set_target_properties(string_processor PROPERTIES
    OUTPUT_NAME "string_processor"
    POSITION_INDEPENDENT_CODE ON
)
