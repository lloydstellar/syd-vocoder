# The converter models B1 and O12 (src/core/converters.h, "Hardware character").
# Included from the top-level CMakeLists.txt after syd_core and enable_testing().

# Against the reference vectors in tests/vectors/converters/, the target measurements and
# the engine latency in both modes. `build/syd_converter_tests --cpu` prints only the CPU cost.
add_executable(syd_converter_tests tests/converter_tests.cpp)
target_link_libraries(syd_converter_tests PRIVATE syd_core)
target_compile_definitions(syd_converter_tests PRIVATE SYD_VECTOR_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors")
add_test(NAME converter_tests COMMAND syd_converter_tests)
