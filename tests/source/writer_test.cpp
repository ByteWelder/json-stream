// SPDX-License-Identifier: Apache-2.0
#include "test_helpers.h"

#include <json/Writer.hpp>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using json::Error;
using json::Reader;
using json::Writer;
using namespace std::string_literals;

namespace {

/** Collects the output of a sink */
struct StringSink {
    std::string text;
    size_t calls = 0;

    bool write(const char* data, size_t size) {
        calls++;
        text.append(data, size);
        return true;
    }
};

constexpr size_t SINK_BUFFER_SIZES[] = { 0, 1, 2, 7, 256 };

/**
 * Runs @a write on a writer to memory and on writers to a sink with every buffer size
 * @return the output, which must be the same for each
 */
template <typename F>
std::string written(F write, Error expected = Error::None) {
    char memory[1024];
    Writer inMemory(memory, sizeof(memory));
    write(inMemory);
    CHECK_EQ(inMemory.finish(), expected == Error::None);
    CHECK_EQ(inMemory.error(), expected);
    const std::string result(memory);
    for (size_t bufferSize : SINK_BUFFER_SIZES) {
        INFO("buffer size ", bufferSize);
        StringSink sink;
        std::vector<char> buffer(bufferSize);
        Writer writer(json::Sink::from(sink), buffer.data(), buffer.size());
        write(writer);
        CHECK_EQ(writer.finish(), expected == Error::None);
        CHECK_EQ(writer.error(), expected);
        if (expected == Error::None) {
            CHECK_EQ(sink.text, result);
            CHECK_EQ(writer.size(), result.size());
        }
    }
    return result;
}

template <typename T>
std::string value(T item) {
    return written([&](Writer& writer) { writer.write(item); });
}

} // namespace

TEST_CASE("writer: nested containers are written as compact JSON") {
    const std::string json = written([](Writer& writer) {
        writer.beginObject();
        writer.member("name", "Files");
        writer.member("version", 12);
        writer.key("tags");
        writer.beginArray();
        writer.write("a");
        writer.beginArray();
        writer.endArray();
        writer.beginObject();
        writer.endObject();
        writer.writeNull();
        writer.endArray();
        writer.key("owner");
        writer.beginObject();
        writer.member("id", 7);
        writer.member("admin", false);
        writer.endObject();
        writer.endObject();
    });
    CHECK_EQ(json, R"({"name":"Files","version":12,"tags":["a",[],{},null],"owner":{"id":7,"admin":false}})");
}

TEST_CASE("writer: scalar values") {
    CHECK_EQ(value(true), "true");
    CHECK_EQ(value(false), "false");
    CHECK_EQ(value(0), "0");
    CHECK_EQ(value(-1), "-1");
    CHECK_EQ(value(std::numeric_limits<int64_t>::min()), "-9223372036854775808");
    CHECK_EQ(value(std::numeric_limits<int64_t>::max()), "9223372036854775807");
    CHECK_EQ(value(std::numeric_limits<uint64_t>::max()), "18446744073709551615");
    CHECK_EQ(value(static_cast<uint8_t>(255)), "255");
    CHECK_EQ(value(static_cast<int8_t>(-128)), "-128");
    CHECK_EQ(written([](Writer& writer) { writer.writeNull(); }), "null");
    CHECK_EQ(value(""), R"("")");
    CHECK_EQ(value("text"s), R"("text")");
    CHECK_EQ(value(std::string_view("text")), R"("text")");
}

TEST_CASE("writer: doubles are written in the shortest form that reads back the same") {
    CHECK_EQ(value(0.0), "0");
    CHECK_EQ(value(-0.0), "-0");
    CHECK_EQ(value(1.0), "1");
    CHECK_EQ(value(0.1), "0.1");
    CHECK_EQ(value(-2.5), "-2.5");
    CHECK_EQ(value(1e300), "1e+300");
    CHECK_EQ(value(0.5f), "0.5");
    for (double number : { 0.1 + 0.2, 1.0 / 3.0, 5e-324, std::numeric_limits<double>::max(), -123456.789e-10 }) {
        const std::string text = value(number);
        Reader reader(text);
        double read = 0;
        REQUIRE(reader.read(read));
        CHECK_EQ(read, number);
    }
}

