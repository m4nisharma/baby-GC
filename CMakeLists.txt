cmake_minimum_required(VERSION 3.20)
project(gc_project
    VERSION     1.0.0
    DESCRIPTION "Conservative mark-and-sweep garbage collector in modern C++"
    LANGUAGES   CXX
)

# ── Global settings ───────────────────────────────────────────────────────────

set(CMAKE_CXX_STANDARD          17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS        OFF)    # -std=c++17 not -std=gnu++17

# Put all build artefacts in predictable locations.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# ── Compiler warnings ─────────────────────────────────────────────────────────

add_compile_options(
    -Wall -Wextra -Wpedantic
    -Wshadow
    -Wno-unused-parameter       # demo code uses named params for clarity
)

# ── Library target: gc ────────────────────────────────────────────────────────

add_library(gc STATIC
    src/allocator.cpp
    src/collector.cpp
    src/gc.cpp
)

target_include_directories(gc
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(gc PUBLIC cxx_std_17)

# ── Executable target: demo ───────────────────────────────────────────────────

add_executable(demo examples/demo.cpp)
target_link_libraries(demo PRIVATE gc)

# ── Optional: AddressSanitizer build ─────────────────────────────────────────
# cmake -DSANITIZE=ON ..

option(SANITIZE "Build with AddressSanitizer and UBSan" OFF)
if(SANITIZE)
    target_compile_options(gc   PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_compile_options(demo PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options   (demo PRIVATE -fsanitize=address,undefined)
endif()

# ── Install rules (optional) ──────────────────────────────────────────────────

install(TARGETS gc ARCHIVE DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)
