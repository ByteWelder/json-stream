// SPDX-License-Identifier: Apache-2.0
#include "doctest.h"

extern "C" int json_c_api_test(void);

TEST_CASE("C API") {
    CHECK_EQ(json_c_api_test(), 0);
}
