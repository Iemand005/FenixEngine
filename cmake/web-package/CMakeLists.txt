# Builds the web engine libraries plus an empty "probe" program. package.py reads
# the probe's compile and link commands, so games get exactly the same flags.
cmake_minimum_required(VERSION 3.15)
project(FenixWebPackage C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(FE_INCLUDE_MINIAUDIO ON)
set(FE_EXCLUDE_AUDIO OFF)
set(FE_INCLUDE_WEBXR ON)
add_subdirectory(../.. engine)

include(../EmscriptenConfig.cmake)
file(WRITE ${CMAKE_BINARY_DIR}/probe.cpp "int main() { return 0; }\n")
add_executable(probe ${CMAKE_BINARY_DIR}/probe.cpp)
target_link_libraries(probe PRIVATE Engine)
target_compile_options(probe PRIVATE -frtti)
target_link_options(probe PRIVATE -Wl,--no-gc-sections)
setup_emscripten_target(probe)
