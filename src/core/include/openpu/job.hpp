// SPDX-License-Identifier: MIT
#pragma once

#include "openpu/download.hpp"
#include "openpu/models.hpp"
#include "openpu/usb.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace openpu {

/// URL of the installation guide (PDF) for a guide key such as "path_guide_rcc".
/// `language` is an ISO 639-1 code; French and English are known, anything else gives English.
std::string guideUrl(std::string_view guideKey, std::string_view language);

/// Two-letter language of the user session (LANGUAGE / LC_ALL / LC_MESSAGES / LANG), "en" by default.
std::string systemLanguage();

/// What to download for one vehicle.
struct DownloadPlan {
    std::optional<UpdateInfo> firmware;
    std::optional<UpdateInfo> map;
    std::filesystem::path dir;

    /// Bytes still to download (announced sizes minus partial files already in `dir`), +10 %.
    /// Partial files are matched by name, so this needs the names (see resolveNames()).
    std::uint64_t requiredSpace() const;
    /// Total announced size.
    std::uint64_t totalSize() const;
};

struct DownloadedFiles {
    std::optional<std::filesystem::path> license;
    std::optional<std::filesystem::path> firmware;
    std::optional<std::filesystem::path> map;

    /// Write plan for the stick: license (with firmware only), firmware archive, then map archive.
    UsbWritePlan writePlan() const;
    /// Removes every file of the set (after a successful copy, or when the user gives up).
    void remove() const;
};

enum class DownloadItem { License, Firmware, Map };

struct JobProgress {
    DownloadItem item = DownloadItem::Firmware;
    DownloadProgress progress;
};
using JobProgressCallback = std::function<void(const JobProgress&)>;

/// Official order: license (firmware only), firmware, map. Partial files are resumed.
DownloadedFiles downloadUpdates(Downloader& downloader, const DownloadPlan& plan, const JobProgressCallback& onProgress = {},
                                const CancelToken* cancel = nullptr);

} // namespace openpu
