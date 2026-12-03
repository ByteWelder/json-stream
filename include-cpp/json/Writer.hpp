// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <json/Error.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <type_traits>

namespace json {

/**
 * Where a Writer sends its output: a function that writes the next chunk, and its context.
 *
 * ```cpp
 * json::Sink::file(file);                 // a FILE*
 * json::Sink::from(httpStream);           // any object with: bool write(const char* data, size_t size)
 * json::Sink { &writeFunction, context };  // a function
 * ```
 */
struct Sink {
    /**
     * Writes the next chunk of the output
     * @return true when all @a size bytes were written
     */
    using WriteFunction = bool (*)(void* context, const char* data, size_t size);

    WriteFunction write = nullptr;
    void* context = nullptr;

    /** Writes to a FILE*, which must stay open while the writer is used */
    static Sink file(FILE* file);

    /** Writes to an object with a member function bool write(const char* data, size_t size), which must outlive the writer */
    template <typename T>
    static Sink from(T& object) {
        return {
            [](void* context, const char* data, size_t size) -> bool {
                return static_cast<T*>(context)->write(data, size);
            },
            &object
        };
    }
};

/**
 * A streaming JSON writer. It doesn't allocate memory: the output is collected in a buffer of the caller, which is
 * passed to a sink when it is full, or it is written into a buffer in memory.
 *
 * Write one root value. Inside an object, every value follows a key(). The output is compact JSON, without whitespace.
 *
 * Errors are sticky: after the first error every function returns false and nothing is written anymore.
 * Check the result once with finish().
 *
 * ```cpp
 * writer.beginObject();
 * writer.member("name", name);
 * writer.key("tags");
 * writer.beginArray();
 * for (const auto& tag : tags) writer.write(tag);
 * writer.endArray();
 * writer.endObject();
 * if (!writer.finish()) printf("%s\n", writer.errorMessage());
 * ```
 */
class Writer {

public:

    static constexpr size_t MAX_DEPTH = 64;

    /**
     * Writes to a sink in chunks
     * @param[in] sink receives the output, e.g. Sink::file() or Sink::from()
     * @param[in] buffer collects the output, it must stay valid while the writer is used
     * @param[in] bufferSize the size of @a buffer, any size works and larger sizes write less often
     */
    Writer(Sink sink, char* buffer, size_t bufferSize);

    /**
     * Writes into a buffer in memory, which is NUL-terminated by finish().
     * Error::Overflow when the output and its terminator don't fit. On any error the buffer holds an empty string.
     */
    Writer(char* out, size_t size);

    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;

    bool beginObject();
    bool endObject();
    bool beginArray();
    bool endArray();

    /** Writes the key of the next member of the innermost object. The value follows with write(), begin...() or writeNull(). */
    bool key(std::string_view key);

    /**
     * Writes a value.
     * - bool
     * - integers
     * - float, double: Error::InvalidNumber for NaN and infinity
     * - strings: std::string_view and anything that converts to it, e.g. const char* and std::string.
     *   Error::InvalidUtf8 when it isn't well-formed UTF-8.
     */
    template <typename T>
    bool write(const T& value);

    bool writeNull();

    /** Writes a key and its value */
    template <typename T>
    bool member(std::string_view name, const T& value) {
        return key(name) && write(value);
    }

    /**
     * Checks that one complete root value was written, then writes what is left in the buffer to the sink,
     * or NUL-terminates the output in memory
     * @return true when the output is complete and every write succeeded
     */
    bool finish();

    Error error() const { return error_; }
    bool hasError() const { return error_ != Error::None; }
    const char* errorMessage() const { return json::errorMessage(error_); }

    /** @return the number of bytes of output, without the NUL terminator of a buffer in memory */
    size_t size() const { return flushed_ + position_; }

private:

    Sink sink_;
    char* buffer_ = nullptr;
    size_t bufferSize_ = 0;
    size_t position_ = 0;
    /** Bytes that were passed to the sink */
    size_t flushed_ = 0;

    /** Bit i is set when open container i is an object */
    uint64_t objectBits_ = 0;
    uint8_t depth_ = 0;
    /** The innermost open container has no members or items yet */
    bool first_ = false;
    /** A key was written, its value is next */
    bool afterKey_ = false;
    bool rootWritten_ = false;
    bool finished_ = false;
    Error error_ = Error::None;

    bool fail(Error error);
    bool flush();
    bool put(const char* data, size_t size);
    bool put(char c) { return put(&c, 1); }
    bool beginValue();
    bool begin(char open, bool object);
    bool end(char close, bool object);
    bool innermostIsObject() const;
    bool writeString(std::string_view text);
    /** Writes a quoted string with escapes */
    bool writeEscaped(std::string_view text);
    bool writeBool(bool value);
    bool writeSigned(int64_t value);
    bool writeUnsigned(uint64_t value);
    bool writeDouble(double value);
};

template <typename T>
bool Writer::write(const T& value) {
    if constexpr (std::is_same_v<T, bool>) {
        return writeBool(value);
    } else if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) {
        return writeSigned(value);
    } else if constexpr (std::is_integral_v<T>) {
        return writeUnsigned(value);
    } else if constexpr (std::is_floating_point_v<T>) {
        return writeDouble(static_cast<double>(value));
    } else {
        return writeString(std::string_view(value));
    }
}

}
