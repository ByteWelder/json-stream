// SPDX-License-Identifier: Apache-2.0
#include <json/reader.h>

#include <stdio.h>
#include <string.h>

void example_c(void) {
    static const char json[] = "{\"name\": \"Files\", \"version\": 12}";
    char name[32] = "";
    int32_t version = 0;
    const char* key;
    size_t key_length;

    JsonReader reader;
    json_reader_init_memory(&reader, json, strlen(json));
    json_reader_enter_object(&reader);
    while (json_reader_next_key(&reader, &key, &key_length)) {
        if (json_key_equals(key, key_length, "name")) {
            json_reader_read_string(&reader, name, sizeof(name));
        } else if (json_key_equals(key, key_length, "version")) {
            json_reader_read_int32(&reader, &version);
        }
    }
    if (!json_reader_finish(&reader)) {
        printf("Invalid JSON: %s\n", json_reader_get_error_message(&reader));
        return;
    }
    printf("C: %s %ld\n", name, (long)version);
}
