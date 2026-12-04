// SPDX-License-Identifier: Apache-2.0
//
// Prints the peak memory use in KiB, heap and stack together: a line per library with a Markdown table cell per
// scenario. Separate from the speed benchmark, because counting allocations slows them down. Only for Linux with glibc.
#include "scenarios.h"

#include <cstdio>
#include <iterator>
#include <malloc.h>

// region Heap

extern "C" void* __libc_malloc(size_t);
extern "C" void* __libc_calloc(size_t, size_t);
extern "C" void* __libc_realloc(void*, size_t);
extern "C" void __libc_free(void*);

static long heapUsed = 0;
static long heapPeak = 0;

static void* added(void* pointer) {
    heapUsed += static_cast<long>(malloc_usable_size(pointer));
    if (heapUsed > heapPeak) heapPeak = heapUsed;
    return pointer;
}

extern "C" void* malloc(size_t size) { return added(__libc_malloc(size)); }
extern "C" void* calloc(size_t count, size_t size) { return added(__libc_calloc(count, size)); }

extern "C" void* realloc(void* pointer, size_t size) {
    const auto before = static_cast<long>(malloc_usable_size(pointer));
    void* result = __libc_realloc(pointer, size);
    if (result != nullptr || size == 0) heapUsed -= before;
    return added(result);
}

extern "C" void free(void* pointer) {
    heapUsed -= static_cast<long>(malloc_usable_size(pointer));
    __libc_free(pointer);
}

// endregion

// region Stack

constexpr size_t STACK_CHECKED = 256 * 1024;
constexpr unsigned char PAINT = 0xA5;

/** Fills the unused stack below this function's frame, except for the last bytes, which its own loop may use */
__attribute__((noinline)) static void paintStack() {
    auto* top = static_cast<volatile unsigned char*>(__builtin_frame_address(0)) - 128;
    for (size_t i = 0; i < STACK_CHECKED; i++) top[-static_cast<long>(i)] = PAINT;
}

/** @return how far the stack was used below this function's frame */
__attribute__((noinline)) static size_t usedStack() {
    auto* top = static_cast<volatile unsigned char*>(__builtin_frame_address(0)) - 128;
    size_t i = STACK_CHECKED - 1;
    while (i > 0 && top[-static_cast<long>(i)] == PAINT) i--;
    return i + 128;
}

// endregion

int main() {
    std::string lines[std::size(LIBRARIES)];
    for (const Scenario& scenario : SCENARIOS) {
        const Document document = createDocument(scenario.recordCount);
        std::vector<Record> records(scenario.recordCount);
        for (size_t i = 0; i < std::size(LIBRARIES); i++) {
            // Also resolves the functions of shared libraries, which uses stack
            verify(LIBRARIES[i], scenario, document);
            const ParseFunction parse = LIBRARIES[i].*scenario.parse;
            Input input { document.json.data(), document.json.size() };
            Output output { records.data(), records.size(), 0 };
            const long heapBefore = heapUsed;
            heapPeak = heapUsed;
            paintStack();
            const bool success = parse(input, output);
            const size_t stack = usedStack();
            if (!success) return 1;
            const size_t heap = static_cast<size_t>(heapPeak - heapBefore);
            char cell[32];
            snprintf(cell, sizeof(cell), " %.1f |", static_cast<double>(heap + stack) / 1024);
            lines[i] += cell;
        }
    }
    for (const std::string& line : lines) {
        printf("%s\n", line.c_str());
    }
}
