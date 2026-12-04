// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "benchmark.h"

#include <cstdlib>

/**
 * For libraries that can't stream: reads the whole input into memory and parses it there.
 * The size is known up front, which is their best case: one allocation that fits exactly.
 */
inline bool parseWhole(Input& input, Output& output, ParseFunction parse) {
    auto* data = static_cast<char*>(malloc(input.size + 1));
    if (data == nullptr) return false;
    size_t size = 0;
    int32_t count;
    while (size < input.size && (count = input.read(data + size, input.size - size)) > 0) {
        size += static_cast<size_t>(count);
    }
    data[size] = '\0';
    Input whole { data, size };
    const bool success = parse(whole, output);
    free(data);
    return success;
}
