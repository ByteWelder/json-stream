// SPDX-License-Identifier: Apache-2.0
#include <json/Writer.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace json {

namespace {

bool writeFile(void* context, const char* data, size_t size) {
    return fwrite(data, 1, size, static_cast<FILE*>(context)) == size;
}

bool isContinuation(unsigned char c) {
    return (c & 0xC0) == 0x80;
}

/** @return true when @a text is well-formed UTF-8: no overlong encodings, surrogates or code points beyond U+10FFFF */
bool isValidUtf8(std::string_view text) {
    const auto* data = reinterpret_cast<const unsigned char*>(text.data());
    const size_t size = text.size();
    size_t i = 0;
    while (i < size) {
        const unsigned char c = data[i];
        if (c < 0x80) {
            i++;
            continue;
        }
        size_t length;
        unsigned char min = 0x80;
        unsigned char max = 0xBF;
        if (c >= 0xC2 && c <= 0xDF) {
            length = 2;
        } else if (c >= 0xE0 && c <= 0xEF) {
            length = 3;
            if (c == 0xE0) min = 0xA0;
            if (c == 0xED) max = 0x9F;
        } else if (c >= 0xF0 && c <= 0xF4) {
            length = 4;
            if (c == 0xF0) min = 0x90;
            if (c == 0xF4) max = 0x8F;
        } else {
            return false;
        }
        if (size - i < length || data[i + 1] < min || data[i + 1] > max) {
            return false;
        }
        for (size_t j = 2; j < length; j++) {
            if (!isContinuation(data[i + j])) {
                return false;
            }
        }
        i += length;
    }
    return true;
}

} // namespace

Sink Sink::file(FILE* file) {
    return { &writeFile, file };
}

Writer::Writer(Sink sink, char* buffer, size_t bufferSize) :
    sink_(sink),
    buffer_(buffer),
    bufferSize_(buffer == nullptr ? 0 : bufferSize) {
    if (sink.write == nullptr) {
        fail(Error::Usage);
    }
}

Writer::Writer(char* out, size_t size) :
    buffer_(out),
    bufferSize_(out == nullptr ? 0 : size) {
    if (bufferSize_ == 0) {
        fail(Error::Usage);
    } else {
        out[0] = '\0';
    }
}

bool Writer::fail(Error error) {
    if (error_ == Error::None) {
        error_ = error;
        // Output in memory is never left incomplete
        if (sink_.write == nullptr && bufferSize_ > 0) {
            buffer_[0] = '\0';
            position_ = 0;
        }
    }
    return false;
}

bool Writer::flush() {
    if (position_ == 0) {
        return true;
    }
    if (!sink_.write(sink_.context, buffer_, position_)) {
        return fail(Error::Source);
    }
    flushed_ += position_;
    position_ = 0;
    return true;
}

bool Writer::put(const char* data, size_t size) {
    if (error_ != Error::None) {
        return false;
    }
    if (sink_.write == nullptr) {
        // One byte stays reserved for the NUL terminator
        if (size > bufferSize_ - 1 - position_) {
            return fail(Error::Overflow);
        }
        memcpy(buffer_ + position_, data, size);
        position_ += size;
        return true;
    }
    if (bufferSize_ == 0) {
        if (!sink_.write(sink_.context, data, size)) {
            return fail(Error::Source);
        }
        flushed_ += size;
        return true;
    }
    while (size > 0) {
        if (position_ == bufferSize_ && !flush()) {
            return false;
        }
        const size_t room = bufferSize_ - position_;
        const size_t count = size < room ? size : room;
        memcpy(buffer_ + position_, data, count);
        position_ += count;
        data += count;
        size -= count;
    }
    return true;
}

bool Writer::innermostIsObject() const {
    return depth_ > 0 && ((objectBits_ >> (depth_ - 1)) & 1) != 0;
}

bool Writer::beginValue() {
    if (error_ != Error::None) {
        return false;
    }
    if (finished_) {
        return fail(Error::Usage);
    }
    if (depth_ == 0) {
        if (rootWritten_) {
            return fail(Error::Usage);
        }
        rootWritten_ = true;
        return true;
    }
    if (innermostIsObject()) {
        if (!afterKey_) {
            return fail(Error::Usage);
        }
        afterKey_ = false;
        return true;
    }
    const bool first = first_;
    first_ = false;
    return first || put(',');
}

bool Writer::begin(char open, bool object) {
    if (!beginValue()) {
        return false;
    }
    if (depth_ == MAX_DEPTH) {
        return fail(Error::TooDeep);
    }
    if (object) {
        objectBits_ |= uint64_t { 1 } << depth_;
    } else {
        objectBits_ &= ~(uint64_t { 1 } << depth_);
    }
    depth_++;
    first_ = true;
    return put(open);
}

