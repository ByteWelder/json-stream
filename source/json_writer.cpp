// SPDX-License-Identifier: Apache-2.0
#include <json/writer.h>

#include <json/Writer.hpp>

#include <new>

static_assert(sizeof(json::Writer) <= JSON_WRITER_SIZE, "JSON_WRITER_SIZE is too small");
static_assert(alignof(json::Writer) <= alignof(JsonWriter), "JsonWriter isn't aligned enough");

namespace {

json::Writer& get(JsonWriter* writer) {
    return *std::launder(reinterpret_cast<json::Writer*>(writer->opaque));
}

const json::Writer& get(const JsonWriter* writer) {
    return *std::launder(reinterpret_cast<const json::Writer*>(writer->opaque));
}

}

extern "C" {

JsonSink json_sink_file(FILE* file) {
    const json::Sink sink = json::Sink::file(file);
    return { sink.write, sink.context };
}

void json_writer_init(JsonWriter* writer, JsonSink sink, char* buffer, size_t buffer_size) {
    new (writer->opaque) json::Writer(json::Sink { sink.write, sink.context }, buffer, buffer_size);
}

void json_writer_init_memory(JsonWriter* writer, char* out, size_t size) {
    new (writer->opaque) json::Writer(out, size);
}

bool json_writer_begin_object(JsonWriter* writer) {
    return get(writer).beginObject();
}

bool json_writer_end_object(JsonWriter* writer) {
    return get(writer).endObject();
}

bool json_writer_begin_array(JsonWriter* writer) {
    return get(writer).beginArray();
}

bool json_writer_end_array(JsonWriter* writer) {
    return get(writer).endArray();
}

bool json_writer_key(JsonWriter* writer, const char* key) {
    return get(writer).key(key);
}

bool json_writer_bool(JsonWriter* writer, bool value) {
    return get(writer).write(value);
}

bool json_writer_int64(JsonWriter* writer, int64_t value) {
    return get(writer).write(value);
}

bool json_writer_uint64(JsonWriter* writer, uint64_t value) {
    return get(writer).write(value);
}

bool json_writer_double(JsonWriter* writer, double value) {
    return get(writer).write(value);
}

bool json_writer_string(JsonWriter* writer, const char* value) {
    return get(writer).write(std::string_view(value));
}

bool json_writer_string_n(JsonWriter* writer, const char* value, size_t length) {
    return get(writer).write(std::string_view(value, length));
}

bool json_writer_null(JsonWriter* writer) {
    return get(writer).writeNull();
}

bool json_writer_finish(JsonWriter* writer) {
    return get(writer).finish();
}

JsonError json_writer_get_error(const JsonWriter* writer) {
    return static_cast<JsonError>(get(writer).error());
}

const char* json_writer_get_error_message(const JsonWriter* writer) {
    return get(writer).errorMessage();
}

size_t json_writer_get_size(const JsonWriter* writer) {
    return get(writer).size();
}

}
