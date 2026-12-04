# Compares json-stream with other libraries, see README.md. This project is separate from the library's own: the other
# libraries are downloaded into the build folder and are never a part of json-stream.
cmake_minimum_required(VERSION 3.24)
project(json-stream-benchmarks LANGUAGES C CXX)

if (NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "The benchmarks need Linux with glibc")
endif ()
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif ()
# The same flags for every library
set(CMAKE_CXX_STANDARD 17)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions> $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)

# ESP-IDF's RISC-V compiler also measures the size in firmware. Not the Xtensa one: its linker keeps unused templates and
# inline functions, which would count against header-only libraries.
find_program(ESP_CXX NAMES riscv32-esp-elf-g++)

include(FetchContent)
function(fetch name repository commit)
    # The libraries' own CMake projects aren't used: SOURCE_SUBDIR doesn't exist
    FetchContent_Declare(${name} URL https://github.com/${repository}/archive/${commit}.tar.gz SOURCE_SUBDIR none DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
    FetchContent_MakeAvailable(${name})
    set(${name}_SOURCE_DIR ${${name}_SOURCE_DIR} PARENT_SCOPE)
endfunction()
fetch(cjson DaveGamble/cJSON c859b25da02955fef659d658b8f324b5cde87be3) # v1.7.19
fetch(arduinojson bblanchon/ArduinoJson 77771d3c07668e01d8f52acb03910c1110bb373f) # v7.4.3
fetch(jsmn zserge/jsmn fdcef3ebf886fa210d14956d3c068a653e76a24e) # v1.1.0
fetch(rapidjson Tencent/rapidjson 297637bc0a0f00dc504dbc1a47ebdaa577f8ae19) # master: the last release is from 2016

set(INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
    ${CMAKE_CURRENT_SOURCE_DIR}/../include-cpp
    ${cjson_SOURCE_DIR}
    ${arduinojson_SOURCE_DIR}/src
    ${jsmn_SOURCE_DIR}
    ${rapidjson_SOURCE_DIR}/include
)
file(GLOB JSON_STREAM_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../source/*.cpp)

add_library(libraries OBJECT
    source/scenarios.cpp
    source/use_json_stream.cpp
    source/use_cjson.cpp
    source/use_arduinojson.cpp
    source/use_jsmn.cpp
    source/use_rapidjson.cpp
    ${JSON_STREAM_SOURCES}
    ${cjson_SOURCE_DIR}/cJSON.c
)
target_include_directories(libraries SYSTEM PUBLIC ${INCLUDES})
add_executable(speed source/speed.cpp)
add_executable(memory source/memory.cpp)
target_link_libraries(speed PRIVATE libraries)
target_link_libraries(memory PRIVATE libraries)

add_custom_target(report
    COMMAND ${CMAKE_COMMAND}
        -DSPEED=$<TARGET_FILE:speed>
        -DMEMORY=$<TARGET_FILE:memory>
        -DCXX=${CMAKE_CXX_COMPILER}
        -DESP_CXX=${ESP_CXX}
        "-DINCLUDES=${INCLUDES}"
        "-DJSON_STREAM_SOURCES=${JSON_STREAM_SOURCES}"
        -DCJSON_SOURCE=${cjson_SOURCE_DIR}/cJSON.c
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}
        -DREPORT=${CMAKE_CURRENT_SOURCE_DIR}/../benchmark.md
        -P ${CMAKE_CURRENT_SOURCE_DIR}/report.cmake
    USES_TERMINAL
    VERBATIM
)
