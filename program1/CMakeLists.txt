add_executable(program1 main.cpp)

target_include_directories(program1 PRIVATE ${PROJECT_SOURCE_DIR}/library)
target_link_libraries(program1 PRIVATE string_processor)

set_target_properties(program1 PROPERTIES
    BUILD_RPATH "$ORIGIN/../library"
)
