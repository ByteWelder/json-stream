// SPDX-License-Identifier: Apache-2.0
#include "benchmark.h"

#include <ArduinoJson.h>

namespace use_arduinojson {

template <size_t N>
static bool getString(JsonVariantConst value, char (&out)[N]) {
    const auto string = value.as<JsonString>();
    return copyString(out, string.c_str(), string.size());
}

static bool readRecords(const JsonDocument& document, Output& output) {
    for (JsonObjectConst object : document.as<JsonArrayConst>()) {
        if (output.count == output.capacity) return false;
        Record& record = output.records[output.count++];
        record.id = object["id"].as<int64_t>();
        record.active = object["active"].as<bool>();
        record.age = object["age"].as<int32_t>();
        const JsonObjectConst location = object["location"];
        record.latitude = location["latitude"].as<double>();
        record.longitude = location["longitude"].as<double>();
        record.tagCount = 0;
        for (JsonVariantConst tag : object["tags"].as<JsonArrayConst>()) {
            if (record.tagCount == 4 || !getString(tag, record.tags[record.tagCount++])) return false;
        }
        if (!getString(object["name"], record.name)
            || !getString(object["email"], record.email)
            || !getString(location["city"], record.city)
            || !getString(object["bio"], record.bio)) {
            return false;
        }
    }
    return true;
}

/** ArduinoJson reads streams byte by byte, its documentation recommends to add a buffer */
class BufferedReader {
    Input& input;
    char buffer[STREAM_BUFFER_SIZE];
    size_t position = 0;
    size_t end = 0;

public:

    explicit BufferedReader(Input& input) : input(input) {}

    int read() {
        if (position == end) {
            end = static_cast<size_t>(input.read(buffer, sizeof(buffer)));
            position = 0;
            if (end == 0) return -1;
        }
        return static_cast<unsigned char>(buffer[position++]);
    }

    size_t readBytes(char* out, size_t size) {
        size_t count = 0;
        int c;
        while (count < size && (c = read()) >= 0) {
            out[count++] = static_cast<char>(c);
        }
        return count;
    }
};

bool allFromMemory(Input& input, Output& output) {
    JsonDocument document;
    return !deserializeJson(document, input.data, input.size) && readRecords(document, output);
}

bool allFromStream(Input& input, Output& output) {
    BufferedReader reader(input);
    JsonDocument document;
    return !deserializeJson(document, reader) && readRecords(document, output);
}

bool someFromMemory(Input& input, Output& output) {
    // The documented way to read a part of a document: other values aren't stored
    JsonDocument filter;
    filter[0]["id"] = true;
    filter[0]["name"] = true;
    JsonDocument document;
    if (deserializeJson(document, input.data, input.size, DeserializationOption::Filter(filter))) return false;
    for (JsonObjectConst object : document.as<JsonArrayConst>()) {
        if (output.count == output.capacity) return false;
        Record& record = output.records[output.count++];
        record.id = object["id"].as<int64_t>();
        if (!getString(object["name"], record.name)) return false;
    }
    return true;
}

}
