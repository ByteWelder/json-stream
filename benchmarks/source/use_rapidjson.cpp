// SPDX-License-Identifier: Apache-2.0
#include "benchmark.h"

#include <rapidjson/reader.h>

namespace {

using rapidjson::SizeType;

/** Receives the events of RapidJSON's streaming (SAX) parser */
struct AllHandler : rapidjson::BaseReaderHandler<rapidjson::UTF8<>, AllHandler> {
    enum class Field { None, Id, Name, Email, Active, Age, Location, City, Latitude, Longitude, Tags, Bio };

    Output& output;
    Record* record = nullptr;
    Field field = Field::None;
    int depth = 0;

    explicit AllHandler(Output& output) : output(output) {}

    static bool equals(const char* key, SizeType length, const char* text) {
        return strlen(text) == length && memcmp(key, text, length) == 0;
    }

    bool StartObject() {
        depth++;
        if (depth == 1) {
            if (output.count == output.capacity) return false;
            record = &output.records[output.count++];
        }
        return true;
    }

    bool EndObject(SizeType) {
        depth--;
        return true;
    }

    bool StartArray() {
        if (depth == 1 && field == Field::Tags) record->tagCount = 0;
        return true;
    }

    bool Key(const char* key, SizeType length, bool) {
        if (depth == 1) {
            if (equals(key, length, "id")) field = Field::Id;
            else if (equals(key, length, "name")) field = Field::Name;
            else if (equals(key, length, "email")) field = Field::Email;
            else if (equals(key, length, "active")) field = Field::Active;
            else if (equals(key, length, "age")) field = Field::Age;
            else if (equals(key, length, "location")) field = Field::Location;
            else if (equals(key, length, "tags")) field = Field::Tags;
            else if (equals(key, length, "bio")) field = Field::Bio;
            else field = Field::None;
        } else if (depth == 2 && field != Field::None) {
            // location is the only object in a record
            if (equals(key, length, "city")) field = Field::City;
            else if (equals(key, length, "latitude")) field = Field::Latitude;
            else if (equals(key, length, "longitude")) field = Field::Longitude;
            else field = Field::Location;
        }
        return true;
    }

    bool String(const char* text, SizeType length, bool) {
        switch (field) {
            case Field::Name: return copyString(record->name, text, length);
            case Field::Email: return copyString(record->email, text, length);
            case Field::City: return copyString(record->city, text, length);
            case Field::Bio: return copyString(record->bio, text, length);
            case Field::Tags: return record->tagCount < 4 && copyString(record->tags[record->tagCount++], text, length);
            default: return field == Field::None || field == Field::Location;
        }
    }

    template <typename T>
    bool number(T value) {
        switch (field) {
            case Field::Id: record->id = static_cast<int64_t>(value); return true;
            case Field::Age: record->age = static_cast<int32_t>(value); return true;
            case Field::Latitude: record->latitude = static_cast<double>(value); return true;
            case Field::Longitude: record->longitude = static_cast<double>(value); return true;
            default: return field == Field::None || field == Field::Location;
        }
    }

    bool Int(int value) { return number(value); }
    bool Uint(unsigned value) { return number(value); }
    bool Int64(int64_t value) { return number(value); }
    bool Uint64(uint64_t value) { return number(value); }
    bool Double(double value) { return number(value); }

    bool Bool(bool value) {
        if (field == Field::Active) record->active = value;
        return true;
    }
};

struct SomeHandler : rapidjson::BaseReaderHandler<rapidjson::UTF8<>, SomeHandler> {
    enum class Field { None, Id, Name };

    Output& output;
    Record* record = nullptr;
    Field field = Field::None;
    int depth = 0;

    explicit SomeHandler(Output& output) : output(output) {}

    bool StartObject() {
        depth++;
        if (depth == 1) {
            if (output.count == output.capacity) return false;
            record = &output.records[output.count++];
        }
        return true;
    }

    bool EndObject(SizeType) {
        depth--;
        return true;
    }

    bool Key(const char* key, SizeType length, bool) {
        field = Field::None;
        if (depth == 1) {
            if (AllHandler::equals(key, length, "id")) field = Field::Id;
            else if (AllHandler::equals(key, length, "name")) field = Field::Name;
        }
        return true;
    }

    bool String(const char* text, SizeType length, bool) {
        return field != Field::Name || copyString(record->name, text, length);
    }

    template <typename T>
    bool number(T value) {
        if (field == Field::Id) record->id = static_cast<int64_t>(value);
        return true;
    }

    bool Int(int value) { return number(value); }
    bool Uint(unsigned value) { return number(value); }
    bool Int64(int64_t value) { return number(value); }
    bool Uint64(uint64_t value) { return number(value); }
    bool Double(double value) { return number(value); }
};

/** Like rapidjson::FileReadStream, for Input */
class BufferedStream {
    Input& input;
    char buffer[STREAM_BUFFER_SIZE];
    size_t position = 0;
    size_t end = 0;
    size_t consumed = 0;

    void fill() {
        consumed += end;
        position = 0;
        end = static_cast<size_t>(input.read(buffer, sizeof(buffer)));
        if (end == 0) buffer[0] = '\0';
    }

public:

    using Ch = char;

    explicit BufferedStream(Input& input) : input(input) { fill(); }

    char Peek() const { return buffer[position]; }

    char Take() {
        const char c = buffer[position];
        if (end != 0 && ++position == end) fill();
        return c;
    }

    size_t Tell() const { return consumed + position; }

    // Only used to parse in place
    char* PutBegin() { return nullptr; }
    void Put(char) {}
    void Flush() {}
    size_t PutEnd(char*) { return 0; }
};

template <unsigned flags, typename Handler, typename Stream>
bool parse(Stream& stream, Output& output) {
    Handler handler(output);
    rapidjson::Reader reader;
    return !reader.Parse<flags>(stream, handler).IsError();
}

constexpr unsigned STRICT = rapidjson::kParseValidateEncodingFlag | rapidjson::kParseFullPrecisionFlag;

}

namespace use_rapidjson {

bool allFromMemory(Input& input, Output& output) {
    rapidjson::StringStream stream(input.data);
    return parse<rapidjson::kParseDefaultFlags, AllHandler>(stream, output);
}

bool allFromStream(Input& input, Output& output) {
    BufferedStream stream(input);
    return parse<rapidjson::kParseDefaultFlags, AllHandler>(stream, output);
}

bool someFromMemory(Input& input, Output& output) {
    rapidjson::StringStream stream(input.data);
    return parse<rapidjson::kParseDefaultFlags, SomeHandler>(stream, output);
}

}

namespace use_rapidjson_strict {

bool allFromMemory(Input& input, Output& output) {
    rapidjson::StringStream stream(input.data);
    return parse<STRICT, AllHandler>(stream, output);
}

bool allFromStream(Input& input, Output& output) {
    BufferedStream stream(input);
    return parse<STRICT, AllHandler>(stream, output);
}

bool someFromMemory(Input& input, Output& output) {
    rapidjson::StringStream stream(input.data);
    return parse<STRICT, SomeHandler>(stream, output);
}

}
