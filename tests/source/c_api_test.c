// SPDX-License-Identifier: Apache-2.0
#include <json/reader.h>
#include <json/writer.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

#define EXPECT(condition) \
    do { \
        if (!(condition)) { \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            failures++; \
        } \
    } while (0)

typedef struct Source {
    const char* data;
    size_t size;
    size_t position;
} Source;

static int32_t read_one_byte(void* context, char* buffer, size_t size) {
    Source* source = (Source*)context;
    (void)size;
    if (source->position == source->size) {
        return 0;
    }
    buffer[0] = source->data[source->position++];
    return 1;
}

typedef struct Text {
    char data[64];
    size_t length;
} Text;

static void append_chunk(void* context, const char* data, size_t size) {
    Text* text = (Text*)context;
    memcpy(text->data + text->length, data, size);
    text->length += size;
    text->data[text->length] = '\0';
}

static void test_document(JsonReader* reader) {
    char name[16] = "";
    int32_t version = 0;
    uint64_t size = 0;
    double ratio = 0;
    bool enabled = false;
    int tags = 0;
    Text description = { "", 0 };
    const char* key;
    size_t key_length;

    EXPECT(json_reader_enter_object(reader));
    while (json_reader_next_key(reader, &key, &key_length)) {
        if (json_key_equals(key, key_length, "name")) {
            EXPECT(json_reader_read_string(reader, name, sizeof(name)));
        } else if (json_key_equals(key, key_length, "version")) {
            EXPECT(json_reader_read_int32(reader, &version));
        } else if (json_key_equals(key, key_length, "size")) {
            EXPECT(json_reader_read_uint64(reader, &size));
        } else if (json_key_equals(key, key_length, "ratio")) {
            EXPECT(json_reader_read_double(reader, &ratio));
        } else if (json_key_equals(key, key_length, "enabled")) {
            EXPECT(json_reader_peek(reader) == JSON_TYPE_BOOL);
            EXPECT(json_reader_read_bool(reader, &enabled));
        } else if (json_key_equals(key, key_length, "tags")) {
            EXPECT(json_reader_enter_array(reader));
            while (json_reader_next_item(reader)) {
                tags++;
            }
        } else if (json_key_equals(key, key_length, "description")) {
            EXPECT(json_reader_read_string_chunks(reader, append_chunk, &description));
        } else if (json_key_equals(key, key_length, "icon")) {
            EXPECT(json_reader_read_null(reader));
        }
    }
    EXPECT(json_reader_finish(reader));
    EXPECT(json_reader_get_error(reader) == JSON_ERROR_NONE);
    EXPECT(strcmp(name, "Files") == 0);
    EXPECT(version == 12);
    EXPECT(size == 18446744073709551615ULL);
    EXPECT(ratio > 0.49 && ratio < 0.51);
    EXPECT(enabled);
    EXPECT(tags == 3);
    EXPECT(strcmp(description.data, "A \"file\" manager") == 0);
}

int json_c_api_test(void) {
    static const char json[] =
        "{\"name\": \"Files\", \"version\": 12, \"size\": 18446744073709551615, \"ratio\": 0.5, \"enabled\": true,"
        " \"tags\": [\"a\", {\"b\": 1}, [2]], \"description\": \"A \\\"file\\\" manager\", \"icon\": null, \"other\": {}}";
    JsonReader reader;
    char buffer[4];

    failures = 0;

    json_reader_init_memory(&reader, json, strlen(json));
    test_document(&reader);

    Source source = { json, strlen(json), 0 };
    JsonSource one_byte = { read_one_byte, &source };
    json_reader_init(&reader, one_byte, buffer, sizeof(buffer));
    test_document(&reader);

    FILE* file = tmpfile();
    EXPECT(file != NULL);
    if (file != NULL) {
        fputs(json, file);
        rewind(file);
        json_reader_init(&reader, json_source_file(file), buffer, sizeof(buffer));
        test_document(&reader);
        fclose(file);
    }

    // Errors are sticky and reported once
    static const char invalid[] = "{\"version\": 1.5}";
    const char* key;
    int32_t version = 0;
    json_reader_init_memory(&reader, invalid, strlen(invalid));
    EXPECT(json_reader_enter_object(&reader));
    EXPECT(json_reader_next_key(&reader, &key, NULL));
    EXPECT(!json_reader_read_int32(&reader, &version));
    EXPECT(!json_reader_next_key(&reader, &key, NULL));
    EXPECT(!json_reader_finish(&reader));
    EXPECT(json_reader_get_error(&reader) == JSON_ERROR_UNEXPECTED_TYPE);
    EXPECT(strlen(json_reader_get_error_message(&reader)) > 0);
    EXPECT(json_reader_get_offset(&reader) == 15);

    // Truncated strings keep whole characters
    static const char long_text[] = "\"caf\xC3\xA9 au lait\"";
    char cut[5];
    bool truncated = false;
    json_reader_init_memory(&reader, long_text, strlen(long_text));
    EXPECT(json_reader_read_string_truncated(&reader, cut, sizeof(cut), &truncated));
    EXPECT(strcmp(cut, "caf") == 0);
    EXPECT(truncated);
    EXPECT(json_reader_finish(&reader));

    // Writing, in memory and to a sink, then reading it back
    char written[128];
    JsonWriter writer;
    json_writer_init_memory(&writer, written, sizeof(written));
    EXPECT(json_writer_begin_object(&writer));
    EXPECT(json_writer_key(&writer, "name"));
    EXPECT(json_writer_string(&writer, "A \"b\"\n"));
    EXPECT(json_writer_key(&writer, "values"));
    EXPECT(json_writer_begin_array(&writer));
    EXPECT(json_writer_int64(&writer, -5));
    EXPECT(json_writer_uint64(&writer, 18446744073709551615ULL));
    EXPECT(json_writer_double(&writer, 0.25));
    EXPECT(json_writer_bool(&writer, true));
    EXPECT(json_writer_null(&writer));
    EXPECT(json_writer_string_n(&writer, "a\0b", 3));
    EXPECT(json_writer_end_array(&writer));
    EXPECT(json_writer_end_object(&writer));
    EXPECT(json_writer_finish(&writer));
    static const char expected[] = "{\"name\":\"A \\\"b\\\"\\n\",\"values\":[-5,18446744073709551615,0.25,true,null,\"a\\u0000b\"]}";
    EXPECT(strcmp(written, expected) == 0);
    EXPECT(json_writer_get_size(&writer) == strlen(expected));

    FILE* output = tmpfile();
    EXPECT(output != NULL);
    if (output != NULL) {
        char small[3];
        json_writer_init(&writer, json_sink_file(output), small, sizeof(small));
        EXPECT(json_writer_begin_array(&writer));
        EXPECT(json_writer_string(&writer, "abc"));
        EXPECT(json_writer_end_array(&writer));
        EXPECT(json_writer_finish(&writer));
        rewind(output);
        char content[16] = "";
        EXPECT(fgets(content, sizeof(content), output) != NULL);
        EXPECT(strcmp(content, "[\"abc\"]") == 0);
        fclose(output);
    }

    json_writer_init_memory(&writer, written, sizeof(written));
    EXPECT(!json_writer_double(&writer, HUGE_VAL));
    EXPECT(json_writer_get_error(&writer) == JSON_ERROR_INVALID_NUMBER);
    EXPECT(strcmp(json_error_message(JSON_ERROR_INVALID_NUMBER), json_writer_get_error_message(&writer)) == 0);
    EXPECT(written[0] == '\0');

    return failures;
}
