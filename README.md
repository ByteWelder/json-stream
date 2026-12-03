# json-stream

A streaming pull parser for JSON, written in C++ with a C++ and C API.

- **No memory allocation.** The input is read in chunks into a buffer that you provide. Any buffer size works.
- **Streaming.** Reads from memory, a file, an HTTP response or any other source of your own (see "Sources").
- **Short extraction code.** Loop over keys and items, read the values you need. Unknown values are skipped for you.
- **Strict.** Everything is validated against RFC 8259, including skipped values. Escapes and surrogate pairs are decoded to UTF-8.
- **Portable.** C++17, no exceptions, no RTTI, no dependencies. Builds with CMake and as an ESP-IDF component.

## Usage

```cpp
#include <json/Reader.hpp>

char buffer[256];
json::Reader reader(json::Source::file(file), buffer, sizeof(buffer));

std::string_view key;
reader.enterObject();
while (reader.nextKey(key)) {
    if (key == "name") reader.read(name);                  // std::string, char[N], or any string with append()
    else if (key == "version") reader.read(version);       // any integer type, range checked
    else if (key == "tags") reader.readArray(tags);        // e.g. std::vector<std::string>
    else if (key == "owner") {
        reader.enterObject();
        while (reader.nextKey(key)) {
            if (key == "id") reader.read(owner_id);
        }
    }
    // Other keys are skipped
}
if (!reader.finish()) {
    printf("%s at %zu\n", reader.errorMessage(), reader.offset());
}
```

The same in C:

```c
#include <json/reader.h>

JsonReader reader;
char buffer[256];
json_reader_init(&reader, json_source_file(file), buffer, sizeof(buffer));

const char* key;
size_t key_length;
json_reader_enter_object(&reader);
while (json_reader_next_key(&reader, &key, &key_length)) {
    if (json_key_equals(key, key_length, "name")) json_reader_read_string(&reader, name, sizeof(name));
    else if (json_key_equals(key, key_length, "version")) json_reader_read_int32(&reader, &version);
}
if (!json_reader_finish(&reader)) {
    printf("%s at %zu\n", json_reader_get_error_message(&reader), json_reader_get_offset(&reader));
}
```

### Sources

A source is a read function and its context. The function fills the buffer and returns the number of bytes, 0 at the end of the input, or a negative value on error.

| Input | C++ | C |
|---|---|---|
| Memory (no copy, no buffer) | `json::Reader reader(text)` | `json_reader_init_memory(&reader, text, length)` |
| `FILE*` | `json::Source::file(file)` | `json_source_file(file)` |
| An object with `int32_t read(char*, size_t)` | `json::Source::from(object)` | |
| A function | `json::Source { &read, context }` | `(JsonSource) { read, context }` |

For example, an HTTP response with ESP-IDF's `esp_http_client`, after `esp_http_client_open()` and `esp_http_client_fetch_headers()`:

```cpp
struct HttpSource {
    esp_http_client_handle_t client;

    int32_t read(char* buffer, size_t size) {
        return esp_http_client_read(client, buffer, static_cast<int>(size));
    }
};

HttpSource http { client };
char buffer[512];
json::Reader reader(json::Source::from(http), buffer, sizeof(buffer));
```

In C:

```c
static int32_t read_http(void* context, char* buffer, size_t size) {
    return esp_http_client_read((esp_http_client_handle_t)context, buffer, (int)size);
}

JsonSource source = { read_http, client };
json_reader_init(&reader, source, buffer, sizeof(buffer));
```

The JSON is parsed while it downloads: only the buffer is in memory, never the whole response.

### Strings and limits

| Read | Too long |
|---|---|
| `read(std::string&)` | No limit: only for trusted input |
| `read(out, maxLength)` | `Overflow`, `out` is empty. It never grows beyond `maxLength`. |
| `read(char (&)[N])`, `read(char*, size)` | `Overflow`, buffer is empty |
| `readTruncated(out, maxLength, &truncated)`, `readTruncated(char (&)[N], &truncated)` | Keeps the first bytes, never cut inside a UTF-8 character. The rest is skipped and still validated. |
| `readArray(out)` | No limit: only for trusted input |
| `readArray(out, maxItems, maxLength)` | `Overflow` past either limit, `out` is empty |
| `readString(onChunk, context)` | Your callback decides |

