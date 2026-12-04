# SPDX-License-Identifier: Apache-2.0
#
# Runs the benchmarks and writes the report, see the report target in CMakeLists.txt

set(SOURCE ${CMAKE_CURRENT_LIST_DIR}/source)
list(TRANSFORM INCLUDES PREPEND -I)

# In the order of LIBRARIES in scenarios.h
set(TITLES "json-stream" "cJSON" "ArduinoJson" "jsmn" "RapidJSON SAX" "RapidJSON SAX, strict")
set(NAMESPACES use_json_stream use_cjson use_arduinojson use_jsmn use_rapidjson use_rapidjson_strict)
set(SOURCES_use_json_stream ${SOURCE}/use_json_stream.cpp ${JSON_STREAM_SOURCES})
set(SOURCES_use_cjson ${SOURCE}/use_cjson.cpp -x c ${CJSON_SOURCE} -x none)
set(SOURCES_use_arduinojson ${SOURCE}/use_arduinojson.cpp)
set(SOURCES_use_jsmn ${SOURCE}/use_jsmn.cpp)
set(SOURCES_use_rapidjson ${SOURCE}/use_rapidjson.cpp)
set(SOURCES_use_rapidjson_strict ${SOURCE}/use_rapidjson.cpp)

function(run out)
    execute_process(COMMAND ${ARGN} OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE result)
    if (NOT result EQUAL 0)
        message(FATAL_ERROR "Failed: ${ARGN}\n${output}${error}")
    endif ()
    set(${out} "${output}" PARENT_SCOPE)
endfunction()

# The code and data in bytes of a stripped program, without what the linker can drop
function(program_size out compiler flags)
    run(ignored ${compiler} -std=gnu++17 -Os -DNDEBUG -fno-exceptions -fno-rtti -fno-asynchronous-unwind-tables
        -fno-unwind-tables -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,--build-id=none -s ${flags}
        ${INCLUDES} ${ARGN} -o ${WORK_DIR}/size-program)
    run(size_tool ${compiler} -print-prog-name=size)
    string(STRIP "${size_tool}" size_tool)
    run(output ${size_tool} ${WORK_DIR}/size-program)
    string(REGEX MATCH "\n *([0-9]+)[ \t]+([0-9]+)" ignored "${output}")
    math(EXPR size "${CMAKE_MATCH_1} + ${CMAKE_MATCH_2}")
    set(${out} ${size} PARENT_SCOPE)
endfunction()

function(size_cells out compiler flags)
    program_size(baseline ${compiler} "${flags}" ${SOURCE}/size.cpp)
    set(cells "")
    foreach (namespace IN LISTS NAMESPACES)
        program_size(size ${compiler} "${flags}" -DLIBRARY=${namespace} ${SOURCE}/size.cpp ${SOURCES_${namespace}})
        math(EXPR tenths "((${size} - ${baseline}) * 10 + 512) / 1024")
        math(EXPR whole "${tenths} / 10")
        math(EXPR fraction "${tenths} % 10")
        list(APPEND cells " ${whole}.${fraction} |")
    endforeach ()
    set(${out} "${cells}" PARENT_SCOPE)
endfunction()

message(STATUS "Measuring size")
size_cells(size_cells ${CXX} "")
if (ESP_CXX)
    size_cells(esp_cells ${ESP_CXX} "-march=rv32imc_zicsr_zifencei;-mabi=ilp32;-specs=nosys.specs")
endif ()
message(STATUS "Measuring memory")
run(memory_lines ${MEMORY})
message(STATUS "Measuring speed")
run(speed_lines ${SPEED})
string(REGEX REPLACE "\n$" "" memory_lines "${memory_lines}")
string(REGEX REPLACE "\n$" "" speed_lines "${speed_lines}")
string(REGEX REPLACE "\n" ";" memory_lines "${memory_lines}")
string(REGEX REPLACE "\n" ";" speed_lines "${speed_lines}")

set(scenarios "| Library | Large | Small | Stream | Some fields |\n|---|--:|--:|--:|--:|\n")
set(speed_table "${scenarios}")
set(memory_table "${scenarios}")
if (ESP_CXX)
    set(size_table "| Library | Linux | ESP32-C3, with C library |\n|---|--:|--:|\n")
else ()
    set(size_table "| Library | Linux |\n|---|--:|\n")
endif ()
foreach (title speed memory size esp IN ZIP_LISTS TITLES speed_lines memory_lines size_cells esp_cells)
    string(APPEND speed_table "| ${title} |${speed}\n")
    string(APPEND memory_table "| ${title} |${memory}\n")
    string(APPEND size_table "| ${title} |${size}${esp}\n")
endforeach ()

run(compiler_version ${CXX} --version)
string(REGEX MATCH "^[^\n]*" compiler_version "${compiler_version}")
cmake_host_system_information(RESULT processor QUERY PROCESSOR_DESCRIPTION)
set(text "# Benchmark

Reading JSON with json-stream and other libraries. [benchmarks/README.md](benchmarks/README.md) explains what is measured and how to run it.

- Large: 200 records in memory, all fields
- Small: 1 record
- Stream: like large, but read in chunks
- Some fields: like large, but only 2 fields

## Speed

MB/s, higher is better.

${speed_table}
## RAM

Peak heap and stack in KiB, lower is better.

${memory_table}
## Size

Code and data in KiB, without debug symbols, lower is better.

${size_table}
Measured on ${processor} with ${compiler_version}.
")
file(WRITE ${REPORT} "${text}")
message("\n${text}\nWritten to ${REPORT}")
