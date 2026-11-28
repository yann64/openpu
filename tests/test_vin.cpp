// SPDX-License-Identifier: MIT
#include "openpu/vin.hpp"

#include <doctest/doctest.h>

using openpu::isValidVin;
using openpu::normalizeVin;

TEST_CASE("VIN validation follows ^V[FR]3[A-Z0-9]{14}$")
{
    CHECK(isValidVin("VF3ABCDEFGH123456"));
    CHECK(isValidVin("VR3UPHNKSKT000001"));
    CHECK_FALSE(isValidVin(""));
    CHECK_FALSE(isValidVin("VF3ABCDEFGH12345"));   // 16 chars
    CHECK_FALSE(isValidVin("VF3ABCDEFGH1234567")); // 18 chars
    CHECK_FALSE(isValidVin("VX3ABCDEFGH123456"));  // bad 2nd char
    CHECK_FALSE(isValidVin("VF1ABCDEFGH123456"));  // Renault WMI
    CHECK_FALSE(isValidVin("WF3ABCDEFGH123456"));
    CHECK_FALSE(isValidVin("vf3abcdefgh123456")); // must be normalised first
    CHECK_FALSE(isValidVin("VF3ABCDEFGH12345-"));
}

TEST_CASE("VIN normalisation upper-cases and strips blanks")
{
    CHECK(normalizeVin("  vf3 abcd efgh 123456\n") == "VF3ABCDEFGH123456");
    CHECK(isValidVin(normalizeVin("vr3uphnksk t000001")));
}
