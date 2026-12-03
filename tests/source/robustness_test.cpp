// SPDX-License-Identifier: Apache-2.0
// Malformed input and known attacks on JSON parsers.
// The corpus follows the categories of JSONTestSuite (https://github.com/nst/JSONTestSuite).

#include "test_helpers.h"

#include <cstdint>
#include <string>

using json::Error;
using json::Reader;
using json::Type;
using namespace std::string_literals;

namespace {

/** Reads every value by its type, so strings are decoded and keys are stored */
void walkValue(Reader& reader) {
    switch (reader.peek()) {
        case Type::Object: {
            reader.enterObject();
            std::string_view key;
            while (reader.nextKey(key)) {
                walkValue(reader);
            }
            break;
        }
        case Type::Array:
            reader.enterArray();
            while (reader.nextItem()) {
                walkValue(reader);
            }
            break;
        case Type::String: {
            std::string text;
            reader.read(text);
            break;
        }
        case Type::Bool: {
            bool value;
            reader.read(value);
            break;
        }
        case Type::Null:
            reader.readNull();
            break;
        default:
            reader.skip();
            break;
    }
}

Error walk(Reader& reader) {
    walkValue(reader);
    reader.finish();
    return reader.error();
}

Error validate(Reader& reader) {
    reader.finish();
    return reader.error();
}

/** Checks that skipping and reading give the same result, for every chunk size */
void checkDocument(const std::string& json, Error expected) {
    INFO("json: ", json);
    forEachReader(json, [&](Reader& reader) {
        CHECK_EQ(validate(reader), expected);
    });
    forEachReader(json, [&](Reader& reader) {
        CHECK_EQ(walk(reader), expected);
    });
}

struct Case {
    std::string json;
    Error expected;
};

/** Produces prefix, then repeat count times, then suffix, without keeping the input in memory */
struct RepeatSource {
    std::string prefix;
    std::string repeat;
    size_t count;
    std::string suffix;
    size_t position = 0;
    size_t reads = 0;

    size_t size() const { return prefix.size() + repeat.size() * count + suffix.size(); }

    char at(size_t index) const {
        if (index < prefix.size()) return prefix[index];
        index -= prefix.size();
        if (index < repeat.size() * count) return repeat[index % repeat.size()];
        return suffix[index - repeat.size() * count];
    }

    int32_t read(char* buffer, size_t bufferSize) {
        reads++;
        size_t written = 0;
        while (written < bufferSize && position < size()) {
            buffer[written++] = at(position++);
        }
        return static_cast<int32_t>(written);
    }
};

/** Deterministic pseudo-random numbers, so a failure can be reproduced */
struct Random {
    uint32_t state;

    uint32_t next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    size_t below(size_t limit) { return next() % limit; }
};

} // namespace

// region Corpus

TEST_CASE("valid documents") {
    const Case cases[] = {
        { "[]", Error::None },
        { "{}", Error::None },
        { "[[]]", Error::None },
        { R"([""])", Error::None },
        { "123", Error::None },
        { "-0", Error::None },
        { R"("text")", Error::None },
        { "true", Error::None },
        { "false", Error::None },
        { "null", Error::None },
        { " \t\r\n[ \t\r\n1 \t\r\n] \t\r\n", Error::None },
        { "[0e1, 0E+1, 1e-1, -1.5e-10, 1E22, 1e-400, 123456789012345678901234567890]", Error::None },
        { R"({"": 0, "a": {"b": {"c": []}}})", Error::None },
        { R"({"a": "b", "a": "c"})", Error::None },
        { R"(["\u0000", "\"\\\/\b\f\n\r\t"])", Error::None },
        { R"(["\uD83D\uDE00", "\uDBFF\uDFFF", "\uFFFF", "\u2028\u2029"])", Error::None },
        { "[\"\x7F\", \"\xC2\x80\", \"\xEF\xBF\xBF\", \"\xF4\x8F\xBF\xBF\", \"\xE2\x80\xA8\"]", Error::None },
        { "\xEF\xBB\xBF[]", Error::None },
    };
    for (const auto& item : cases) {
        checkDocument(item.json, item.expected);
    }
}

