// SPDX-License-Identifier: Apache-2.0
#include <json/Reader.hpp>

#include <cstdio>
#include <string>
#include <vector>

extern "C" void example_c(void);

extern "C" void app_main(void) {
    const char* json = R"({"name": "Files", "version": 12, "tags": ["tools", "storage"], "unknown": {"x": [1, 2]}})";

    std::string name;
    int version = 0;
    std::vector<std::string> tags;

    json::Reader reader(json);
    std::string_view key;
    reader.enterObject();
    while (reader.nextKey(key)) {
        if (key == "name") reader.read(name);
        else if (key == "version") reader.read(version);
        else if (key == "tags") reader.readArray(tags);
    }
    if (!reader.finish()) {
        printf("Invalid JSON: %s at %u\n", reader.errorMessage(), static_cast<unsigned>(reader.offset()));
        return;
    }
    printf("%s %d with %u tags\n", name.c_str(), version, static_cast<unsigned>(tags.size()));

    example_c();
}
