cmake_minimum_required(VERSION 3.10)
project(can_decoder CXX)

# ---------------------------------------------------------------------
# Common settings. The whole project (including the web UI) stays on
# C++11 so it builds with GCC, Clang, MSVC and MinGW alike.
# ---------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)

include_directories(include)

# ---------------------------------------------------------------------
# Decoder core sources. Shared by the CLI, the web UI and the tests so
# everything always compiles the identical parser/decoder implementation.
# ---------------------------------------------------------------------
set(DECODER_SOURCES
    src/DBCParser.cpp
    src/ASCParser.cpp
    src/Decoder.cpp
    src/OutputWriter.cpp
    src/CompatibilityValidator.cpp
)

# ---------------------------------------------------------------------
# Threading. find_package(Threads) is the portable way to get the right
# link flags for std::thread on every platform (nothing on modern
# Linux/macOS, -pthread or winpthreads on older MinGW, etc.).
# ---------------------------------------------------------------------
find_package(Threads REQUIRED)

# ---------------------------------------------------------------------
# Command-line decoder (existing behavior unchanged).
# ---------------------------------------------------------------------
add_executable(can_decoder
    ${DECODER_SOURCES}
    src/main.cpp
)

# ---------------------------------------------------------------------
# Web UI (separate executable, added on top of the existing CLI).
# Reuses the same decoder sources as can_decoder above; does not modify
# or remove them. The HTTP server is the small internal MiniHttpServer
# (src/UiHttpServer.cpp) which only needs the operating system's own
# socket API - no third-party networking library is required.
# ---------------------------------------------------------------------
add_executable(can_decoder_ui
    ${DECODER_SOURCES}
    src/UiServer.cpp
    src/UiHttpServer.cpp
)

target_link_libraries(can_decoder_ui PRIVATE Threads::Threads)

if(WIN32)
    # Windows needs the WinSock2 library for the socket API.
    target_link_libraries(can_decoder_ui PRIVATE ws2_32)
endif()

# Copy the web/ frontend next to the UI executable. The generator
# expression makes this work for every generator/config:
#   Makefiles / MinGW Makefiles -> build/web
#   Visual Studio               -> build/<config>/web
add_custom_command(TARGET can_decoder_ui POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_SOURCE_DIR}/web
    $<TARGET_FILE_DIR:can_decoder_ui>/web
)

# ---------------------------------------------------------------------
# Tests (existing behavior unchanged).
# ---------------------------------------------------------------------
enable_testing()
add_executable(test_decoder
    ${DECODER_SOURCES}
    tests/test_decoder.cpp
)

add_executable(golden_test
    ${DECODER_SOURCES}
    tests/golden_runner.cpp
)
# Absolute path to tests/golden so the regression runner works from any
# working directory. TO_CMAKE_PATH keeps the macro a valid string literal
# everywhere (C:/... on Windows, /... on POSIX).
file(TO_CMAKE_PATH "${CMAKE_SOURCE_DIR}/tests/golden" CANDECODER_GOLDEN_DIR)
target_compile_definitions(golden_test PRIVATE
    GOLDEN_DIR="${CANDECODER_GOLDEN_DIR}")

add_test(NAME DecoderTest COMMAND test_decoder)
add_test(NAME GoldenTest COMMAND golden_test)
set_tests_properties(GoldenTest PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})