TEST_CASE("broken structure") {
    const Case cases[] = {
        { "", Error::UnexpectedEnd },
        { " ", Error::UnexpectedEnd },
        { "[", Error::UnexpectedEnd },
        { "{", Error::UnexpectedEnd },
        { "[\n", Error::UnexpectedEnd },
        { R"({"a":)", Error::UnexpectedEnd },
        { R"({"a")", Error::UnexpectedEnd },
        { "]", Error::Syntax },
        { "}", Error::Syntax },
        { "[}", Error::Syntax },
        { "{]", Error::Syntax },
        { "[1}", Error::Syntax },
        { R"({"a":1])", Error::Syntax },
        { "[1,]", Error::Syntax },
        { "[,]", Error::Syntax },
        { "[,1]", Error::Syntax },
        { "[1,,2]", Error::Syntax },
        { "{,}", Error::Syntax },
        { R"({"a":1,})", Error::Syntax },
        { R"({"a":1,,"b":2})", Error::Syntax },
        { R"({"a"})", Error::Syntax },
        { R"({"a":})", Error::Syntax },
        { R"({"a" 1})", Error::Syntax },
        { R"({"a"::1})", Error::Syntax },
        { R"({:1})", Error::Syntax },
        { R"({1:1})", Error::Syntax },
        { R"({null:1})", Error::Syntax },
        { R"({a:1})", Error::Syntax },
        { R"({'a':1})", Error::Syntax },
        { R"(['a'])", Error::Syntax },
        { R"({"a":1 "b":2})", Error::Syntax },
        { R"(["a" "b"])", Error::Syntax },
        { "[1 2]", Error::Syntax },
        { "[1]x", Error::Syntax },
        { "[1]]", Error::Syntax },
        { "{}}", Error::Syntax },
        { "[][]", Error::Syntax },
        { "1 2", Error::Syntax },
        { R"({"a":1}{)", Error::Syntax },
        { "/* comment */ []", Error::Syntax },
        { "[] // comment", Error::Syntax },
        { "[1] # comment", Error::Syntax },
        { "[True]", Error::Syntax },
        { "[NULL]", Error::Syntax },
        { "[undefined]", Error::Syntax },
        { "[nul]", Error::Syntax },
        { "[tru]", Error::Syntax },
        { "[falsey]", Error::Syntax },
        { "[nulll]", Error::Syntax },
        { "[NaN]", Error::Syntax },
        { "[nan]", Error::Syntax },
        { "[Infinity]", Error::Syntax },
        { "[-Infinity]", Error::Syntax },
        { "nul", Error::UnexpectedEnd },
    };
    for (const auto& item : cases) {
        checkDocument(item.json, item.expected);
    }
}

TEST_CASE("broken numbers") {
    const Case cases[] = {
        { "[01]", Error::Syntax },
        { "[-01]", Error::Syntax },
        { "[00]", Error::Syntax },
        { "[1,000]", Error::Syntax },
        { "[1.]", Error::Syntax },
        { "[.1]", Error::Syntax },
        { "[1.e1]", Error::Syntax },
        { "[1e]", Error::Syntax },
        { "[1e+]", Error::Syntax },
        { "[1e1.5]", Error::Syntax },
        { "[-]", Error::Syntax },
        { "[- 1]", Error::Syntax },
        { "[--1]", Error::Syntax },
        { "[+1]", Error::Syntax },
        { "[0x1F]", Error::Syntax },
        { "[1_000]", Error::Syntax },
        { "[1.5.5]", Error::Syntax },
        { "[\xD9\xA1]", Error::Syntax },
        { "[\xEF\xBC\x91]", Error::Syntax },
        { "-", Error::UnexpectedEnd },
        { "1e", Error::UnexpectedEnd },
    };
    for (const auto& item : cases) {
        checkDocument(item.json, item.expected);
    }
}

TEST_CASE("broken strings") {
    const Case cases[] = {
        { R"(["])", Error::UnexpectedEnd },
        { R"(["abc])", Error::UnexpectedEnd },
        { R"(["\"])", Error::UnexpectedEnd },
        { R"(["\)", Error::UnexpectedEnd },
        { R"(["\u00)", Error::UnexpectedEnd },
        { R"(["\x41"])", Error::Syntax },
        { R"(["\a"])", Error::Syntax },
        { R"(["\U0041"])", Error::Syntax },
        { R"(["\u12"])", Error::Syntax },
        { R"(["\u12G4"])", Error::Syntax },
        { R"(["\'"])", Error::Syntax },
        { R"(["\ud800"])", Error::Syntax },
        { R"(["\udc00"])", Error::Syntax },
        { R"(["\ud800\u0041"])", Error::Syntax },
        { R"(["\ud800\ud800"])", Error::Syntax },
        { R"(["\ud800x"])", Error::Syntax },
        { R"(["\ud800\n"])", Error::Syntax },
        { "[\"\t\"]", Error::Syntax },
        { "[\"\n\"]", Error::Syntax },
        { "[\"\r\"]", Error::Syntax },
        { "[\"\x01\"]", Error::Syntax },
        { "[\"\x1F\"]", Error::Syntax },
        { "[\"a\x00 b\"]"s, Error::Syntax },
    };
    for (const auto& item : cases) {
        checkDocument(item.json, item.expected);
    }
}

