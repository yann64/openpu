// SPDX-License-Identifier: MIT
#include "openpu/job.hpp"

#include <cctype>
#include <cstdlib>
#include <system_error>

namespace openpu {

namespace fs = std::filesystem;

namespace {

struct GuideLinks {
    const char* nac;
    const char* rcc;
    const char* aio;
};

// From the official application's translations (dist/ovip-ui/assets/i18n/{fr,en}.json).
constexpr GuideLinks kFrench{
    "https://www.peugeot.fr/content/dam/peugeot/master/media/manual/1/fr/map-software-nac-fr.632350.pdf",
    "https://www.peugeot.fr/content/dam/peugeot/master/media/manual/1/fr/map-software-rcc-fr.632352.pdf",
    "https://www.peugeot.fr/content/dam/peugeot/master/media/manual/1/fr/map-software-iao-fr.793298.pdf",
};
constexpr GuideLinks kEnglish{
    "https://www.peugeot.co.uk/content/dam/peugeot/master/media/manual/1/en/map-software-nac-en.632380.pdf",
    "https://www.peugeot.co.uk/content/dam/peugeot/master/media/manual/1/en/map-software-rcc-en.632382.pdf",
    "https://www.peugeot.co.uk/content/dam/peugeot/master/media/manual/1/en/map-software-iao-es.793301.pdf",
};
constexpr const char* kCronyGuide = "https://www.stellantis.com/";

std::uint64_t sizeOf(const fs::path& p)
{
    std::error_code ec;
    const auto s = fs::file_size(p, ec);
    return ec ? 0 : static_cast<std::uint64_t>(s);
}

} // namespace

std::string guideUrl(std::string_view key, std::string_view language)
{
    const GuideLinks& links = language == "fr" ? kFrench : kEnglish;
    if (key == "path_guide_rcc")
        return links.rcc;
    if (key == "path_guide_aio")
        return links.aio;
    if (key.substr(0, 16) == "path_guide_wave_")
        return links.nac;
    if (key.substr(0, 17) == "path_guide_crony_")
        return kCronyGuide;
    return {};
}

std::string systemLanguage()
{
    for (const char* var : {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* v = std::getenv(var); // NOLINT(concurrency-mt-unsafe)
        if (v == nullptr || *v == '\0')
            continue;
        std::string s(v);
        if (s == "C" || s == "POSIX" || s.size() < 2)
            continue;
        std::string lang;
        for (char c : s.substr(0, 2))
            lang.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        return lang;
    }
    return "en";
}

std::uint64_t DownloadPlan::totalSize() const
{
    return (firmware ? firmware->size : 0) + (map ? map->size : 0);
}

std::uint64_t DownloadPlan::requiredSpace() const
{
    return withMargin(totalSize());
}

UsbWritePlan DownloadedFiles::writePlan() const
{
    UsbWritePlan plan;
    if (firmware) {
        plan.license = license;
        plan.archives.push_back(*firmware);
    }
    if (map)
        plan.archives.push_back(*map);
    return plan;
}

void DownloadedFiles::remove() const
{
    std::error_code ec;
    for (const auto& f : {license, firmware, map})
        if (f)
            fs::remove(*f, ec);
}

DownloadedFiles downloadUpdates(Downloader& downloader, const DownloadPlan& plan, const JobProgressCallback& onProgress,
                                const CancelToken* cancel)
{
    DownloadedFiles files;
    auto forward = [&](DownloadItem item) {
        return [&onProgress, item](const DownloadProgress& p) {
            if (onProgress)
                onProgress(JobProgress{item, p});
        };
    };
    if (plan.firmware) {
        if (!plan.firmware->licenseUrl.empty()) {
            const auto lic = downloader.downloadSmall(plan.firmware->licenseUrl, plan.dir, std::nullopt, cancel);
            files.license = lic.file;
            if (onProgress) {
                DownloadProgress p;
                p.total = p.done = sizeOf(lic.file);
                onProgress(JobProgress{DownloadItem::License, p});
            }
        }
        files.firmware = downloader.downloadResumable(plan.firmware->url, plan.dir, forward(DownloadItem::Firmware), cancel).file;
    }
    if (plan.map)
        files.map = downloader.downloadResumable(plan.map->url, plan.dir, forward(DownloadItem::Map), cancel).file;
    return files;
}

} // namespace openpu
