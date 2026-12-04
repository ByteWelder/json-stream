// SPDX-License-Identifier: Apache-2.0
//
// Prints the speed in MB/s: a line per library with a Markdown table cell per scenario
#include "scenarios.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <sched.h>

using Clock = std::chrono::steady_clock;

constexpr size_t LIBRARY_COUNT = std::size(LIBRARIES);
constexpr size_t ROUNDS = 25;
constexpr double ROUND_SECONDS = 0.01;

/** Stays on one core: cores can have different speeds */
static void pinToCore() {
    cpu_set_t allowed;
    if (sched_getaffinity(0, sizeof(allowed), &allowed) != 0) return;
    for (int cpu = 0; cpu < CPU_SETSIZE; cpu++) {
        if (CPU_ISSET(cpu, &allowed)) {
            cpu_set_t one;
            CPU_ZERO(&one);
            CPU_SET(cpu, &one);
            sched_setaffinity(0, sizeof(one), &one);
            return;
        }
    }
}

static double measure(ParseFunction parse, const Document& document, std::vector<Record>& records, size_t iterations) {
    const auto start = Clock::now();
    for (size_t i = 0; i < iterations; i++) {
        Input input { document.json.data(), document.json.size() };
        Output output { records.data(), records.size(), 0 };
        if (!parse(input, output)) exit(1);
    }
    return std::chrono::duration<double>(Clock::now() - start).count();
}

int main() {
    pinToCore();
    std::string lines[LIBRARY_COUNT];
    for (const Scenario& scenario : SCENARIOS) {
        const Document document = createDocument(scenario.recordCount);
        std::vector<Record> records(scenario.recordCount);
        size_t iterations[LIBRARY_COUNT];
        std::vector<double> speeds[LIBRARY_COUNT];

        for (size_t i = 0; i < LIBRARY_COUNT; i++) {
            verify(LIBRARIES[i], scenario, document);
            // As many iterations as fit in a round, which also warms up
            iterations[i] = 1;
            double seconds;
            while ((seconds = measure(LIBRARIES[i].*scenario.parse, document, records, iterations[i])) < ROUND_SECONDS) {
                iterations[i] *= 2;
            }
        }
        // The libraries take turns, so that changes of the clock speed affect all of them, and each goes first in turn
        for (size_t round = 0; round < ROUNDS; round++) {
            for (size_t turn = 0; turn < LIBRARY_COUNT; turn++) {
                const size_t i = (round + turn) % LIBRARY_COUNT;
                const double seconds = measure(LIBRARIES[i].*scenario.parse, document, records, iterations[i]);
                speeds[i].push_back(static_cast<double>(document.json.size() * iterations[i]) / seconds / 1e6);
            }
        }
        for (size_t i = 0; i < LIBRARY_COUNT; i++) {
            std::nth_element(speeds[i].begin(), speeds[i].begin() + ROUNDS / 2, speeds[i].end());
            char cell[32];
            snprintf(cell, sizeof(cell), " %.0f |", speeds[i][ROUNDS / 2]);
            lines[i] += cell;
        }
    }
    for (const std::string& line : lines) {
        printf("%s\n", line.c_str());
    }
}
