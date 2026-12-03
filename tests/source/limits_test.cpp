// SPDX-License-Identifier: Apache-2.0
#include "test_helpers.h"

#include <string>
#include <vector>

using json::Error;
using json::Reader;
using namespace std::string_literals;

namespace {

/** Produces "[\"xxx...\"]" with count characters, without keeping the input in memory */
struct LongStringSource {
    size_t count;
    size_t position = 0;

    int32_t read(char* buffer, size_t size) {
        const size_t total = count + 4;
        size_t written = 0;
        while (written < size && position < total) {
            const size_t index = position++;
            buffer[written++] = index == 0 ? '[' : index == 1 || index == total - 2 ? '"' : index == total - 1 ? ']' : 'x';
        }
        return static_cast<int32_t>(written);
    }
};

} // namespace

// region Bounded strings

TEST_CASE("bounded string reads") {
    forEachReader(R"(["12345", "123456", "\u00e9\u00e9", "after"])", [](Reader& reader) {
        std::string text = "previous";
        reader.enterArray();

        REQUIRE(reader.nextItem());
        CHECK(reader.read(text, 5));
        CHECK_EQ(text, "12345");

        REQUIRE(reader.nextItem());
        CHECK_FALSE(reader.read(text, 5));
        CHECK_EQ(reader.error(), Error::Overflow);
        CHECK(text.empty());
    });

    // The limit counts decoded bytes: two escapes of 6 bytes are 4 bytes of UTF-8
    Reader reader(R"("\u00e9\u00e9")");
    std::string text;
    CHECK(reader.read(text, 4));
    CHECK_EQ(text, "\xC3\xA9\xC3\xA9");
}

TEST_CASE("bounded string reads stop early on huge strings") {
    LongStringSource source { 4'000'000 };
    char buffer[64];
    Reader reader(json::Source::from(source), buffer, sizeof(buffer));
    std::vector<std::string> strings;
    reader.enterArray();
    REQUIRE(reader.nextItem());
    std::string text;
    CHECK_FALSE(reader.read(text, 100));
    CHECK_EQ(reader.error(), Error::Overflow);
    CHECK(text.empty());
    CHECK_LT(reader.offset(), 256);
}

TEST_CASE("char arrays with a size still use the buffer read") {
    Reader reader(R"("text")");
    char buffer[8];
    CHECK(reader.read(buffer, sizeof(buffer)));
    CHECK_EQ(std::string(buffer), "text");
}

// endregion

// region Truncated strings

TEST_CASE("truncated strings") {
    struct Case {
        const char* json;
        size_t maxLength;
        std::string expected;
        bool truncated;
    };
    const Case cases[] = {
        { R"("hello world")", 5, "hello", true },
        { R"("hello")", 5, "hello", false },
        { R"("hello")", 100, "hello", false },
        { R"("")", 0, "", false },
        { R"("a")", 0, "", true },
        // A cut inside a character drops the whole character
        { "\"a\xC3\xA9\"", 2, "a", true },
        { "\"a\xC3\xA9\"", 3, "a\xC3\xA9", false },
        { "\"\xE2\x82\xAC\xE2\x82\xAC\"", 4, "\xE2\x82\xAC", true },
        { "\"\xE2\x82\xAC\xE2\x82\xAC\"", 5, "\xE2\x82\xAC", true },
        { "\"\xF0\x9F\x98\x80\xF0\x9F\x98\x80\"", 7, "\xF0\x9F\x98\x80", true },
        { "\"\xF0\x9F\x98\x80\"", 3, "", true },
        { R"("\u00e9\u00e9\u00e9")", 5, "\xC3\xA9\xC3\xA9", true },
        { R"("\ud83d\ude00!")", 4, "\xF0\x9F\x98\x80", true },
        { R"("ab\ncd")", 3, "ab\n", true },
    };
    for (const auto& item : cases) {
        INFO("json: ", item.json, " max ", item.maxLength);
        forEachReader(item.json, [&](Reader& reader) {
            std::string text = "previous";
            bool truncated = !item.truncated;
            CHECK(reader.readTruncated(text, item.maxLength, &truncated));
            CHECK_EQ(text, item.expected);
            CHECK_EQ(truncated, item.truncated);
            CHECK(reader.finish());
        });
        forEachReader(item.json, [&](Reader& reader) {
            std::vector<char> buffer(item.maxLength + 1, 'z');
            bool truncated = !item.truncated;
            CHECK(reader.readTruncated(buffer.data(), buffer.size(), &truncated));
            CHECK_EQ(std::string(buffer.data()), item.expected);
            CHECK_EQ(truncated, item.truncated);
            CHECK(reader.finish());
        });
    }
}

