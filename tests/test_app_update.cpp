// SPDX-License-Identifier: MIT
#include "openpu/app_update.hpp"
#include "openpu/models.hpp"
#include "openpu/version.hpp"

#include <doctest/doctest.h>

using namespace openpu;

namespace {

class OneShot final : public Transport {
public:
    HttpResponse response;
    std::string url;
    HttpResponse perform(const HttpRequest& req) override
    {
        url = req.url;
        return response;
    }
};

const char* const kTags = R"([
  {"name":"v0.1.0","message":"OpenPU 0.1.0\n\nfirst"},
  {"name":"v0.10.0","message":"OpenPU 0.10.0"},
  {"name":"v0.2.0","message":"OpenPU 0.2.0"},
  {"name":"v1.0.0-rc1","message":"pre-release, ignored"},
  {"name":"experiment","message":"not a version"}
])";

} // namespace

TEST_CASE("semantic versions")
{
    CHECK(SemVer::parse("1.2.3").value() == SemVer{1, 2, 3});
    CHECK(SemVer::parse("v0.10.0").value() == SemVer{0, 10, 0});
    CHECK(SemVer::parse("0.2.0+3.g1a2b3c4.dirty").value() == SemVer{0, 2, 0});
    CHECK_FALSE(SemVer::parse("1.2").has_value());
    CHECK_FALSE(SemVer::parse("1.2.3-rc1").has_value());
    CHECK_FALSE(SemVer::parse("a.b.c").has_value());
    CHECK(SemVer{0, 9, 9} < SemVer{0, 10, 0}); // numeric, not lexical
    CHECK(SemVer{1, 0, 0}.toString() == "1.0.0");
    // The build's own version must be valid, or the update check could never work.
    CHECK(SemVer::parse(version()).has_value());
    CHECK(SemVer::parse(versionDescription()).has_value());
}

TEST_CASE("latest release is the highest vX.Y.Z tag")
{
    AppUpdateConfig cfg;
    cfg.pageUrl = "https://example.test/releases/tag/{tag}";
    const auto r = latestRelease(kTags, cfg);
    REQUIRE(r.has_value());
    CHECK(r->tag == "v0.10.0");
    CHECK(r->pageUrl == "https://example.test/releases/tag/v0.10.0");
    CHECK(r->notes == "OpenPU 0.10.0");
    CHECK_FALSE(latestRelease("[]", cfg).has_value());
    CHECK_THROWS_AS(latestRelease("{}", cfg), ParseError);
}

TEST_CASE("GitHub releases: html_url and body, drafts and pre-releases skipped")
{
    const char* releases = R"([
      {"tag_name":"v0.3.0","draft":true,"prerelease":false,"html_url":"https://gh/d","body":"draft"},
      {"tag_name":"v0.2.1","draft":false,"prerelease":true,"html_url":"https://gh/p","body":"pre"},
      {"tag_name":"v0.2.0","draft":false,"prerelease":false,"html_url":"https://gh/r/v0.2.0","body":"notes"},
      {"tag_name":"v0.1.0","draft":false,"prerelease":false,"html_url":"https://gh/r/v0.1.0","body":"old"}
    ])";
    const auto r = latestRelease(releases, AppUpdateConfig{});
    REQUIRE(r.has_value());
    CHECK(r->tag == "v0.2.0");
    CHECK(r->pageUrl == "https://gh/r/v0.2.0");
    CHECK(r->notes == "notes");
}

TEST_CASE("newer release detection")
{
    OneShot t;
    t.response.status = 200;
    t.response.body = kTags;
    AppUpdateConfig cfg;
    cfg.releasesUrl = "https://example.test/tags";
    const auto newer = checkForNewerRelease(t, cfg, "0.2.0");
    REQUIRE(newer.has_value());
    CHECK(newer->version == SemVer{0, 10, 0});
    CHECK(t.url == "https://example.test/tags");
    CHECK_FALSE(checkForNewerRelease(t, cfg, "0.10.0").has_value());
    CHECK_FALSE(checkForNewerRelease(t, cfg, "1.0.0").has_value());
    t.response.status = 404;
    CHECK_THROWS(checkForNewerRelease(t, cfg, "0.1.0"));
}