TEST_CASE("invalid UTF-8") {
    const Case cases[] = {
        // A continuation byte without a lead byte
        { "[\"\x80\"]", Error::InvalidUtf8 },
        { "[\"\xBF\"]", Error::InvalidUtf8 },
        // Overlong encodings of '/', '"' and NUL, which could bypass filters
        { "[\"\xC0\xAF\"]", Error::InvalidUtf8 },
        { "[\"\xC0\xA2\"]", Error::InvalidUtf8 },
        { "[\"\xC0\x80\"]", Error::InvalidUtf8 },
        { "[\"\xC1\xBF\"]", Error::InvalidUtf8 },
        { "[\"\xE0\x80\xAF\"]", Error::InvalidUtf8 },
        { "[\"\xE0\x9F\xBF\"]", Error::InvalidUtf8 },
        { "[\"\xF0\x80\x80\xAF\"]", Error::InvalidUtf8 },
        { "[\"\xF0\x8F\xBF\xBF\"]", Error::InvalidUtf8 },
        // UTF-16 surrogates encoded as UTF-8
        { "[\"\xED\xA0\x80\"]", Error::InvalidUtf8 },
        { "[\"\xED\xBF\xBF\"]", Error::InvalidUtf8 },
        // Beyond U+10FFFF
        { "[\"\xF4\x90\x80\x80\"]", Error::InvalidUtf8 },
        { "[\"\xF5\x80\x80\x80\"]", Error::InvalidUtf8 },
        // Bytes that never occur in UTF-8
        { "[\"\xF8\x88\x80\x80\x80\"]", Error::InvalidUtf8 },
        { "[\"\xFE\"]", Error::InvalidUtf8 },
        { "[\"\xFF\"]", Error::InvalidUtf8 },
        // Sequences that end early
        { "[\"\xC3\"]", Error::InvalidUtf8 },
        { "[\"\xE2\x82\"]", Error::InvalidUtf8 },
        { "[\"\xF0\x9F\x98\"]", Error::InvalidUtf8 },
        { "[\"\xC3\x28\"]", Error::InvalidUtf8 },
        { "[\"\xE2\x28\xA1\"]", Error::InvalidUtf8 },
        // A sequence that swallows the closing quote or an escape
        { "[\"\xC3\\n\"]", Error::InvalidUtf8 },
        { "[\"\xC3", Error::UnexpectedEnd },
        // In keys too
        { "{\"\xC0\xAF\": 1}", Error::InvalidUtf8 },
    };
    for (const auto& item : cases) {
        checkDocument(item.json, item.expected);
    }
}

TEST_CASE("whitespace and byte order marks") {
    const Case cases[] = {
        { "[\f1]", Error::Syntax },
        { "[\v1]", Error::Syntax },
        { "[\xC2\xA0 1]", Error::Syntax },
        { "[\xE2\x80\xA8 1]", Error::Syntax },
        { "[\xE3\x80\x80 1]", Error::Syntax },
        { "[\x80]", Error::Syntax },
        { "[\x00]"s, Error::Syntax },
        { "\x00"s, Error::Syntax },
        { "[]\x00"s, Error::Syntax },
        { "\xEF\xBB\xBF\xEF\xBB\xBF[]", Error::Syntax },
        { "\xEF\xBB[]", Error::Syntax },
        { " \xEF\xBB\xBF[]", Error::Syntax },
        { "[\xEF\xBB\xBF]", Error::Syntax },
        { "\xFE\xFF[]", Error::Syntax },
        { "\xFF\xFE[]", Error::Syntax },
    };
    for (const auto& item : cases) {
        checkDocument(item.json, item.expected);
    }
}

// endregion

// region Truncation and mutation