TEST_CASE("writer: NaN and infinity can't be written") {
    for (double number : { std::nan(""), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity() }) {
        written([&](Writer& writer) { writer.write(number); }, Error::InvalidNumber);
    }
}

TEST_CASE("writer: strings are escaped") {
    CHECK_EQ(value("a\"b\\c/d"), R"("a\"b\\c/d")");
    CHECK_EQ(value("\b\f\n\r\t"), R"("\b\f\n\r\t")");
    CHECK_EQ(value("\x01\x1f"), R"("\u0001\u001f")");
    CHECK_EQ(value("a\0b"s), R"("a\u0000b")");
    CHECK_EQ(value("\x7f"), "\"\x7f\"");
    CHECK_EQ(value("é€😀"), "\"é€😀\"");
    // Keys too
    CHECK_EQ(written([](Writer& writer) {
        writer.beginObject();
        writer.member("a\"b\n", 1);
        writer.endObject();
    }), R"({"a\"b\n":1})");
}

TEST_CASE("writer: strings that aren't well-formed UTF-8 are refused") {
    for (const char* text : { "\x80", "\xC0\xAF", "\xC3", "\xE2\x82", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xF5\x80\x80\x80", "\xFF", "\xC3\x28" }) {
        INFO("text ", text);
        written([&](Writer& writer) { writer.write(text); }, Error::InvalidUtf8);
        written([&](Writer& writer) {
            writer.beginObject();
            writer.member(text, 1);
            writer.endObject();
        }, Error::InvalidUtf8);
    }
}

TEST_CASE("writer: misuse is an error") {
    // A value in an object needs a key
    written([](Writer& writer) {
        writer.beginObject();
        writer.write(1);
    }, Error::Usage);
    // A key needs an object
    written([](Writer& writer) {
        writer.beginArray();
        writer.key("a");
    }, Error::Usage);
    written([](Writer& writer) { writer.key("a"); }, Error::Usage);
    // A key needs a value
    written([](Writer& writer) {
        writer.beginObject();
        writer.key("a");
        writer.key("b");
    }, Error::Usage);
    written([](Writer& writer) {
        writer.beginObject();
        writer.key("a");
        writer.endObject();
    }, Error::Usage);
    // Closing the wrong container
    written([](Writer& writer) {
        writer.beginObject();
        writer.endArray();
    }, Error::Usage);
    written([](Writer& writer) { writer.endObject(); }, Error::Usage);
    // One root value
    written([](Writer& writer) {
        writer.write(1);
        writer.write(2);
    }, Error::Usage);
    // finish() needs a complete root value
    written([](Writer&) {}, Error::Usage);
    written([](Writer& writer) { writer.beginArray(); }, Error::Usage);

    // Nothing can be written after finish()
    char out[16];
    Writer writer(out, sizeof(out));
    writer.write(1);
    CHECK(writer.finish());
    CHECK_FALSE(writer.write(2));
    CHECK_EQ(writer.error(), Error::Usage);
}

TEST_CASE("writer: errors are sticky") {
    StringSink sink;
    char buffer[4];
    Writer writer(json::Sink::from(sink), buffer, sizeof(buffer));
    writer.beginArray();
    writer.write(std::nan(""));
    CHECK_FALSE(writer.write(1));
    CHECK_FALSE(writer.endArray());
    CHECK_FALSE(writer.finish());
    CHECK_EQ(writer.error(), Error::InvalidNumber);
}

TEST_CASE("writer: nesting is limited to MAX_DEPTH") {
    written([](Writer& writer) {
        for (size_t i = 0; i < Writer::MAX_DEPTH; i++) writer.beginArray();
        for (size_t i = 0; i < Writer::MAX_DEPTH; i++) writer.endArray();
    });
    written([](Writer& writer) {
        for (size_t i = 0; i <= Writer::MAX_DEPTH; i++) writer.beginArray();
    }, Error::TooDeep);
}

TEST_CASE("writer: output in memory must fit with its terminator") {
    const std::string expected = R"({"a":[1,2]})";
    auto write = [](Writer& writer) {
        writer.beginObject();
        writer.key("a");
        writer.beginArray();
        writer.write(1);
        writer.write(2);
        writer.endArray();
        writer.endObject();
        return writer.finish();
    };
    for (size_t size = 1; size <= expected.size() + 2; size++) {
        INFO("size ", size);
        std::string out(size + 4, 'x');
        Writer writer(out.data(), size);
        const bool fits = size >= expected.size() + 1;
        CHECK_EQ(write(writer), fits);
        CHECK_EQ(std::string(out.c_str()), fits ? expected : "");
        CHECK_EQ(writer.error(), fits ? Error::None : Error::Overflow);
        // Nothing is written beyond the buffer
        CHECK_EQ(out.substr(size), "xxxx");
    }
}

TEST_CASE("writer: a sink that fails is an error") {
    struct Failing {
        int calls = 0;
        bool write(const char*, size_t) {
            calls++;
            return false;
        }
    } failing;
    char buffer[4];
    Writer writer(json::Sink::from(failing), buffer, sizeof(buffer));
    writer.beginArray();
    writer.write("a long string");
    CHECK_FALSE(writer.endArray());
    CHECK_FALSE(writer.finish());
    CHECK_EQ(writer.error(), Error::Source);
    CHECK_EQ(failing.calls, 1);
}

TEST_CASE("writer: the buffer is passed to the sink when it is full") {
    StringSink sink;
    char buffer[8];
    Writer writer(json::Sink::from(sink), buffer, sizeof(buffer));
    writer.write(std::string(100, 'x'));
    CHECK_EQ(sink.calls, 12);
    CHECK(writer.finish());
    CHECK_EQ(sink.calls, 13);
    CHECK_EQ(sink.text.size(), 102);
}

TEST_CASE("writer: files") {
    FILE* file = tmpfile();
    REQUIRE(file != nullptr);
    char buffer[16];
    Writer writer(json::Sink::file(file), buffer, sizeof(buffer));
    writer.beginObject();
    writer.member("text", std::string(40, 'y'));
    writer.endObject();
    REQUIRE(writer.finish());
    rewind(file);
    Reader reader(json::Source::file(file), buffer, sizeof(buffer));
    std::string text;
    std::string_view key;
    reader.enterObject();
    while (reader.nextKey(key)) {
        if (key == "text") reader.read(text);
    }
    CHECK(reader.finish());
    CHECK_EQ(text, std::string(40, 'y'));
    fclose(file);
}

TEST_CASE("writer: random strings read back the same") {
    uint32_t state = 4242;
    auto next = [&] {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    };
    const char* pieces[] = { "a", "\"", "\\", "\n", "\x01", "\x1f", "\0", "/", "é", "€", "😀", " ", "\x7f" };
    for (int iteration = 0; iteration < 2000; iteration++) {
        std::string text;
        const size_t count = next() % 20;
        for (size_t i = 0; i < count; i++) {
            const char* piece = pieces[next() % (sizeof(pieces) / sizeof(pieces[0]))];
            text.append(piece, *piece == '\0' ? 1 : strlen(piece));
        }
        INFO("iteration ", iteration);
        const std::string json = written([&](Writer& writer) {
            writer.beginArray();
            writer.write(text);
            writer.endArray();
        });
        forEachReader(json, [&](Reader& reader) {
            std::vector<std::string> strings;
            REQUIRE(reader.readArray(strings));
            CHECK(reader.finish());
            REQUIRE_EQ(strings.size(), 1);
            CHECK_EQ(strings[0], text);
        });
    }
}
