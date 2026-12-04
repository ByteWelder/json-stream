# Benchmarks

Compares reading JSON with json-stream, [cJSON](https://github.com/DaveGamble/cJSON),
[ArduinoJson](https://github.com/bblanchon/ArduinoJson), [jsmn](https://github.com/zserge/jsmn) and
[RapidJSON](https://github.com/Tencent/rapidjson). They are downloaded into the build folder, at fixed versions.

```bash
cmake -S benchmarks -B build/benchmarks
cmake --build build/benchmarks --target report
```

This updates [benchmark.md](../benchmark.md). It needs Linux with glibc. With
`riscv32-esp-elf-g++` in the `PATH` (ESP-IDF's `export.sh`), or `-DESP_CXX=<path>`, it also measures the size on an ESP32-C3.

## What is measured

Every library fills the same structs from the same generated document, and the result is checked before it's measured.

| Scenario | Records | Input | Fields |
|---|--:|---|---|
| large | 200 (about 48 KB) | in memory | all |
| small | 1 | in memory | all |
| stream | 200 | in chunks, like a file or HTTP response | all |
| some fields | 200 | in memory | 2 |

- **Speed**: the median of 25 rounds in which the libraries take turns, on one core, built with `-O3`.
- **RAM**: the peak of heap and stack together, without the document in memory and the structs.
- **Size**: how much the stripped code and data of a program grow when it reads the "large" scenario with the library, built
  with `-Os`, including the code that uses the library. The C library is shared on Linux, so it only counts on the ESP32-C3,
  except for what any firmware already has (`printf()`, `malloc()`, `new`).

## Choices

- Every library is used as its documentation recommends, with the same compiler flags.
- Libraries that stream get a buffer of 512 bytes. cJSON and jsmn can't, so they first read the input into one allocation
  of the exact size.
- ArduinoJson uses a filter for "some fields".
- jsmn only finds where values are, so decoding strings and numbers is done in `use_jsmn.cpp`. It parses twice: first to
  count the tokens. It uses `JSMN_PARENT_LINKS`, without which large arrays take quadratic time.
- RapidJSON uses its SAX parser. By default it doesn't validate UTF-8 and doesn't round numbers exactly, as json-stream
  does. The "strict" row enables both.

## Limits

- Libraries don't check the same things. json-stream and strict RapidJSON validate UTF-8, the others don't. ArduinoJson
  stores short decimals as `float`.
- Speed and RAM are measured on a 64-bit PC. Pointers are half as large on an ESP32, so cJSON and ArduinoJson
  need less RAM there, and the speed differences can be different.
