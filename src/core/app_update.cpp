// SPDX-License-Identifier: MIT
#include "openpu/app_update.hpp"

#include "openpu/models.hpp"

#include <cstdlib>
#include <nlohmann/json.hpp>

namespace openpu {

namespace {

std::optional<unsigned> number(std::string_view s)
{
    if (s.empty() || s.size() > 6)
        return std::nullopt;
    unsigned v = 0;
    for (char c : s) {
        if (c < '0' || c > '9')
            return std::nullopt;
        v = v * 10 + static_cast<unsigned>(c - '0');
    }
    return v;
}

void overrideFromEnv(std::string& field, const char* name)
{
    const char* value = std::getenv(name); // NOLINT(concurrency-mt-unsafe): read once at startup
    if (value != nullptr && *value != '\0')
        field = value;
}

} // namespace

std::optional<SemVer> SemVer::parse(std::string_view text)
{
    if (!text.empty() && (text.front() == 'v' || text.front() == 'V'))
        text.remove_prefix(1);
    text = text.substr(0, text.find('+'));
    const auto dot1 = text.find('.');
    const auto dot2 = dot1 == std::string_view::npos ? dot1 : text.find('.', dot1 + 1);
    if (dot2 == std::string_view::npos)
        return std::nullopt;
    const auto major = number(text.substr(0, dot1));
    const auto minor = number(text.substr(dot1 + 1, dot2 - dot1 - 1));
    const auto patch = number(text.substr(dot2 + 1)); // "1.2.3-rc1" fails here: no pre-releases
    if (!major || !minor || !patch)
        return std::nullopt;
    return SemVer{*major, *minor, *patch};
}

std::string SemVer::toString() const
{
    return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}

AppUpdateConfig AppUpdateConfig::fromEnvironment()
{
    AppUpdateConfig c;
    overrideFromEnv(c.releasesUrl, "OPENPU_RELEASES_URL");
    overrideFromEnv(c.pageUrl, "OPENPU_RELEASE_PAGE_URL");
    return c;
}

std::optional<AppRelease> latestRelease(std::string_view json, const AppUpdateConfig& config)
{
    const auto doc = nlohmann::json::parse(json, nullptr, false);
    if (doc.is_discarded() || !doc.is_array())
        throw ParseError("unexpected release list");
    const auto text = [](const nlohmann::json& o, const char* key) {
        auto it = o.find(key);
        return it != o.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    const auto flag = [](const nlohmann::json& o, const char* key) {
        auto it = o.find(key);
        return it != o.end() && it->is_boolean() && it->get<bool>();
    };
    std::optional<AppRelease> best;
    for (const auto& item : doc) {
        if (!item.is_object() || flag(item, "draft") || flag(item, "prerelease"))
            continue;
        // Releases carry "tag_name"; plain tags carry "name".
        const bool isRelease = item.contains("tag_name");
        const std::string tag = text(item, isRelease ? "tag_name" : "name");
        if (tag.empty() || tag.front() != 'v')
            continue;
        const auto v = SemVer::parse(tag);
        if (!v || (best && !(best->version < *v)))
            continue;
        AppRelease r;
        r.version = *v;
        r.tag = tag;
        r.pageUrl = text(item, "html_url");
        if (r.pageUrl.empty()) {
            r.pageUrl = config.pageUrl;
            const auto pos = r.pageUrl.find("{tag}");
            if (pos != std::string::npos)
                r.pageUrl.replace(pos, 5, tag);
        }
        r.notes = text(item, isRelease ? "body" : "message");
        best = std::move(r);
    }
    return best;
}

std::optional<AppRelease> checkForNewerRelease(Transport& transport, const AppUpdateConfig& config,
                                               std::string_view currentVersion)
{
    const auto current = SemVer::parse(currentVersion);
    if (!current)
        throw std::runtime_error("invalid current version");
    HttpRequest req;
    req.url = config.releasesUrl;
    req.headers.emplace_back("Accept", "application/vnd.github+json, application/json");
    req.stallTimeout = std::chrono::seconds(20);
    const HttpResponse r = transport.perform(req);
    if (r.status != 200)
        throw std::runtime_error("release server answered HTTP " + std::to_string(r.status));
    auto latest = latestRelease(r.body, config);
    if (latest && *current < latest->version)
        return latest;
    return std::nullopt;
}

} // namespace openpu
