// SPDX-License-Identifier: Apache-2.0
#include "benchmark.h"

#include <json/Reader.hpp>

namespace use_json_stream {

static bool readAll(json::Reader& reader, Output& output) {
    std::string_view key;
    reader.enterArray();
    while (reader.nextItem()) {
        if (output.count == output.capacity) return false;
        Record& record = output.records[output.count++];
        reader.enterObject();
        while (reader.nextKey(key)) {
            if (key == "id") reader.read(record.id);
            else if (key == "name") reader.read(record.name);
            else if (key == "email") reader.read(record.email);
            else if (key == "active") reader.read(record.active);
            else if (key == "age") reader.read(record.age);
            else if (key == "location") {
                reader.enterObject();
                while (reader.nextKey(key)) {
                    if (key == "city") reader.read(record.city);
                    else if (key == "latitude") reader.read(record.latitude);
                    else if (key == "longitude") reader.read(record.longitude);
                }
            } else if (key == "tags") {
                record.tagCount = 0;
                reader.enterArray();
                while (reader.nextItem()) {
                    if (record.tagCount == 4) return false;
                    reader.read(record.tags[record.tagCount++]);
                }
            } else if (key == "bio") reader.read(record.bio);
        }
    }
    return reader.finish();
}

bool allFromMemory(Input& input, Output& output) {
    json::Reader reader(std::string_view(input.data, input.size));
    return readAll(reader, output);
}

bool allFromStream(Input& input, Output& output) {
    char buffer[STREAM_BUFFER_SIZE];
    json::Reader reader(json::Source::from(input), buffer, sizeof(buffer));
    return readAll(reader, output);
}

bool someFromMemory(Input& input, Output& output) {
    json::Reader reader(std::string_view(input.data, input.size));
    std::string_view key;
    reader.enterArray();
    while (reader.nextItem()) {
        if (output.count == output.capacity) return false;
        Record& record = output.records[output.count++];
        reader.enterObject();
        while (reader.nextKey(key)) {
            if (key == "id") reader.read(record.id);
            else if (key == "name") reader.read(record.name);
        }
    }
    return reader.finish();
}

}