TEST_CASE("every truncation of a document fails") {
    const std::string json = "\xEF\xBB\xBF" R"({"a": [1, -2.5e+3, true, false, null], "b\u0041": {"c": "d\n\uD83D\uDE00"}, "e": "é😀", "f": {}, "g": []})";
    for (size_t length = 0; length < json.size(); length++) {
        const std::string prefix = json.substr(0, length);
        INFO("length ", length);
        forEachReader(prefix, [](Reader& reader) {
            CHECK_NE(walk(reader), Error::None);
        });
    }
    checkDocument(json, Error::None);
}

TEST_CASE("mutated documents never crash and give the same result for every chunk size") {
    const std::string valid = R"({"name": "Files", "tags": ["a", "b\"c", "é"], "size": -12.5e3, "nested": {"x": [true, false, null, {}]}, "id": 7})";
    const char alphabet[] = "{}[]\",:\\/ \t\n0123456789-+.eEtrufalsn\xC3\xA9\xF0\x9F\x98\x80\x00\x1F\x80\xFF";
    Random random { 12345 };
    for (int iteration = 0; iteration < 5000; iteration++) {
        std::string json = valid;
        const size_t mutations = 1 + random.below(4);
        for (size_t i = 0; i < mutations; i++) {
            const size_t position = random.below(json.size() + 1);
            const char c = alphabet[random.below(sizeof(alphabet) - 1)];
            switch (random.below(4)) {
                case 0:
                    if (position < json.size()) json[position] = c;
                    break;
                case 1:
                    json.insert(position, 1, c);
                    break;
                case 2:
                    if (position < json.size()) json.erase(position, 1);
                    break;
                default: {
                    const size_t length = random.below(8);
                    json.insert(position, json.substr(random.below(json.size()), length));
                    break;
                }
            }
        }
        INFO("iteration ", iteration, " json: ", json);

        Reader memory(json);
        const Error skipped = validate(memory);
        Reader memoryWalk(json);
        const Error walked = walk(memoryWalk);
        // Walking stores keys, so it may also refuse long keys or an escaped NUL in a key
        if (walked != Error::KeyTooLong && walked != Error::NulCharacter) {
            CHECK_EQ(walked, skipped);
        }
        for (size_t chunkSize : CHUNK_SIZES) {
            ChunkedSource source { json, chunkSize };
            std::vector<char> buffer(chunkSize);
            Reader chunked(json::Source::from(source), buffer.data(), buffer.size());
            CHECK_EQ(walk(chunked), walked);
        }
    }
}

TEST_CASE("random bytes never crash") {
    Random random { 987654321 };
    for (int iteration = 0; iteration < 5000; iteration++) {
        std::string json(random.below(64), '\0');
        for (auto& c : json) {
            c = static_cast<char>(random.next());
        }
        Reader reader(json);
        walk(reader);
        Reader skipping(json);
        validate(skipping);
    }
}

// endregion

// region Attacks

TEST_CASE("attack: deep nesting stops at the depth limit with constant stack use") {
    // Recursive parsers overflow their stack on input like this
    for (const char* repeat : { "[", "{\"a\":", "[{\"a\":" }) {
        INFO("repeat ", repeat);
        RepeatSource source { "", repeat, 10'000'000, "" };
        char buffer[16];
        Reader reader(json::Source::from(source), buffer, sizeof(buffer));
        CHECK_FALSE(reader.finish());
        CHECK_EQ(reader.error(), Error::TooDeep);
        // It stops reading right away instead of consuming the rest of the input
        CHECK_LT(reader.offset(), 512);
    }

    // Skipping and reading have the same limit
    std::string deep(Reader::MAX_DEPTH + 1, '[');
    deep.append(Reader::MAX_DEPTH + 1, ']');
    checkDocument(deep, Error::TooDeep);
}

TEST_CASE("attack: huge input is streamed through a tiny buffer") {
    // 1 million items: memory use doesn't grow with the input
    RepeatSource source { "[", "123456789,", 1'000'000, "0]" };
    char buffer[4];
    Reader reader(json::Source::from(source), buffer, sizeof(buffer));
    size_t count = 0;
    reader.enterArray();
    while (reader.nextItem()) {
        count++;
    }
    CHECK(reader.finish());
    CHECK_EQ(count, 1'000'001);
}