bool Writer::end(char close, bool object) {
    if (error_ != Error::None) {
        return false;
    }
    if (depth_ == 0 || innermostIsObject() != object || afterKey_) {
        return fail(Error::Usage);
    }
    depth_--;
    first_ = false;
    return put(close);
}

bool Writer::beginObject() {
    return begin('{', true);
}

bool Writer::endObject() {
    return end('}', true);
}

bool Writer::beginArray() {
    return begin('[', false);
}

bool Writer::endArray() {
    return end(']', false);
}

bool Writer::key(std::string_view key) {
    if (error_ != Error::None) {
        return false;
    }
    if (!innermostIsObject() || afterKey_) {
        return fail(Error::Usage);
    }
    const bool first = first_;
    first_ = false;
    afterKey_ = true;
    return (first || put(',')) && writeEscaped(key) && put(':');
}

bool Writer::writeString(std::string_view text) {
    return beginValue() && writeEscaped(text);
}

bool Writer::writeEscaped(std::string_view text) {
    if (!isValidUtf8(text)) {
        return fail(Error::InvalidUtf8);
    }
    if (!put('"')) {
        return false;
    }
    size_t runStart = 0;
    for (size_t i = 0; i < text.size(); i++) {
        const auto c = static_cast<unsigned char>(text.data()[i]);
        if (c >= 0x20 && c != '"' && c != '\\') {
            continue;
        }
        if (!put(text.data() + runStart, i - runStart)) {
            return false;
        }
        runStart = i + 1;
        char escape[7] = { '\\', 0 };
        size_t length = 2;
        switch (c) {
            case '"': escape[1] = '"'; break;
            case '\\': escape[1] = '\\'; break;
            case '\b': escape[1] = 'b'; break;
            case '\f': escape[1] = 'f'; break;
            case '\n': escape[1] = 'n'; break;
            case '\r': escape[1] = 'r'; break;
            case '\t': escape[1] = 't'; break;
            default: {
                static constexpr char HEX[] = "0123456789abcdef";
                escape[1] = 'u';
                escape[2] = '0';
                escape[3] = '0';
                escape[4] = HEX[c >> 4];
                escape[5] = HEX[c & 0xF];
                length = 6;
                break;
            }
        }
        if (!put(escape, length)) {
            return false;
        }
    }
    return put(text.data() + runStart, text.size() - runStart) && put('"');
}

bool Writer::writeBool(bool value) {
    return beginValue() && (value ? put("true", 4) : put("false", 5));
}

bool Writer::writeNull() {
    return beginValue() && put("null", 4);
}

bool Writer::writeUnsigned(uint64_t value) {
    if (!beginValue()) {
        return false;
    }
    char digits[20];
    size_t count = 0;
    do {
        digits[sizeof(digits) - 1 - count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0);
    return put(digits + sizeof(digits) - count, count);
}

bool Writer::writeSigned(int64_t value) {
    if (value >= 0) {
        return writeUnsigned(static_cast<uint64_t>(value));
    }
    if (!beginValue()) {
        return false;
    }
    // The magnitude of INT64_MIN doesn't fit an int64_t
    uint64_t magnitude = uint64_t { 0 } - static_cast<uint64_t>(value);
    char digits[21];
    size_t count = 0;
    do {
        digits[sizeof(digits) - 1 - count++] = static_cast<char>('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude != 0);
    digits[sizeof(digits) - 1 - count++] = '-';
    return put(digits + sizeof(digits) - count, count);
}

bool Writer::writeDouble(double value) {
    if (error_ != Error::None) {
        return false;
    }
    if (!std::isfinite(value)) {
        return fail(Error::InvalidNumber);
    }
    if (!beginValue()) {
        return false;
    }
    // The shortest of 15 and 17 significant digits that reads back as the same value
    char text[32];
    int length = snprintf(text, sizeof(text), "%.15g", value);
    if (strtod(text, nullptr) != value) {
        length = snprintf(text, sizeof(text), "%.17g", value);
    }
    if (length <= 0 || static_cast<size_t>(length) >= sizeof(text)) {
        return fail(Error::InvalidNumber);
    }
    return put(text, static_cast<size_t>(length));
}

bool Writer::finish() {
    if (error_ != Error::None) {
        return false;
    }
    if (finished_ || !rootWritten_ || depth_ != 0) {
        return fail(Error::Usage);
    }
    finished_ = true;
    if (sink_.write == nullptr) {
        buffer_[position_] = '\0';
        return true;
    }
    return flush();
}

}
