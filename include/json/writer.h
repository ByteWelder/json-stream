// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <json/error.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The storage size of a JsonWriter, in bytes */
#define JSON_WRITER_SIZE 96

/**
 * A streaming JSON writer, see json::Writer in <json/Writer.hpp> for how it works.
 * The caller owns the storage, e.g. on the stack: the writer doesn't allocate memory and needs no cleanup.
 */
typedef union JsonWriter {
    unsigned char opaque[JSON_WRITER_SIZE];
    uint64_t align_u64;
    double align_double;
    void* align_pointer;
} JsonWriter;

/**
 * Writes the next chunk of the output
 * @return true when all @a size bytes were written
 */
typedef bool (*JsonWriteFunction)(void* context, const char* data, size_t size);

/**
 * Where a writer sends its output: a function that writes the next chunk, and its context.
 * Use json_sink_file() for a FILE*, or set both fields for a sink of your own, e.g. an HTTP request.
 */
typedef struct JsonSink {
    JsonWriteFunction write;
    void* context;
} JsonSink;

/** Writes to a FILE*, which must stay open while the writer is used */
JsonSink json_sink_file(FILE* file);

/**
 * Writes to a sink in chunks
 * @param[in] buffer collects the output, it must stay valid while the writer is used. Any size works.
 */
void json_writer_init(JsonWriter* writer, JsonSink sink, char* buffer, size_t buffer_size);

/**
 * Writes into a buffer in memory, which is NUL-terminated by json_writer_finish().
 * JSON_ERROR_OVERFLOW when the output and its terminator don't fit. On any error the buffer holds an empty string.
 */
void json_writer_init_memory(JsonWriter* writer, char* out, size_t size);

bool json_writer_begin_object(JsonWriter* writer);
bool json_writer_end_object(JsonWriter* writer);
bool json_writer_begin_array(JsonWriter* writer);
bool json_writer_end_array(JsonWriter* writer);

/** Writes the NUL-terminated key of the next member of the innermost object, which is followed by its value */
bool json_writer_key(JsonWriter* writer, const char* key);

bool json_writer_bool(JsonWriter* writer, bool value);
bool json_writer_int64(JsonWriter* writer, int64_t value);
bool json_writer_uint64(JsonWriter* writer, uint64_t value);
/** JSON_ERROR_INVALID_NUMBER for NaN and infinity */
bool json_writer_double(JsonWriter* writer, double value);
/** Writes a NUL-terminated UTF-8 string. JSON_ERROR_INVALID_UTF8 when it isn't well-formed. */
bool json_writer_string(JsonWriter* writer, const char* value);
/** Writes a UTF-8 string of @a length bytes, which may contain NUL characters */
bool json_writer_string_n(JsonWriter* writer, const char* value, size_t length);
bool json_writer_null(JsonWriter* writer);

/**
 * Checks that one complete root value was written, then writes what is left in the buffer to the sink,
 * or NUL-terminates the output in memory
 * @return true when the output is complete and every write succeeded
 */
bool json_writer_finish(JsonWriter* writer);

JsonError json_writer_get_error(const JsonWriter* writer);
const char* json_writer_get_error_message(const JsonWriter* writer);
/** @return the number of bytes of output, without the NUL terminator of a buffer in memory */
size_t json_writer_get_size(const JsonWriter* writer);

#ifdef __cplusplus
}
#endif
