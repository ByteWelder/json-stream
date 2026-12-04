# Benchmark

Reading JSON with json-stream and other libraries. [benchmarks/README.md](benchmarks/README.md) explains what is measured and how to run it.

- Large: 200 records in memory, all fields
- Small: 1 record
- Stream: like large, but read in chunks
- Some fields: like large, but only 2 fields

## Speed

MB/s, higher is better.

| Library | Large | Small | Stream | Some fields |
|---|--:|--:|--:|--:|
| json-stream | 487 | 452 | 479 | 505 |
| cJSON | 173 | 234 | 173 | 210 |
| ArduinoJson | 80 | 175 | 80 | 516 |
| jsmn | 332 | 342 | 329 | 460 |
| RapidJSON SAX | 802 | 753 | 557 | 870 |
| RapidJSON SAX, strict | 711 | 696 | 484 | 740 |

## RAM

Peak heap and stack in KiB, lower is better.

| Library | Large | Small | Stream | Some fields |
|---|--:|--:|--:|--:|
| json-stream | 0.5 | 0.5 | 1.0 | 0.5 |
| cJSON | 282.2 | 3.5 | 329.7 | 282.4 |
| ArduinoJson | 99.8 | 5.5 | 100.2 | 21.7 |
| jsmn | 99.0 | 2.1 | 146.4 | 97.8 |
| RapidJSON SAX | 0.9 | 0.7 | 1.5 | 0.7 |
| RapidJSON SAX, strict | 1.1 | 1.1 | 1.7 | 1.1 |

## Size

Code and data in KiB, without debug symbols, lower is better.

| Library | Linux | ESP32-C3, with C library |
|---|--:|--:|
| json-stream | 5.9 | 12.6 |
| cJSON | 4.1 | 10.2 |
| ArduinoJson | 8.6 | 10.5 |
| jsmn | 3.6 | 10.2 |
| RapidJSON SAX | 7.7 | 8.7 |
| RapidJSON SAX, strict | 13.5 | 14.7 |

Measured on 12 core 12th Gen Intel(R) Core(TM) i5-1240P with c++ (GCC) 16.2.1 20261029 (Red Hat 16.2.1-3).
