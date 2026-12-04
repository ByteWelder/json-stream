// SPDX-License-Identifier: Apache-2.0
#include "read_whole.h"

// Without parent links, jsmn's time is quadratic in the number of array items
#define JSMN_PARENT_LINKS
#define JSMN_STRICT
#define JSMN_STATIC
#include <jsmn.h>

namespace use_jsmn {

// jsmn only finds where values are: comparing keys, decoding escapes and converting numbers is up to its user

static bool equals(const char* json, const jsmntok_t& token, const char* text) {
    const auto length = static_cast<size_t>(token.end - token.start);
    return strlen(text) == length && memcmp(json + token.start, text, length) == 0;
}

static bool readHex4(const char*& in, const char* end, uint32_t& out) {
    if (end - in < 4) return false;
    out = 0;
    for (int i = 0; i < 4; i++) {
        const char c = *in++;
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return false;
        out = (out << 4) | static_cast<uint32_t>(digit);
    }
    return true;
}

static bool decodeString(const char* in, const char* end, char* out, size_t size) {
    const char* limit = out + size - 1;
    while (in < end) {
        // Up to the next escape
        const auto* escape = static_cast<const char*>(memchr(in, '\\', static_cast<size_t>(end - in)));
        const auto plain = static_cast<size_t>((escape != nullptr ? escape : end) - in);
        if (plain > static_cast<size_t>(limit - out)) return false;
        memcpy(out, in, plain);
        out += plain;
        in += plain;
        if (in == end) break;

        in++;
        char bytes[4];
        size_t count = 1;
        const char c = *in++;
        switch (c) {
            case 'b': bytes[0] = '\b'; break;
            case 'f': bytes[0] = '\f'; break;
            case 'n': bytes[0] = '\n'; break;
            case 'r': bytes[0] = '\r'; break;
            case 't': bytes[0] = '\t'; break;
            case 'u': {
                uint32_t code;
                if (!readHex4(in, end, code)) return false;
                if (code >= 0xD800 && code <= 0xDBFF) {
                    uint32_t low;
                    if (end - in < 6 || in[0] != '\\' || in[1] != 'u') return false;
                    in += 2;
                    if (!readHex4(in, end, low) || low < 0xDC00 || low > 0xDFFF) return false;
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                }
                if (code < 0x80) {
                    bytes[0] = static_cast<char>(code);
                } else if (code < 0x800) {
                    count = 2;
                    bytes[0] = static_cast<char>(0xC0 | (code >> 6));
                } else if (code < 0x10000) {
                    count = 3;
                    bytes[0] = static_cast<char>(0xE0 | (code >> 12));
                } else {
                    count = 4;
                    bytes[0] = static_cast<char>(0xF0 | (code >> 18));
                }
                for (size_t i = 1; i < count; i++) {
                    bytes[i] = static_cast<char>(0x80 | ((code >> (6 * (count - 1 - i))) & 0x3F));
                }
                break;
            }
            default: bytes[0] = c; break;
        }
        if (count > static_cast<size_t>(limit - out)) return false;
        for (size_t i = 0; i < count; i++) *out++ = bytes[i];
    }
    *out = '\0';
    return true;
}

template <size_t N>
static bool getString(const char* json, const jsmntok_t& token, char (&out)[N]) {
    return token.type == JSMN_STRING && decodeString(json + token.start, json + token.end, out, N);
}

// A number is always followed by a delimiter, where strtoll() and strtod() stop

template <typename T>
static bool getInteger(const char* json, const jsmntok_t& token, T& out) {
    char* end;
    out = static_cast<T>(strtoll(json + token.start, &end, 10));
    return token.type == JSMN_PRIMITIVE && end == json + token.end;
}

static bool getDouble(const char* json, const jsmntok_t& token, double& out) {
    char* end;
    out = strtod(json + token.start, &end);
    return token.type == JSMN_PRIMITIVE && end == json + token.end;
}

/** @return the index of the token after the value at @a index and everything in it */
static int next(const jsmntok_t* tokens, int count, int index) {
    const int end = tokens[index].end;
    do {
        index++;
    } while (index < count && tokens[index].start < end);
    return index;
}

static bool readLocation(const char* json, const jsmntok_t* tokens, int count, int object, Record& record) {
    int i = object + 1;
    for (int member = 0; member < tokens[object].size; member++) {
        const jsmntok_t& key = tokens[i];
        const jsmntok_t& value = tokens[i + 1];
        bool success = true;
        if (equals(json, key, "city")) success = getString(json, value, record.city);
        else if (equals(json, key, "latitude")) success = getDouble(json, value, record.latitude);
        else if (equals(json, key, "longitude")) success = getDouble(json, value, record.longitude);
        if (!success) return false;
        i = next(tokens, count, i + 1);
    }
    return true;
}

static bool readRecord(const char* json, const jsmntok_t* tokens, int count, int object, Record& record) {
    int i = object + 1;
    for (int member = 0; member < tokens[object].size; member++) {
        const jsmntok_t& key = tokens[i];
        const jsmntok_t& value = tokens[i + 1];
        bool success = true;
        if (equals(json, key, "id")) success = getInteger(json, value, record.id);
        else if (equals(json, key, "name")) success = getString(json, value, record.name);
        else if (equals(json, key, "email")) success = getString(json, value, record.email);
        else if (equals(json, key, "active")) record.active = json[value.start] == 't';
        else if (equals(json, key, "age")) success = getInteger(json, value, record.age);
        else if (equals(json, key, "location")) success = readLocation(json, tokens, count, i + 1, record);
        else if (equals(json, key, "tags")) {
            if (value.size > 4) return false;
            record.tagCount = static_cast<size_t>(value.size);
            for (int tag = 0; tag < value.size; tag++) {
                if (!getString(json, tokens[i + 2 + tag], record.tags[tag])) return false;
            }
        } else if (equals(json, key, "bio")) success = getString(json, value, record.bio);
        if (!success) return false;
        i = next(tokens, count, i + 1);
    }
    return true;
}

static bool readSome(const char* json, const jsmntok_t* tokens, int count, int object, Record& record) {
    int i = object + 1;
    for (int member = 0; member < tokens[object].size; member++) {
        bool success = true;
        if (equals(json, tokens[i], "id")) success = getInteger(json, tokens[i + 1], record.id);
        else if (equals(json, tokens[i], "name")) success = getString(json, tokens[i + 1], record.name);
        if (!success) return false;
        i = next(tokens, count, i + 1);
    }
    return true;
}

static bool parse(const Input& input, Output& output, bool (*read)(const char*, const jsmntok_t*, int, int, Record&)) {
    // The documented way to parse a document of unknown size: count the tokens first
    jsmn_parser parser;
    jsmn_init(&parser);
    const int needed = jsmn_parse(&parser, input.data, input.size, nullptr, 0);
    if (needed <= 0) return false;
    auto* tokens = static_cast<jsmntok_t*>(malloc(sizeof(jsmntok_t) * static_cast<size_t>(needed)));
    if (tokens == nullptr) return false;
    jsmn_init(&parser);
    const int count = jsmn_parse(&parser, input.data, input.size, tokens, static_cast<unsigned>(needed));
    bool success = count > 0 && tokens[0].type == JSMN_ARRAY;
    for (int i = 1; success && i < count; i = next(tokens, count, i)) {
        success = output.count < output.capacity && read(input.data, tokens, count, i, output.records[output.count++]);
    }
    free(tokens);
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
