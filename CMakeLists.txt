# ESP-IDF component
if (COMMAND idf_component_register)
    idf_component_register(
        SRCS source/Error.cpp source/Reader.cpp source/json_reader.cpp source/Writer.cpp source/json_writer.cpp
        INCLUDE_DIRS include include-cpp
    )
    if (NOT CMAKE_BUILD_EARLY_EXPANSION)
        target_compile_options(${COMPONENT_LIB} PRIVATE -fno-exceptions -fno-rtti)
    endif ()
    return()
endif ()

cmake_minimum_required(VERSION 3.21)
project(json-stream VERSION 1.0.0 LANGUAGES C CXX)

add_library(json-stream STATIC
    source/Error.cpp
    source/Reader.cpp
    source/json_reader.cpp
    source/Writer.cpp
    source/json_writer.cpp
)
add_library(json-stream::json-stream ALIAS json-stream)
target_include_directories(json-stream PUBLIC include include-cpp)
target_compile_features(json-stream PUBLIC cxx_std_17)
target_compile_options(json-stream PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti>
)

option(JSON_STREAM_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
if (JSON_STREAM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif ()
