// SPDX-License-Identifier: Apache-2.0
#include "test_helpers.h"

#include <json/Reader.hpp>

#include <algorithm>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using json::Error;
using json::Reader;
using json::Type;

namespace {

/** @return the error of finish() after skipping the whole document */
Error validate(std::string_view json) {
    Reader reader(json);
    reader.finish();
    return reader.error();
}

struct Owner {
    int id = 0;
};

struct Repo {
    std::string name;
    Owner owner;
};

struct App {
    std::string id;
    std::vector<std::string> tags;
};

bool parseApp(Reader& reader, App& app) {
    std::string_view key;
    reader.enterObject();
    while (reader.nextKey(key)) {
        if (key == "id") reader.read(app.id);
        else if (key == "tags") reader.readArray(app.tags);
    }
    return !reader.hasError();
}

} // namespace

TEST_CASE("nested objects and arrays") {
    const char* json = R"({ "repo": { "name": "main", "owner": { "id": 7 } },
        "apps": [ { "id": "a", "tags": ["x", "y"] }, { "id": "b", "tags": [] } ],
        "grid": [[1, 2], [3]], "unknown": {"deep": [{"x": [1, {"y": null}]}]} })";
    forEachReader(json, [](Reader& reader) {
        Repo repo;
        std::vector<App> apps;
        std::vector<std::vector<int>> grid;
        std::string_view key;
        reader.enterObject();
        while (reader.nextKey(key)) {
            if (key == "repo") {
                reader.enterObject();
                while (reader.nextKey(key)) {
                    if (key == "name") reader.read(repo.name);
                    else if (key == "owner") {
                        reader.enterObject();
                        while (reader.nextKey(key)) {
                            if (key == "id") reader.read(repo.owner.id);
                        }
                    }
                }
            } else if (key == "apps") {
                reader.enterArray();
                while (reader.nextItem()) parseApp(reader, apps.emplace_back());
            } else if (key == "grid") {
                reader.enterArray();
                while (reader.nextItem()) {
                    auto& row = grid.emplace_back();
                    reader.enterArray();
                    while (reader.nextItem()) reader.read(row.emplace_back());
                }
            }
        }
        REQUIRE(reader.finish());
        CHECK_EQ(repo.name, "main");
        CHECK_EQ(repo.owner.id, 7);
        REQUIRE_EQ(apps.size(), 2);
        CHECK_EQ(apps[0].id, "a");
        CHECK_EQ(apps[0].tags, std::vector<std::string> { "x", "y" });
        CHECK_EQ(apps[1].id, "b");
        CHECK(apps[1].tags.empty());
        CHECK_EQ(grid, std::vector<std::vector<int>> { { 1, 2 }, { 3 } });
    });
}

TEST_CASE("values of every type") {
    const char* json = R"({"s": "text", "t": true, "f": false, "n": null, "i": -42, "u": 42, "d": -1.5e2, "big": 9223372036854775807, "small": -9223372036854775808})";
    forEachReader(json, [](Reader& reader) {
        std::string s;
        bool t = false;
        bool f = true;
        bool null = false;
        int32_t i = 0;
        uint8_t u = 0;
        double d = 0;
        int64_t big = 0;
        int64_t small = 0;
        std::string_view key;
        reader.enterObject();
        while (reader.nextKey(key)) {
            if (key == "s") { CHECK_EQ(reader.peek(), Type::String); reader.read(s); }
            else if (key == "t") { CHECK_EQ(reader.peek(), Type::Bool); reader.read(t); }
            else if (key == "f") reader.read(f);
            else if (key == "n") { CHECK_EQ(reader.peek(), Type::Null); null = reader.readNull(); }
            else if (key == "i") { CHECK_EQ(reader.peek(), Type::Number); reader.read(i); }
            else if (key == "u") reader.read(u);
            else if (key == "d") reader.read(d);
            else if (key == "big") reader.read(big);
            else if (key == "small") reader.read(small);
        }
        REQUIRE(reader.finish());
        CHECK_EQ(s, "text");
        CHECK(t);
        CHECK_FALSE(f);
        CHECK(null);
        CHECK_EQ(i, -42);
        CHECK_EQ(u, 42);
        CHECK_EQ(d, doctest::Approx(-150.0));
        CHECK_EQ(big, INT64_MAX);
        CHECK_EQ(small, INT64_MIN);
    });
}