For input from the network, use the bounded reads: memory use then never depends on the input. `readTruncated()` suits text that is shown, such as a description. In C: `json_reader_read_string()` and `json_reader_read_string_truncated()`.

### Rules

1. `nextKey()` and `nextItem()` move to the next member or item of the innermost open object or array. A value is then pending.
2. Consume a pending value once: `read()`, `enterObject()` or `enterArray()` with a loop of its own, or `skip()`. A value that you don't consume is skipped by the next `nextKey()` or `nextItem()`.
3. At the end of an object or array, `nextKey()` or `nextItem()` returns false and closes it, so the loop of the parent continues. To stop early, call `leave()`.
4. Errors are sticky. After the first error every call returns false, so all loops end. Check once with `finish()`, which also validates the rest of the input.
5. A key is valid until the next `nextKey()`, including the calls of nested loops.

### Limits

- Nesting depth: 64 (`Reader::MAX_DEPTH`).
- Key length: 63 bytes (`Reader::MAX_KEY_LENGTH`). Longer keys are an error when read, and fine when skipped.
- Numbers longer than 31 characters can be skipped but not read.
- `double` values are converted with `strtod()`, which uses the decimal point of the C locale.
- `sizeof(json::Reader)` is about 200 bytes. The C API's `JsonReader` reserves 256 bytes.

### Hostile input

The reader is meant for input from the network. Tested in `tests/source/robustness_test.cpp`:

- **Deep nesting** stops at `MAX_DEPTH` with constant stack use: skipping is iterative, not recursive.
- **Huge input** (long strings, numbers, keys, arrays) streams through any buffer size. Memory use doesn't depend on the input, as long as strings and arrays are read with a limit (see "Strings and limits").
- **Strict UTF-8**: overlong encodings (e.g. `C0 AF` for `/`), encoded surrogates, code points beyond U+10FFFF and truncated sequences are `InvalidUtf8`.
- **Escaped NUL** (`\u0000`) is refused in keys and in strings read into `char` buffers (`NulCharacter`), so `"admin\u0000.evil"` can't pass as `"admin"`. Strings with a length (`std::string`, chunks) keep it.
- **Numbers** never wrap around or get truncated: out of range is `Overflow`, a fraction for an integer is `UnexpectedType`, a `double` beyond its range is `Overflow`.
- **Escaped keys** are compared after decoding, so `"\u0061dmin"` is `admin`.
- **Duplicate keys** are all reported in order: decide yourself which one wins.
- **Trailing data** after the document is an error in `finish()`.
- After an error, the source isn't read anymore.

The library needs nothing from the C++ standard library at link time: no streams, locale, regex, formatting, `operator new`, exceptions or RTTI. The `json-stream-symbols` test checks its external symbols against an allowlist of C functions (`fread`, `ferror`, `memcpy`, `memcmp`, `strlen`, `strtod` and a few more, see `tests/check_symbols.cmake`).

No exceptions or RTTI are used: the library builds with `-fno-exceptions -fno-rtti` (also as an ESP-IDF component), and the headers are tested with both off. Callbacks (sources, string chunks) must not throw.

## Building

PC, with tests:

```bash
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

As a dependency: `add_subdirectory(json-stream)` and link `json-stream::json-stream`. Tests are off when the project isn't top level (`JSON_STREAM_BUILD_TESTS`).

ESP-IDF: add the folder to `EXTRA_COMPONENT_DIRS` or `components/`, then `REQUIRES json-stream`. See `examples/esp-idf`:

```bash
cd examples/esp-idf
idf.py set-target esp32s3
idf.py build
```

## Layout

- `include/json/reader.h`: C API
- `include-cpp/json/Reader.hpp`: C++ API
- `source/`: implementation
- `tests/`: tests (doctest is included in `tests/doctest`, MIT license)
- `examples/esp-idf`: ESP-IDF project that uses the C++ and C API

## License

[Apache License 2.0](LICENSE). The bundled `tests/doctest/doctest.h` is MIT licensed.