TEST_CASE("truncated strings skip the rest and continue") {
    LongStringSource source { 4'000'000 };
    char buffer[64];
    Reader reader(json::Source::from(source), buffer, sizeof(buffer));
    reader.enterArray();
    REQUIRE(reader.nextItem());
    char text[11];
    bool truncated = false;
    CHECK(reader.readTruncated(text, &truncated));
    CHECK_EQ(std::string(text), "xxxxxxxxxx");
    CHECK(truncated);
    CHECK_FALSE(reader.nextItem());
    CHECK(reader.finish());
}

TEST_CASE("truncated strings still check the input") {
    // The skipped part is validated too
    Reader invalidUtf8("\"abcdef\xC0\xAF\"");
    std::string text;
    CHECK_FALSE(invalidUtf8.readTruncated(text, 3));
    CHECK_EQ(invalidUtf8.error(), Error::InvalidUtf8);
    CHECK(text.empty());

    Reader notString("42");
    char buffer[8] = "garbage";
    bool truncated = true;
    CHECK_FALSE(notString.readTruncated(buffer, &truncated));
    CHECK_EQ(notString.error(), Error::UnexpectedType);
    CHECK_EQ(buffer[0], '\0');
    CHECK_FALSE(truncated);

    // A buffer can't hide an escaped NUL, a string with a length keeps it
    Reader nulBuffer(R"("ab\u0000cd")");
    CHECK_FALSE(nulBuffer.readTruncated(buffer));
    CHECK_EQ(nulBuffer.error(), Error::NulCharacter);
    Reader nulString(R"("ab\u0000cd")");
    CHECK(nulString.readTruncated(text, 4));
    CHECK_EQ(text, "ab\0c"s);
}

// endregion

// region Bounded arrays

TEST_CASE("bounded arrays") {
    forEachReader(R"({"a": ["x", "y"], "b": ["x", "y", "z"], "c": ["short", "too long"], "d": [1, 2, 3]})", [](Reader& reader) {
        std::string_view key;
        reader.enterObject();
        while (reader.nextKey(key)) {
            std::vector<std::string> strings;
            std::vector<int> numbers;
            if (key == "a") {
                CHECK(reader.readArray(strings, 2));
                CHECK_EQ(strings, std::vector<std::string> { "x", "y" });
            } else if (key == "d") {
                CHECK(reader.readArray(numbers, 3));
                CHECK_EQ(numbers, std::vector<int> { 1, 2, 3 });
                break;
            }
        }
        CHECK(reader.finish());
    });

    Reader tooMany(R"(["x", "y", "z"])");
    std::vector<std::string> strings;
    CHECK_FALSE(tooMany.readArray(strings, 2));
    CHECK_EQ(tooMany.error(), Error::Overflow);
    CHECK(strings.empty());

    Reader tooLong(R"(["short", "too long"])");
    CHECK_FALSE(tooLong.readArray(strings, 10, 5));
    CHECK_EQ(tooLong.error(), Error::Overflow);
    CHECK(strings.empty());

    Reader numbers("[1, 2, 3]");
    std::vector<int> values;
    CHECK_FALSE(numbers.readArray(values, 2));
    CHECK_EQ(numbers.error(), Error::Overflow);
}

TEST_CASE("bounded arrays stop early on huge arrays") {
    struct ManyItems {
        size_t position = 0;
        int32_t read(char* buffer, size_t size) {
            size_t written = 0;
            while (written < size) {
                buffer[written++] = position++ == 0 ? '[' : (position % 2 == 0 ? '1' : ',');
            }
            return static_cast<int32_t>(written);
        }
    } source;
    char buffer[16];
    Reader reader(json::Source::from(source), buffer, sizeof(buffer));
    std::vector<int> values;
    CHECK_FALSE(reader.readArray(values, 10));
    CHECK_EQ(reader.error(), Error::Overflow);
    CHECK_LT(reader.offset(), 64);
}

// endregion
