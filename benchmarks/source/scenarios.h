// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "benchmark.h"

#include <string>
#include <vector>

struct Library {
    const char* name;
    ParseFunction allFromMemory;
    ParseFunction allFromStream;
    ParseFunction someFromMemory;
};

#define LIBRARY(title, name) { title, name::allFromMemory, name::allFromStream, name::someFromMemory }

/** The order and names match those in report.cmake */
inline const Library LIBRARIES[] = {
    LIBRARY("json-stream", use_json_stream),
    LIBRARY("cJSON", use_cjson),
    LIBRARY("ArduinoJson", use_arduinojson),
    LIBRARY("jsmn", use_jsmn),
    LIBRARY("RapidJSON SAX", use_rapidjson),
    LIBRARY("RapidJSON SAX, strict", use_rapidjson_strict),
};

/** "Large" is the reference, the others differ from it in one way */
struct Scenario {
    const char* name;
    size_t recordCount;
    ParseFunction Library::*parse;
    bool allFields;
};

inline const Scenario SCENARIOS[] = {
    { "large", 200, &Library::allFromMemory, true },
    { "small", 1, &Library::allFromMemory, true },
    { "stream", 200, &Library::allFromStream, true },
    { "some fields", 200, &Library::someFromMemory, false },
};

struct Document {
    std::string json;
    std::vector<Record> expected;
};

/** Generates the same document every time */
Document createDocument(size_t recordCount);

/** Parses the document once and compares the result with what was generated, exits the program when it's wrong */
void verify(const Library& library, const Scenario& scenario, const Document& document);
