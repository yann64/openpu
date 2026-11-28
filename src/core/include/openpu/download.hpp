// SPDX-License-Identifier: MIT
#pragma once

#include "openpu/cancel.hpp"
#include "openpu/http.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>

namespace openpu {

struct DownloadProgress {
    std::uint64_t total = 0;       ///< file size in bytes
    std::uint64_t done = 0;        ///< bytes on disk
    std::uint64_t resumedFrom = 0; ///< bytes already present when this session started
    std::chrono::steady_clock::duration elapsed{};
    int attempt = 0;               ///< 0 for the first try, then 1..maxRetries

    /// Estimated remaining time based on this session's throughput (nullopt if unknown).
    std::optional<std::chrono::seconds> remaining() const;
};

using ProgressCallback = std::function<void(const DownloadProgress&)>;

struct DownloadOptions {
    int maxRetries = 5;
    std::chrono::milliseconds connectTimeout{5000};
    std::chrono::milliseconds stallTimeout{10000};
    std::chrono::milliseconds retryDelay{2000};
    std::chrono::milliseconds progressInterval{250};
};

class DownloadError : public std::runtime_error {
public:
    enum class Kind {
        Network, ///< retries exhausted
        Http,    ///< server refused (4xx/5xx on HEAD or GET)
        Disk,    ///< local write failure, fatal immediately
    };
    DownloadError(Kind kind, const std::string& what) : std::runtime_error(what), kind_(kind) {}
    Kind kind() const noexcept { return kind_; }

private:
    Kind kind_;
};

struct DownloadResult {
    std::filesystem::path file;
    std::uint64_t size = 0;
    bool alreadyComplete = false; ///< nothing had to be transferred
};

class Downloader {
public:
    explicit Downloader(Transport& transport, DownloadOptions options = {});

    /// Resumable download of a (large) update archive into `dir`.
    /// HEAD (following redirects) gives the size and the final URL whose last path segment is the
    /// file name; an existing partial file is continued with a Range request. Network failures are
    /// retried, keeping the partial file. Throws DownloadError or Cancelled.
    DownloadResult downloadResumable(const std::string& url, const std::filesystem::path& dir,
                                     const ProgressCallback& onProgress = {}, const CancelToken* cancel = nullptr);

    /// Small download (license file). The name comes from Content-Disposition, falling back to the
    /// URL. If `knownName` exists in `dir` it is reused without any request. The body goes to a
    /// temporary file renamed on success, so an interrupted transfer never leaves a truncated file.
    DownloadResult downloadSmall(const std::string& url, const std::filesystem::path& dir,
                                 const std::optional<std::string>& knownName = std::nullopt,
                                 const CancelToken* cancel = nullptr);

    /// File name a resumable download of `url` will get (HEAD request).
    std::string resolveFileName(const std::string& url);

private:
    struct Probe {
        std::string finalUrl;
        std::uint64_t size = 0;
        std::string fileName;
    };
    Probe probe(const std::string& url);

    Transport& transport_;
    DownloadOptions options_;
};

} // namespace openpu
