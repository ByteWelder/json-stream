// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "doctest.h"

#include <json/Reader.hpp>

#include <algorithm>
#include <cstring>
#include <string_view>
#include <vector>

/** Returns at most chunkSize bytes per read, to test values that span chunks */
struct ChunkedSource {
    std::string_view data;
    size_t chunkSize;
    size_t position = 0;

    int32_t read(char* buffer, size_t size) {
        const size_t count = std::min({ size, chunkSize, data.size() - position });
        memcpy(buffer, data.data() + position, count);
        position += count;
        return static_cast<int32_t>(count);
    }
};

constexpr size_t CHUNK_SIZES[] = { 1, 2, 7, 256 };

/** Runs @a test with a reader on memory, and with readers on chunks of 1, 2, 7 and 256 bytes */
template <typename Test>
void forEachReader(std::string_view json, Test test) {
    {
        INFO("memory");
        json::Reader reader(json);
        test(reader);
    }
    for (size_t chunkSize : CHUNK_SIZES) {
        INFO("chunk size ", chunkSize);
        ChunkedSource source { json, chunkSize };
        std::vector<char> buffer(chunkSize);
        json::Reader reader(json::Source::from(source), buffer.data(), buffer.size());
        test(reader);
    }
}
