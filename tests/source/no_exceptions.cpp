// SPDX-License-Identifier: Apache-2.0
// Built with -fno-exceptions -fno-rtti: the headers and their templates must not need exceptions or RTTI.

#include <json/Reader.hpp>
#include <json/reader.h>
#include <json/Writer.hpp>

#include <cstdio>
#include <string>
#include <vector>

int main() {
    const char* text = R"({"name": "Files", "version": 12, "tags": ["a", "b"], "ratio": 0.5, "on": true, "x": null})";
    json::Reader reader(text);
    std::string name;
    char shortName[16];
    int version = 0;
    std::vector<std::string> tags;
    double ratio = 0;
    bool on = false;
    std::string_view key;
    reader.enterObject();
    while (reader.nextKey(key)) {
        if (key == "name") reader.read(name);
        else if (key == "version") reader.read(version);
        else if (key == "tags") reader.readArray(tags);
        else if (key == "ratio") reader.read(ratio);
        else if (key == "on") reader.read(on);
        else if (key == "x") reader.readNull();
    }
    if (!reader.finish() || name != "Files" || version != 12 || tags.size() != 2 || !on) {
        printf("FAILED: %s\n", reader.errorMessage());
        return 1;
    }

    json::Reader second(R"("text")");
    if (!second.read(shortName) || !second.finish()) {
        return 1;
    }

    json::Reader bounded(R"(["abc", "defgh"])");
    std::vector<std::string> limited;
    std::string truncated;
    bool cut = false;
    bounded.enterArray();
    bounded.nextItem();
    bounded.read(truncated, 10);
    bounded.nextItem();
    bounded.readTruncated(truncated, 2, &cut);
    if (!bounded.finish() || truncated != "de" || !cut) {
        return 1;
    }
    json::Reader array(R"(["a", "b"])");
    if (!array.readArray(limited, 2, 1) || !array.finish()) {
        return 1;
    }

    char output[128];
    json::Writer writer(output, sizeof(output));
    writer.beginObject();
    writer.member("name", name);
    writer.member("version", version);
    writer.member("ratio", ratio);
    writer.member("on", on);
    writer.key("tags");
    writer.beginArray();
    for (const auto& tag : tags) writer.write(tag);
    writer.endArray();
    writer.endObject();
    if (!writer.finish() || std::string(output) != R"({"name":"Files","version":12,"ratio":0.5,"on":true,"tags":["a","b"]})") {
        printf("FAILED: %s %s\n", writer.errorMessage(), output);
        return 1;
    }

    JsonReader c;
    json_reader_init_memory(&c, text, 10);
    json_reader_finish(&c);
    return json_reader_get_error(&c) == JSON_ERROR_UNEXPECTED_END ? 0 : 1;
}
