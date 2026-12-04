// SPDX-License-Identifier: Apache-2.0
#include "scenarios.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

Document createDocument(size_t recordCount) {
    static const char* const names[] = { "Alice Janssens", "Bob O'Neil", "Zoë Müller", "Chloé Dubois", "李小龙" };
    static const char* const cities[] = { "Gent", "São Paulo", "Berlin", "New York", "Reykjavík" };
    static const char* const tags[] = { "admin", "storage", "tools", "beta" };
    struct Text { const char* json; const char* decoded; };
    // Mostly plain text, as in most JSON
    static const Text bios[] = {
        { "Writes firmware for small devices and likes long walks.", "Writes firmware for small devices and likes long walks." },
        { "Line one\\nLine two with a \\\"quote\\\" in it", "Line one\nLine two with a \"quote\" in it" },
        { "Collects old computers, mostly from the eighties.", "Collects old computers, mostly from the eighties." },
        { "Caf\\u00e9 owner \\ud83d\\ude00", "Caf\xC3\xA9 owner \xF0\x9F\x98\x80" },
        { "", "" },
    };

    uint32_t state = 12345;
    auto random = [&state](uint32_t limit) {
        state = state * 1664525 + 1013904223;
        return (state >> 8) % limit;
    };

    Document document;
    document.json = "[";
    for (size_t i = 0; i < recordCount; i++) {
        Record record {};
        record.id = 1000000000000 + static_cast<int64_t>(random(1000000)) * 1000 + static_cast<int64_t>(i);
        snprintf(record.name, sizeof(record.name), "%s", names[random(5)]);
        snprintf(record.email, sizeof(record.email), "user%u@example.com", static_cast<unsigned>(random(100000)));
        record.active = random(2) == 1;
        record.age = static_cast<int32_t>(18 + random(60));
        snprintf(record.city, sizeof(record.city), "%s", cities[random(5)]);
        char latitude[16];
        char longitude[16];
        snprintf(latitude, sizeof(latitude), "%d.%06u", static_cast<int>(random(180)) - 90, static_cast<unsigned>(random(1000000)));
        snprintf(longitude, sizeof(longitude), "%d.%06u", static_cast<int>(random(360)) - 180, static_cast<unsigned>(random(1000000)));
        record.latitude = strtod(latitude, nullptr);
        record.longitude = strtod(longitude, nullptr);
        record.tagCount = random(5);
        std::string tagList;
        for (size_t tag = 0; tag < record.tagCount; tag++) {
            snprintf(record.tags[tag], sizeof(record.tags[tag]), "%s", tags[random(4)]);
            tagList += std::string(tag > 0 ? "," : "") + '"' + record.tags[tag] + '"';
        }
        const Text& bio = bios[random(5)];
        snprintf(record.bio, sizeof(record.bio), "%s", bio.decoded);

        char text[512];
        snprintf(
            text, sizeof(text),
            "%s{\"id\":%lld,\"name\":\"%s\",\"email\":\"%s\",\"active\":%s,\"age\":%d,"
            "\"location\":{\"city\":\"%s\",\"latitude\":%s,\"longitude\":%s},\"tags\":[%s],\"bio\":\"%s\"}",
            i > 0 ? "," : "", static_cast<long long>(record.id), record.name, record.email, record.active ? "true" : "false",
            static_cast<int>(record.age), record.city, latitude, longitude, tagList.c_str(), bio.json
        );
        document.json += text;
        document.expected.push_back(record);
    }
    document.json += "]";
    return document;
}

static bool isSame(const Record& a, const Record& b, bool allFields) {
    if (a.id != b.id || strcmp(a.name, b.name) != 0) return false;
    if (!allFields) return true;
    // ArduinoJson stores short decimals as float, and RapidJSON doesn't round exactly by default
    const bool sameLocation = std::fabs(a.latitude - b.latitude) < 1e-6 && std::fabs(a.longitude - b.longitude) < 1e-6;
    if (!sameLocation || strcmp(a.email, b.email) != 0 || a.active != b.active || a.age != b.age
        || strcmp(a.city, b.city) != 0 || a.tagCount != b.tagCount || strcmp(a.bio, b.bio) != 0) {
        return false;
    }
    for (size_t i = 0; i < a.tagCount; i++) {
        if (strcmp(a.tags[i], b.tags[i]) != 0) return false;
    }
    return true;
}

void verify(const Library& library, const Scenario& scenario, const Document& document) {
    std::vector<Record> records(document.expected.size());
    Input input { document.json.data(), document.json.size() };
    Output output { records.data(), records.size(), 0 };
    bool success = (library.*scenario.parse)(input, output) && output.count == records.size();
    for (size_t i = 0; success && i < records.size(); i++) {
        success = isSame(records[i], document.expected[i], scenario.allFields);
        if (!success) fprintf(stderr, "Record %zu differs\n", i);
    }
    if (!success) {
        fprintf(stderr, "%s gave a wrong result for \"%s\"\n", library.name, scenario.name);
        exit(1);
    }
}
