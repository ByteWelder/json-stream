# SPDX-License-Identifier: Apache-2.0
#
# Fails when the library needs a symbol from outside itself that isn't in ALLOWED: the C++ standard library (streams,
# locale, regex, formatting, exceptions, RTTI, operator new) and anything else that would grow the firmware.
# Usage: cmake -DNM=<nm> -DLIBRARY=<static library> -P check_symbols.cmake

set(ALLOWED
    # <cstdio>, for Source::file(), Sink::file() and writing doubles
    fread ferror fwrite snprintf __snprintf_chk
    # <cstring> and <cstdlib>
    memcpy memmove memset memcmp strlen strtod
    # Emitted by the compiler for stack protection
    __stack_chk_fail __stack_chk_guard
)
# Instrumentation of sanitizer and coverage builds
set(ALLOWED_PREFIXES __asan_ __ubsan_ __sanitizer_ __lsan_ __tsan_ __msan_ __gcov_ __llvm_)

if (NOT NM OR NOT LIBRARY)
    message(FATAL_ERROR "Usage: cmake -DNM=<nm> -DLIBRARY=<static library> -P check_symbols.cmake")
endif ()

execute_process(
    COMMAND "${NM}" -g "${LIBRARY}"
    OUTPUT_VARIABLE output
    RESULT_VARIABLE result
)
if (NOT result EQUAL 0)
    message(FATAL_ERROR "${NM} failed on ${LIBRARY}")
endif ()

string(REPLACE "\n" ";" lines "${output}")
set(defined "")
set(undefined "")
foreach (line IN LISTS lines)
    if (line MATCHES "^ *U +([^ ]+)$")
        list(APPEND undefined "${CMAKE_MATCH_1}")
    elseif (line MATCHES "^[0-9a-fA-F]+ +[A-Za-z] +([^ ]+)$")
        list(APPEND defined "${CMAKE_MATCH_1}")
    endif ()
endforeach ()
list(REMOVE_DUPLICATES undefined)

set(forbidden "")
foreach (symbol IN LISTS undefined)
    # Needed by one object of the library and defined by another
    if (symbol IN_LIST defined)
        continue()
    endif ()
    # Apple's linker prefixes C symbols with an underscore. Match the whole symbol: REGEX REPLACE can match ^ repeatedly,
    # which would remove more than one underscore.
    string(REGEX REPLACE "^_([a-z_].*)$" "\\1" plain "${symbol}")
    if (plain IN_LIST ALLOWED OR symbol IN_LIST ALLOWED)
        continue()
    endif ()
    set(allowed_prefix FALSE)
    foreach (prefix IN LISTS ALLOWED_PREFIXES)
        string(FIND "${symbol}" "${prefix}" position)
        string(FIND "${plain}" "${prefix}" plain_position)
        if (position EQUAL 0 OR plain_position EQUAL 0)
            set(allowed_prefix TRUE)
        endif ()
    endforeach ()
    if (NOT allowed_prefix)
        list(APPEND forbidden "${symbol}")
    endif ()
endforeach ()

if (forbidden)
    list(JOIN forbidden "\n  " text)
    message(FATAL_ERROR "The library needs symbols outside of its allowlist (see tests/check_symbols.cmake):\n  ${text}")
endif ()
message(STATUS "The library only needs allowed symbols")
