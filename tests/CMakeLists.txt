add_executable(json-stream-tests
    source/main.cpp
    source/reader_test.cpp
    source/robustness_test.cpp
    source/limits_test.cpp
    source/writer_test.cpp
    source/c_api_test.c
    source/c_api_test_runner.cpp
)
target_include_directories(json-stream-tests PRIVATE doctest)
# Newer MSVC versions don't accept doctest's forward declarations of std types
target_compile_definitions(json-stream-tests PRIVATE DOCTEST_CONFIG_USE_STD_HEADERS)
target_compile_features(json-stream-tests PRIVATE cxx_std_17 c_std_99)
target_compile_options(json-stream-tests PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
    $<$<C_COMPILER_ID:MSVC>:/utf-8>
)
target_link_libraries(json-stream-tests PRIVATE json-stream)
add_test(NAME json-stream-tests COMMAND json-stream-tests)

# The public headers must work without exceptions and RTTI
add_executable(json-stream-no-exceptions source/no_exceptions.cpp)
target_compile_features(json-stream-no-exceptions PRIVATE cxx_std_17)
target_compile_options(json-stream-no-exceptions PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic>
)
target_link_libraries(json-stream-no-exceptions PRIVATE json-stream)
add_test(NAME json-stream-no-exceptions COMMAND json-stream-no-exceptions)

# The library must not depend on the C++ standard library (streams, locale, regex, formatting, exceptions, RTTI) or other
# code outside of a small allowlist of C functions
if (CMAKE_NM)
    add_test(NAME json-stream-symbols
        COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DLIBRARY=$<TARGET_FILE:json-stream> -P ${CMAKE_CURRENT_SOURCE_DIR}/check_symbols.cmake
    )
endif ()