TEST_CASE("attack: huge strings, numbers and keys") {
    // A string of 4 MB can be skipped or streamed, but doesn't fit a buffer
    {
        RepeatSource source { "[\"", "x", 4'000'000, "\"]" };
        char buffer[32];
        Reader reader(json::Source::from(source), buffer, sizeof(buffer));
        CHECK(reader.finish());
    }
    {
        RepeatSource source { "\"", "x", 4'000'000, "\"" };
        char buffer[32];
        Reader reader(json::Source::from(source), buffer, sizeof(buffer));
        char text[64];
        CHECK_FALSE(reader.read(text));
        CHECK_EQ(reader.error(), Error::Overflow);
    }

    // A number with a million digits is validated, but can't be read
    {
        RepeatSource source { "[", "9", 1'000'000, "]" };
        char buffer[32];
        Reader reader(json::Source::from(source), buffer, sizeof(buffer));
        CHECK(reader.finish());
    }
    for (bool asDouble : { false, true }) {
        RepeatSource source { "", "9", 1'000'000, "" };
        char buffer[32];
        Reader reader(json::Source::from(source), buffer, sizeof(buffer));
        if (asDouble) {
            double value;
            CHECK_FALSE(reader.read(value));
        } else {
            int64_t value;
            CHECK_FALSE(reader.read(value));
        }
        CHECK_EQ(reader.error(), Error::Overflow);
    }

    // A key of 4 MB fails after MAX_KEY_LENGTH bytes when it is read, and is fine when skipped
    {
        RepeatSource source { "{\"", "k", 4'000'000, "\": 1}" };
        char buffer[32];
        Reader reader(json::Source::from(source), buffer, sizeof(buffer));
        std::string_view key;
        reader.enterObject();
        CHECK_FALSE(reader.nextKey(key));
        CHECK_EQ(reader.error(), Error::KeyTooLong);
        CHECK_LT(reader.offset(), 256);
    }
    {
        RepeatSource source { "{\"", "k", 4'000'000, "\": 1}" };
        char buffer[32];
        Reader reader(json::Source::from(source), buffer, sizeof(buffer));
        CHECK(reader.finish());
    }
}

TEST_CASE("attack: numbers don't wrap around or lose their meaning") {
    auto error = [](const char* text, auto value) {
        Reader reader(text);
        reader.read(value);
        return reader.error();
    };
    CHECK_EQ(error("4294967296", uint32_t {}), Error::Overflow);
    CHECK_EQ(error("-1", uint32_t {}), Error::Overflow);
    CHECK_EQ(error("2147483648", int32_t {}), Error::Overflow);
    CHECK_EQ(error("-2147483649", int32_t {}), Error::Overflow);
    CHECK_EQ(error("18446744073709551616", uint64_t {}), Error::Overflow);
    CHECK_EQ(error("9223372036854775808", int64_t {}), Error::Overflow);
    CHECK_EQ(error("-9223372036854775809", int64_t {}), Error::Overflow);
    CHECK_EQ(error("256", uint8_t {}), Error::Overflow);
    // No silent truncation or conversion
    CHECK_EQ(error("1.9", int32_t {}), Error::UnexpectedType);
    CHECK_EQ(error("1e2", int32_t {}), Error::UnexpectedType);
    CHECK_EQ(error("1.0", int32_t {}), Error::UnexpectedType);
    CHECK_EQ(error("\"1\"", int32_t {}), Error::UnexpectedType);
    CHECK_EQ(error("true", int32_t {}), Error::UnexpectedType);
    // Doubles that don't fit are refused, ones that are too small become 0
    CHECK_EQ(error("1e999999999", double {}), Error::Overflow);
    CHECK_EQ(error("-1e400", double {}), Error::Overflow);
    double small = 1;
    Reader reader("1e-999999999");
    CHECK(reader.read(small));
    CHECK_EQ(small, 0.0);
}

TEST_CASE("attack: an escaped NUL can't truncate a key or C string") {
    // "admin\u0000.evil" must not pass as "admin" where strings are NUL-terminated
    {
        Reader reader(R"({"admin\u0000.evil": true})");
        std::string_view key;
        reader.enterObject();
        CHECK_FALSE(reader.nextKey(key));
        CHECK_EQ(reader.error(), Error::NulCharacter);
    }
    {
        Reader reader(R"("admin\u0000.evil")");
        char text[32];
        CHECK_FALSE(reader.read(text));
        CHECK_EQ(reader.error(), Error::NulCharacter);
        CHECK_EQ(text[0], '\0');
    }
    // Strings with a length keep the NUL, so nothing is hidden
    {
        Reader reader(R"("admin\u0000.evil")");
        std::string text;
        CHECK(reader.read(text));
        CHECK_EQ(text, "admin\0.evil"s);
    }
}