TEST_CASE("peek types and readNull without null") {
    Reader reader(R"([{}, [], "", 0, true, null])");
    reader.enterArray();
    std::vector<Type> types;
    while (reader.nextItem()) {
        types.push_back(reader.peek());
        CHECK_EQ(reader.readNull(), types.back() == Type::Null);
    }
    CHECK(reader.finish());
    CHECK_EQ(types, std::vector<Type> { Type::Object, Type::Array, Type::String, Type::Number, Type::Bool, Type::Null });
}

TEST_CASE("string escapes are decoded to UTF-8") {
    const char* json = R"(["a\"b\\c\/d\b\f\n\r\t", "\u00e9\u20ac", "\ud83d\ude00", "raw é😀"])";
    forEachReader(json, [](Reader& reader) {
        std::vector<std::string> strings;
        REQUIRE(reader.readArray(strings));
        REQUIRE(reader.finish());
        REQUIRE_EQ(strings.size(), 4);
        CHECK_EQ(strings[0], "a\"b\\c/d\b\f\n\r\t");
        CHECK_EQ(strings[1], "\xC3\xA9\xE2\x82\xAC");
        CHECK_EQ(strings[2], "\xF0\x9F\x98\x80");
        CHECK_EQ(strings[3], "raw \xC3\xA9\xF0\x9F\x98\x80");
    });
}

TEST_CASE("invalid escapes are rejected") {
    CHECK_EQ(validate(R"("\x")"), Error::Syntax);
    CHECK_EQ(validate(R"("\u12")"), Error::Syntax);
    CHECK_EQ(validate(R"("\ud83d")"), Error::Syntax);
    CHECK_EQ(validate(R"("\ud83dx")"), Error::Syntax);
    CHECK_EQ(validate(R"("\ud83d\u0041")"), Error::Syntax);
    CHECK_EQ(validate(R"("\ude00")"), Error::Syntax);
    CHECK_EQ(validate("\"tab\there\""), Error::Syntax);
}

TEST_CASE("strings into fixed buffers") {
    forEachReader(R"(["short", "too long"])", [](Reader& reader) {
        char buffer[6];
        reader.enterArray();
        REQUIRE(reader.nextItem());
        CHECK(reader.read(buffer));
        CHECK_EQ(std::string(buffer), "short");
        REQUIRE(reader.nextItem());
        CHECK_FALSE(reader.read(buffer, sizeof(buffer)));
        CHECK_EQ(reader.error(), Error::Overflow);
        CHECK_EQ(strlen(buffer), 0);
    });
}

TEST_CASE("strings in chunks") {
    forEachReader(R"("one two \"three\"")", [](Reader& reader) {
        std::string text;
        size_t chunks = 0;
        struct Context {
            std::string& text;
            size_t& chunks;
        } context { text, chunks };
        CHECK(reader.readString([](void* c, const char* data, size_t size) {
            auto* target = static_cast<Context*>(c);
            target->text.append(data, size);
            target->chunks++;
        }, &context));
        CHECK(reader.finish());
        CHECK_EQ(text, "one two \"three\"");
        CHECK(chunks >= 1);
    });
}

TEST_CASE("integers must fit their type") {
    auto readInt8 = [](const char* json) {
        Reader reader(json);
        int8_t value = 0;
        reader.read(value);
        return reader.error();
    };
    CHECK_EQ(readInt8("127"), Error::None);
    CHECK_EQ(readInt8("-128"), Error::None);
    CHECK_EQ(readInt8("128"), Error::Overflow);
    CHECK_EQ(readInt8("-129"), Error::Overflow);
    CHECK_EQ(readInt8("1.0"), Error::UnexpectedType);
    CHECK_EQ(readInt8("1e2"), Error::UnexpectedType);
    CHECK_EQ(readInt8("\"1\""), Error::UnexpectedType);

    auto readUint64 = [](const char* json, uint64_t& value) {
        Reader reader(json);
        reader.read(value);
        return reader.error();
    };
    uint64_t value = 0;
    CHECK_EQ(readUint64("18446744073709551615", value), Error::None);
    CHECK_EQ(value, UINT64_MAX);
    CHECK_EQ(readUint64("18446744073709551616", value), Error::Overflow);
    CHECK_EQ(readUint64("-1", value), Error::Overflow);
    CHECK_EQ(readUint64("-0", value), Error::None);
    CHECK_EQ(readUint64("123456789012345678901234567890123", value), Error::Overflow);
}

