// SPDX-License-Identifier: Apache-2.0
//
// The smallest program that uses one library, or none when LIBRARY isn't defined. The difference is the library's size.
#include "benchmark.h"

#include <cstdio>
#include <cstdlib>

static const char* volatile json = "[]";
static void* volatile memory;

int main() {
    // Any firmware already has these, so they don't count for the libraries that need them
    delete new char(json[0]);
    printf("%s %f\n", json, static_cast<double>(json[0]));
    memory = realloc(malloc(strlen(json)), 100);
    memcpy(memory, json, strlen(json));
    memmove(memory, json, strlen(json));
    memset(memory, 0, strlen(json));
    const int difference = memcmp(memory, json, strlen(json)) + strcmp(static_cast<char*>(memory), json);
    free(memory);
#ifdef LIBRARY
    static Record records[1];
    Input input { json, strlen(json) };
    Output output { records, 1, 0 };
    return LIBRARY::allFromMemory(input, output) ? difference : 1;
#else
    return difference;
#endif
}
