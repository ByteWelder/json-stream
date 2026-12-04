// SPDX-License-Identifier: Apache-2.0
#include "read_whole.h"

#include <cJSON.h>

namespace use_cjson {

static const cJSON* get(const cJSON* object, const char* key) {
    return cJSON_GetObjectItemCaseSensitive(object, key);
}

template <size_t N>
static bool getString(const cJSON* item, char (&out)[N]) {
    return cJSON_IsString(item) && copyString(out, item->valuestring, strlen(item->valuestring));
}

template <typename T>
static bool getNumber(const cJSON* item, T& out) {
    if (!cJSON_IsNumber(item)) return false;
    out = static_cast<T>(item->valuedouble);
    return true;
}

static bool readRecord(const cJSON* object, Record& record) {
    const cJSON* active = get(object, "active");
    const cJSON* location = get(object, "location");
    const cJSON* tags = get(object, "tags");
    if (!cJSON_IsBool(active) || !cJSON_IsArray(tags)) return false;
    record.active = cJSON_IsTrue(active);
    record.tagCount = 0;
    const cJSON* tag;
    cJSON_ArrayForEach(tag, tags) {
        if (record.tagCount == 4 || !getString(tag, record.tags[record.tagCount++])) return false;
    }
    return getNumber(get(object, "id"), record.id)
        && getString(get(object, "name"), record.name)
        && getString(get(object, "email"), record.email)
        && getNumber(get(object, "age"), record.age)
        && getString(get(location, "city"), record.city)
        && getNumber(get(location, "latitude"), record.latitude)
        && getNumber(get(location, "longitude"), record.longitude)
        && getString(get(object, "bio"), record.bio);
}

static bool readSome(const cJSON* object, Record& record) {
    return getNumber(get(object, "id"), record.id) && getString(get(object, "name"), record.name);
}

static bool parse(const Input& input, Output& output, bool (*read)(const cJSON*, Record&)) {
    cJSON* root = cJSON_ParseWithLength(input.data, input.size);
    bool success = cJSON_IsArray(root);
    const cJSON* object;
    cJSON_ArrayForEach(object, root) {
        success = output.count < output.capacity && read(object, output.records[output.count++]);
        if (!success) break;
    }
    cJSON_Delete(root);
    return success;
}

bool allFromMemory(Input& input, Output& output) {
    return parse(input, output, readRecord);
}

bool allFromStream(Input& input, Output& output) {
    return parseWhole(input, output, allFromMemory);
}

bool someFromMemory(Input& input, Output& output) {
    return parse(input, output, readSome);
}

}