TEST_CASE("attack: escaped keys are compared by their decoded value") {
    // A filter on "admin" can't be bypassed by spelling the key with escapes
    Reader reader(R"({"\u0061dmin": 1, "ad\u006Din": 2, "\u0041DMIN": 3})");
    std::vector<int> admin;
    std::string_view key;
    reader.enterObject();
    while (reader.nextKey(key)) {
        if (key == "admin") reader.read(admin.emplace_back());
    }
    CHECK(reader.finish());
    CHECK_EQ(admin, std::vector<int> { 1, 2 });
}

TEST_CASE("attack: overlong encodings of quotes and backslashes don't end a string") {
    // Lenient decoders read C0 A2 as '"' and C1 9C as '\'
    checkDocument("{\"a\": \"x\xC0\xA2, \"b\": 1}", Error::InvalidUtf8);
    checkDocument("[\"x\xC1\x9C\"]", Error::InvalidUtf8);
}

TEST_CASE("attack: duplicate keys are all reported in order") {
    // Parsers disagree on whether the first or last duplicate wins. The reader reports both, so the caller decides.
    Reader reader(R"({"role": "user", "role": "admin"})");
    std::vector<std::string> roles;
    std::string_view key;
    reader.enterObject();
    while (reader.nextKey(key)) {
        if (key == "role") reader.read(roles.emplace_back());
    }
    CHECK(reader.finish());
    CHECK_EQ(roles, std::vector<std::string> { "user", "admin" });
}

TEST_CASE("attack: trailing data after a valid document is refused") {
    // A second document could be read by another parser
    checkDocument(R"({"role": "user"}{"role": "admin"})", Error::Syntax);
    checkDocument(R"({"role": "user"} garbage)", Error::Syntax);
}

TEST_CASE("attack: the reader stops reading the source after an error") {
    RepeatSource source { "[1, x", " ", 10'000'000, "]" };
    char buffer[16];
    Reader reader(json::Source::from(source), buffer, sizeof(buffer));
    CHECK_FALSE(reader.finish());
    const size_t reads = source.reads;
    CHECK_LT(reads, 4);
    CHECK_FALSE(reader.finish());
    CHECK_FALSE(reader.skip());
    CHECK_EQ(source.reads, reads);
}

TEST_CASE("attack: a source that misbehaves is an error") {
    struct TooMuch {
        int32_t read(char*, size_t size) { return static_cast<int32_t>(size + 1); }
    } tooMuch;
    char buffer[8];
    Reader reader(json::Source::from(tooMuch), buffer, sizeof(buffer));
    CHECK_FALSE(reader.finish());
    CHECK_EQ(reader.error(), Error::Source);

    // An error in the middle of a string
    struct FailsLater {
        int calls = 0;
        int32_t read(char* buffer, size_t) {
            if (calls++ == 0) {
                memcpy(buffer, "[\"abc", 5);
                return 5;
            }
            return -1;
        }
    } failsLater;
    char buffer2[8];
    Reader later(json::Source::from(failsLater), buffer2, sizeof(buffer2));
    std::vector<std::string> strings;
    CHECK_FALSE(later.readArray(strings));
    CHECK_EQ(later.error(), Error::Source);

    // The end of the input is final, even when the source would return more
    struct EndsTwice {
        int calls = 0;
        int32_t read(char* buffer, size_t) {
            calls++;
            if (calls == 1) {
                buffer[0] = '[';
                return 1;
            }
            if (calls == 2) {
                return 0;
            }
            buffer[0] = ']';
            return 1;
        }
    } endsTwice;
    char buffer3[8];
    Reader ends(json::Source::from(endsTwice), buffer3, sizeof(buffer3));
    CHECK_FALSE(ends.finish());
    CHECK_EQ(ends.error(), Error::UnexpectedEnd);
    CHECK_EQ(endsTwice.calls, 2);
}

TEST_CASE("attack: nothing can be read after finish") {
    Reader reader(R"({"a": 1})");
    CHECK(reader.finish());
    CHECK_FALSE(reader.enterObject());
    CHECK_EQ(reader.error(), Error::Usage);
}

// endregion
