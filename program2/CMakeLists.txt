add_executable(program2 main.cpp)

target_include_directories(program2 PRIVATE ${PROJECT_SOURCE_DIR}/library)
target_link_libraries(program2 PRIVATE string_processor)

set_target_properties(program2 PROPERTIES
    BUILD_RPATH "$ORIGIN/../library"
)
