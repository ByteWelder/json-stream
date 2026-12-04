// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

/** The size of the read buffer of every library that can stream */
constexpr size_t STREAM_BUFFER_SIZE = 512;

/** What every library extracts. It has a fixed size, so that all measured heap memory belongs to the parsing. */
struct Record {
    int64_t id;
    char name[32];
    char email[48];
    bool active;
    int32_t age;
    char city[32];
    double latitude;
    double longitude;
    char tags[4][16];
    size_t tagCount;
    char bio[128];
};

struct Output {
    Record* records;
    size_t capacity;
    size_t count;
};

/** A document. It's NUL-terminated in memory, and can also be read in chunks like a file or an HTTP response. */
struct Input {
    const char* data;
    size_t size;
    size_t position = 0;

    int32_t read(char* buffer, size_t bufferSize) {
        const size_t count = bufferSize < size - position ? bufferSize : size - position;
        memcpy(buffer, data + position, count);
        position += count;
        return static_cast<int32_t>(count);
    }
};

/** Copies a string to a fixed size field, and fails when it doesn't fit */
template <size_t N>
bool copyString(char (&out)[N], const char* data, size_t length) {
    if (data == nullptr || length >= N) {
        return false;
    }
    memcpy(out, data, length);
    out[length] = '\0';
    return true;
}

using ParseFunction = bool (*)(Input& input, Output& output);

// Every library implements:
// - allFromMemory: reads all fields of a document that is in memory
// - allFromStream: the same, with input that can only be read in chunks with Input::read()
// - someFromMemory: reads only Record::id and Record::name
#define DECLARE_LIBRARY(name) \
    namespace name { \
    bool allFromMemory(Input& input, Output& output); \
    bool allFromStream(Input& input, Output& output); \
    bool someFromMemory(Input& input, Output& output); \
    }

DECLARE_LIBRARY(use_json_stream)
DECLARE_LIBRARY(use_cjson)
DECLARE_LIBRARY(use_arduinojson)
DECLARE_LIBRARY(use_jsmn)
DECLARE_LIBRARY(use_rapidjson)
DECLARE_LIBRARY(use_rapidjson_strict)