TEST_CASE("number syntax") {
    CHECK_EQ(validate("0"), Error::None);
    CHECK_EQ(validate("-0.5e-3"), Error::None);
    CHECK_EQ(validate("1E+2"), Error::None);
    CHECK_EQ(validate("123456789012345678901234567890123456789.5"), Error::None);
    CHECK_EQ(validate("01"), Error::Syntax);
    CHECK_EQ(validate("-"), Error::UnexpectedEnd);
    CHECK_EQ(validate("1."), Error::UnexpectedEnd);
    CHECK_EQ(validate("1.e3"), Error::Syntax);
    CHECK_EQ(validate("1e"), Error::UnexpectedEnd);
    CHECK_EQ(validate("+1"), Error::Syntax);
    CHECK_EQ(validate(".5"), Error::Syntax);
}

TEST_CASE("structure syntax") {
    CHECK_EQ(validate(R"({"a": [1, {"b": null}], "c": "d"})"), Error::None);
    CHECK_EQ(validate("  \n\t[ ]  "), Error::None);
    CHECK_EQ(validate("\xEF\xBB\xBF{}"), Error::None);
    CHECK_EQ(validate(""), Error::UnexpectedEnd);
    CHECK_EQ(validate("   "), Error::UnexpectedEnd);
    CHECK_EQ(validate("[1, 2,]"), Error::Syntax);
    CHECK_EQ(validate("[,1]"), Error::Syntax);
    CHECK_EQ(validate("[1 2]"), Error::Syntax);
    CHECK_EQ(validate(R"({"a" 1})"), Error::Syntax);
    CHECK_EQ(validate(R"({"a": 1,})"), Error::Syntax);
    CHECK_EQ(validate(R"({a: 1})"), Error::Syntax);
    CHECK_EQ(validate("[1}"), Error::Syntax);
    CHECK_EQ(validate(R"({"a": 1])"), Error::Syntax);
    CHECK_EQ(validate("[1, 2"), Error::UnexpectedEnd);
    CHECK_EQ(validate(R"({"a": )"), Error::UnexpectedEnd);
    CHECK_EQ(validate(R"("open)"), Error::UnexpectedEnd);
    CHECK_EQ(validate("tru"), Error::UnexpectedEnd);
    CHECK_EQ(validate("nul1"), Error::Syntax);
    CHECK_EQ(validate("{} {}"), Error::Syntax);
    CHECK_EQ(validate("truex"), Error::Syntax);
}

TEST_CASE("unconsumed values are skipped") {
    forEachReader(R"({"a": {"x": [1, 2, {"y": "}"}]}, "b": 2, "c": [[[]]], "d": 4})", [](Reader& reader) {
        int b = 0;
        int d = 0;
        std::string_view key;
        reader.enterObject();
        while (reader.nextKey(key)) {
            if (key == "b") reader.read(b);
            else if (key == "d") reader.read(d);
        }
        REQUIRE(reader.finish());
        CHECK_EQ(b, 2);
        CHECK_EQ(d, 4);
    });
}

TEST_CASE("skip consumes one value") {
    Reader reader(R"([{"a": [1, 2]}, "x", 3])");
    reader.enterArray();
    REQUIRE(reader.nextItem());
    CHECK(reader.skip());
    REQUIRE(reader.nextItem());
    CHECK(reader.skip());
    REQUIRE(reader.nextItem());
    int value = 0;
    CHECK(reader.read(value));
    CHECK_EQ(value, 3);
    CHECK_FALSE(reader.nextItem());
    CHECK(reader.finish());
}

TEST_CASE("leave skips the rest of a container") {
    forEachReader(R"({"list": [1, 2, 3, [4], {"5": 5}], "after": true})", [](Reader& reader) {
        int first = 0;
        bool after = false;
        std::string_view key;
        reader.enterObject();
        while (reader.nextKey(key)) {
            if (key == "list") {
                reader.enterArray();
                REQUIRE(reader.nextItem());
                reader.read(first);
                CHECK(reader.leave());
            } else if (key == "after") {
                reader.read(after);
            }
        }
        REQUIRE(reader.finish());
        CHECK_EQ(first, 1);
        CHECK(after);
    });
}

TEST_CASE("leave with a pending value") {
    Reader reader(R"({"a": {"b": [1]}, "c": 2})");
    std::string_view key;
    reader.enterObject();
    REQUIRE(reader.nextKey(key));
    CHECK(reader.leave());
    CHECK(reader.finish());
}

