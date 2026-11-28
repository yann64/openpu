// SPDX-License-Identifier: MIT
#include "openpu/http.hpp"

#include <doctest/doctest.h>

using namespace openpu;

TEST_CASE("filename from Content-Disposition")
{
    CHECK(filenameFromContentDisposition("attachment; filename=license_ABC.key") == "license_ABC.key");
    CHECK(filenameFromContentDisposition("attachment; filename=\"licenses_1_20240101.tar\"") ==
          "licenses_1_20240101.tar");
    CHECK(filenameFromContentDisposition("attachment;filename=a.key; size=3") == "a.key");
    CHECK(filenameFromContentDisposition("attachment; filename*=UTF-8''l%C3%A9.key; filename=x.key") == "l\xC3\xA9.key");
    CHECK(filenameFromContentDisposition("inline") == "");
    CHECK(filenameFromContentDisposition("attachment; filename=../../etc/passwd") == "passwd");
    CHECK(filenameFromContentDisposition("attachment; filename=\"..\"") == "");
}

TEST_CASE("filename from URL")
{
    CHECK(filenameFromUrl("https://ds4emloty3shq.cloudfront.net/BOSCH/RCC_EU/rcc-firmware/PSA_rcc.tar") == "PSA_rcc.tar");
    CHECK(filenameFromUrl("https://h/a/b.tar?sig=1&x=2#frag") == "b.tar");
    CHECK(filenameFromUrl("https://h/a/my%20file.tar") == "my file.tar");
    CHECK(filenameFromUrl("https://h") == "");
    CHECK(filenameFromUrl("https://h/") == "");
}