TEST_CASE("finish checks what wasn't read") {
    Reader valid(R"({"a": [1, 2], "b": {}})");
    valid.enterObject();
    std::string_view key;
    REQUIRE(valid.nextKey(key));
    CHECK(valid.finish());

    Reader invalid(R"({"a": [1, 2], "b": {]})");
    invalid.enterObject();
    REQUIRE(invalid.nextKey(key));
    CHECK_FALSE(invalid.finish());
    CHECK_EQ(invalid.error(), Error::Syntax);
}

TEST_CASE("errors are sticky") {
    Reader reader(R"({"a": "text", "b": 1})");
    std::string_view key;
    reader.enterObject();
    REQUIRE(reader.nextKey(key));
    int value = 0;
    CHECK_FALSE(reader.read(value));
    CHECK_EQ(reader.error(), Error::UnexpectedType);
    CHECK_FALSE(reader.nextKey(key));
    CHECK_FALSE(reader.skip());
    CHECK_EQ(reader.peek(), Type::None);
    CHECK_FALSE(reader.finish());
    CHECK_EQ(reader.error(), Error::UnexpectedType);
}

TEST_CASE("type mismatches") {
    auto error = [](const char* json, auto&& action) {
        Reader reader(json);
        action(reader);
        return reader.error();
    };
    CHECK_EQ(error("[]", [](Reader& r) { r.enterObject(); }), Error::UnexpectedType);
    CHECK_EQ(error("{}", [](Reader& r) { r.enterArray(); }), Error::UnexpectedType);
    CHECK_EQ(error("1", [](Reader& r) { bool b; r.read(b); }), Error::UnexpectedType);
    CHECK_EQ(error("null", [](Reader& r) { std::string s; r.read(s); }), Error::UnexpectedType);
    CHECK_EQ(error("x", [](Reader& r) { std::string s; r.read(s); }), Error::Syntax);
}

TEST_CASE("wrong use of the reader") {
    auto error = [](const char* json, auto&& action) {
        Reader reader(json);
        action(reader);
        return reader.error();
    };
    CHECK_EQ(error("[1]", [](Reader& r) { std::string_view k; r.enterArray(); r.nextKey(k); }), Error::Usage);
    CHECK_EQ(error(R"({"a": 1})", [](Reader& r) { r.enterObject(); r.nextItem(); }), Error::Usage);
    CHECK_EQ(error("[1]", [](Reader& r) { int v; r.enterArray(); r.read(v); }), Error::Usage);
    CHECK_EQ(error("1", [](Reader& r) { r.leave(); }), Error::Usage);
    CHECK_EQ(error("1", [](Reader& r) { int v; r.read(v); r.read(v); }), Error::Usage);
    CHECK_EQ(error("1", [](Reader& r) { std::string_view k; r.nextKey(k); }), Error::Usage);

    char buffer[1];
    Reader invalid(json::Source {}, buffer, sizeof(buffer));
    CHECK_EQ(invalid.error(), Error::Usage);
    CHECK_FALSE(invalid.finish());
}

TEST_CASE("depth limit") {
    std::string deep(Reader::MAX_DEPTH, '[');
    deep.append(Reader::MAX_DEPTH, ']');
    CHECK_EQ(validate(deep), Error::None);
    std::string tooDeep(Reader::MAX_DEPTH + 1, '[');
    tooDeep.append(Reader::MAX_DEPTH + 1, ']');
    CHECK_EQ(validate(tooDeep), Error::TooDeep);
}

TEST_CASE("long keys") {
    const std::string longKey(Reader::MAX_KEY_LENGTH, 'k');
    const std::string tooLongKey(Reader::MAX_KEY_LENGTH + 1, 'k');

    const std::string fitsJson = "{\"" + longKey + "\": 1}";
    const std::string tooLongJson = "{\"" + tooLongKey + "\": 1}";
    Reader fits(fitsJson);
    std::string_view key;
    fits.enterObject();
    REQUIRE(fits.nextKey(key));
    CHECK_EQ(key, longKey);
    CHECK(fits.finish());

    Reader tooLong(tooLongJson);
    tooLong.enterObject();
    CHECK_FALSE(tooLong.nextKey(key));
    CHECK_EQ(tooLong.error(), Error::KeyTooLong);

    // Skipped keys may be of any length
    CHECK_EQ(validate(tooLongJson), Error::None);
}

TEST_CASE("source errors") {
    struct FailingSource {
        static int32_t read(void* context, char* buffer, size_t size) {
            auto* calls = static_cast<int*>(context);
            if ((*calls)++ > 0) {
                return -1;
            }
            const char json[] = "[1, ";
            const size_t count = std::min(size, sizeof(json) - 1);
            memcpy(buffer, json, count);
            return static_cast<int32_t>(count);
        }
    };
    int calls = 0;
    char buffer[16];
    Reader reader(json::Source { &FailingSource::read, &calls }, buffer, sizeof(buffer));
    CHECK_FALSE(reader.finish());
    CHECK_EQ(reader.error(), Error::Source);
}

TEST_CASE("offset of an error") {
    Reader reader("[1, 2, x]");
    CHECK_FALSE(reader.finish());
    CHECK_EQ(reader.error(), Error::Syntax);
    CHECK_EQ(reader.offset(), 7);
    CHECK(strlen(reader.errorMessage()) > 0);

    ChunkedSource source { "[1, 2, x]", 1 };
    char buffer[1];
    Reader chunked(json::Source::from(source), buffer, sizeof(buffer));
    CHECK_FALSE(chunked.finish());
    CHECK_EQ(chunked.offset(), 7);
}

TEST_CASE("files") {
    FILE* file = tmpfile();
    REQUIRE(file != nullptr);
    fputs(R"({"name": "from a file", "values": [1, 2, 3]})", file);
    rewind(file);
    char buffer[8];
    Reader reader(json::Source::file(file), buffer, sizeof(buffer));
    std::string name;
    std::vector<int> values;
    std::string_view key;
    reader.enterObject();
    while (reader.nextKey(key)) {
        if (key == "name") reader.read(name);
        else if (key == "values") reader.readArray(values);
    }
    CHECK(reader.finish());
    CHECK_EQ(name, "from a file");
    CHECK_EQ(values, std::vector<int> { 1, 2, 3 });
    fclose(file);
}

TEST_CASE("doubles are rounded like strtod") {
    std::vector<std::string> numbers = {
        "0", "-0", "-0.0", "0.1", "0.3", "52.520008", "9007199254740991", "9007199254740992", "9007199254740993",
        "90071992547409.93", "0.0000000000000000000001", "0.00000000000000000000001", "1e5", "1.5E-7", "-12.5e+3",
        "2.2250738585072014e-308", "4.9e-324", "1.7976931348623157e308", "0.0e999999999999999999", "1.5e-99999999999999999999",
        "0.00000000000000000000000000012", "-0.0000000000000000000000000012", "123456789012345678901234567890"
    };
    uint64_t state = 1;
    for (int i = 0; i < 20000; i++) {
        state = state * 6364136223846793005u + 1442695040888963407u;
        std::string number = std::to_string((state >> 8) >> (state % 50));
        const size_t decimals = (state >> 58) % 24;
        if (decimals > 0) {
            if (number.size() <= decimals) number.insert(0, decimals + 1 - number.size(), '0');
            number.insert(number.size() - decimals, ".");
        }
        if (number.size() < 31) numbers.push_back((i % 2 == 0 ? "-" : "") + number);
    }
    size_t different = 0;
    for (const std::string& number : numbers) {
        const double expected = strtod(number.c_str(), nullptr);
        double value = 1;
        Reader reader(number);
        // Compares the bits, which also tells -0 from 0
        if (!reader.read(value) || !reader.finish() || memcmp(&value, &expected, sizeof(value)) != 0) {
            INFO(number);
            CHECK(false);
            different++;
        }
    }
    CHECK_EQ(different, 0);
}

TEST_CASE("doubles don't depend on the locale") {
    const char* locale = nullptr;
    for (const char* name : { "de_DE.UTF-8", "fr_FR.UTF-8", "nl_BE.UTF-8", "de_DE", "German_Germany.1252" }) {
        locale = setlocale(LC_NUMERIC, name);
        if (locale != nullptr) break;
    }
    if (locale == nullptr) {
        MESSAGE("Skipped: there is no locale with a decimal comma");
        return;
    }
    double values[4] = {};
    Reader reader("[1.5, 1.5e3, -2.5E-1, 0.12345678901234567890]");
    reader.enterArray();
    for (double& value : values) {
        reader.nextItem();
        reader.read(value);
    }
    const bool success = reader.finish();
    setlocale(LC_NUMERIC, "C");
    CHECK(success);
    CHECK_EQ(values[0], 1.5);
    CHECK_EQ(values[1], 1500.0);
    CHECK_EQ(values[2], -0.25);
    CHECK_EQ(values[3], 0.12345678901234567890);
}
