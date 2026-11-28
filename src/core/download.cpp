// SPDX-License-Identifier: MIT
#include "openpu/download.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <system_error>
#include <thread>

namespace openpu {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

std::optional<std::chrono::seconds> DownloadProgress::remaining() const
{
    if (done >= total)
        return std::chrono::seconds(0);
    const double secs = std::chrono::duration<double>(elapsed).count();
    const std::uint64_t transferred = done > resumedFrom ? done - resumedFrom : 0;
    if (transferred == 0 || secs <= 0.0)
        return std::nullopt;
    const double rate = static_cast<double>(transferred) / secs;
    return std::chrono::seconds(static_cast<long long>(static_cast<double>(total - done) / rate));
}

namespace {

/// Failure worth another attempt (server hiccup, short read...), as opposed to DownloadError.
class Retryable : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

void throwIfCancelled(const CancelToken* cancel)
{
    if (cancel != nullptr && cancel->cancelled())
        throw Cancelled();
}

void interruptibleSleep(std::chrono::milliseconds total, const CancelToken* cancel)
{
    const auto end = Clock::now() + total;
    while (Clock::now() < end) {
        throwIfCancelled(cancel);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

std::optional<std::uint64_t> parseLength(const std::map<std::string, std::string>& headers)
{
    const auto it = headers.find("content-length");
    if (it == headers.end())
        return std::nullopt;
    try {
        std::size_t pos = 0;
        const unsigned long long v = std::stoull(it->second, &pos);
        if (pos != it->second.size())
            return std::nullopt;
        return static_cast<std::uint64_t>(v);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

/// Start offset of a `Content-Range: bytes <start>-<end>/<total>` header.
std::optional<std::uint64_t> parseRangeStart(const std::map<std::string, std::string>& headers)
{
    const auto it = headers.find("content-range");
    if (it == headers.end())
        return std::nullopt;
    const std::string& v = it->second;
    const auto sp = v.find(' ');
    const auto dash = v.find('-');
    if (sp == std::string::npos || dash == std::string::npos || dash < sp)
        return std::nullopt;
    try {
        return static_cast<std::uint64_t>(std::stoull(v.substr(sp + 1, dash - sp - 1)));
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::string errnoText()
{
    return std::strerror(errno); // NOLINT(concurrency-mt-unsafe): message only
}

/// FILE* holder whose close status is checked explicitly.
class OutFile {
public:
    OutFile() = default;
    OutFile(const OutFile&) = delete;
    OutFile& operator=(const OutFile&) = delete;
    ~OutFile()
    {
        if (f_ != nullptr)
            (void)std::fclose(f_);
    }

    bool open(const fs::path& path, bool append)
    {
        f_ = std::fopen(path.c_str(), append ? "ab" : "wb"); // NOLINT(cppcoreguidelines-owning-memory)
        return f_ != nullptr;
    }
    bool isOpen() const { return f_ != nullptr; }
    bool write(const char* data, std::size_t n) { return std::fwrite(data, 1, n, f_) == n; }
    bool close()
    {
        if (f_ == nullptr)
            return true;
        const bool ok = std::fclose(f_) == 0;
        f_ = nullptr;
        return ok;
    }

private:
    std::FILE* f_ = nullptr;
};

std::uint64_t fileSizeOrZero(const fs::path& p)
{
    std::error_code ec;
    const auto size = fs::file_size(p, ec);
    return ec ? 0 : static_cast<std::uint64_t>(size);
}

} // namespace

Downloader::Downloader(Transport& transport, DownloadOptions options) : transport_(transport), options_(options) {}

Downloader::Probe Downloader::probe(const std::string& url)
{
    HttpRequest req;
    req.method = HttpMethod::Head;
    req.url = url;
    req.headers.emplace_back("Connection", "keep-alive");
    req.connectTimeout = options_.connectTimeout;
    req.stallTimeout = options_.stallTimeout;
    const HttpResponse r = transport_.perform(req);

    if (r.status >= 400 && r.status < 500)
        throw DownloadError(DownloadError::Kind::Http, "HTTP " + std::to_string(r.status) + " for " + url);
    if (r.status != 200)
        throw Retryable("HEAD returned HTTP " + std::to_string(r.status));
    const auto length = parseLength(r.headers);
    if (!length || *length == 0)
        throw Retryable("HEAD response without Content-Length");

    Probe p;
    p.finalUrl = r.effectiveUrl.empty() ? url : r.effectiveUrl;
    p.size = *length;
    const auto cd = r.headers.find("content-disposition");
    if (cd != r.headers.end())
        p.fileName = filenameFromContentDisposition(cd->second);
    if (p.fileName.empty())
        p.fileName = filenameFromUrl(p.finalUrl);
    if (p.fileName.empty())
        throw DownloadError(DownloadError::Kind::Http, "cannot determine a file name for " + p.finalUrl);
    return p;
}

std::string Downloader::resolveFileName(const std::string& url)
{
    for (int attempt = 0;; ++attempt) {
        try {
            return probe(url).fileName;
        } catch (const NetworkError& e) {
            if (attempt >= options_.maxRetries)
                throw DownloadError(DownloadError::Kind::Network, e.what());
        } catch (const Retryable& e) {
            if (attempt >= options_.maxRetries)
                throw DownloadError(DownloadError::Kind::Network, e.what());
        }
        std::this_thread::sleep_for(options_.retryDelay);
    }
}

DownloadResult Downloader::downloadResumable(const std::string& url, const fs::path& dir,
                                             const ProgressCallback& onProgress, const CancelToken* cancel)
{
    const auto start = Clock::now();
    std::optional<std::uint64_t> resumedFrom;
    bool transferredSomething = false;

    for (int attempt = 0;; ++attempt) {
        throwIfCancelled(cancel);
        std::string failure;
        try {
            const Probe p = probe(url);
            std::error_code ec;
            fs::create_directories(dir, ec);
            if (ec)
                throw DownloadError(DownloadError::Kind::Disk, "cannot create " + dir.string() + ": " + ec.message());
            const fs::path path = dir / p.fileName;

            std::uint64_t have = fileSizeOrZero(path);
            if (have > p.size) { // stale file from another version: start over
                fs::remove(path, ec);
                have = 0;
            }
            if (!resumedFrom)
                resumedFrom = have;

            DownloadProgress progress;
            progress.total = p.size;
            progress.done = have;
            progress.resumedFrom = *resumedFrom;
            progress.attempt = attempt;
            auto lastReport = Clock::now() - options_.progressInterval;
            auto report = [&](bool force) {
                if (!onProgress)
                    return;
                const auto now = Clock::now();
                if (!force && now - lastReport < options_.progressInterval)
                    return;
                lastReport = now;
                progress.elapsed = now - start;
                onProgress(progress);
            };

            if (have == p.size) {
                report(true);
                return {path, p.size, !transferredSomething};
            }

            OutFile out;
            bool diskError = false;
            bool overflow = false;
            long badStatus = 0;
            std::string diskDetail;

            HttpRequest req;
            req.method = HttpMethod::Get;
            req.url = p.finalUrl;
            req.connectTimeout = options_.connectTimeout;
            req.stallTimeout = options_.stallTimeout;
            if (have > 0)
                req.headers.emplace_back("Range", "bytes=" + std::to_string(have) + "-" + std::to_string(p.size - 1));

            req.onHeaders = [&](long status, const std::map<std::string, std::string>& headers) {
                const auto length = parseLength(headers);
                bool append = false;
                if (status == 206 && have > 0) {
                    const auto rangeStart = parseRangeStart(headers);
                    if ((rangeStart && *rangeStart != have) || (length && *length != p.size - have)) {
                        badStatus = status; // inconsistent partial response
                        return false;
                    }
                    append = true;
                } else if (status == 200) {
                    // No range support (or fresh download): rewrite the whole file.
                    if (length && *length != p.size) {
                        badStatus = status;
                        return false;
                    }
                    progress.done = 0;
                } else {
                    badStatus = status;
                    return false;
                }
                if (!out.open(path, append)) {
                    diskError = true;
                    diskDetail = "cannot open " + path.string() + ": " + errnoText();
                    return false;
                }
                return true;
            };
            req.onData = [&](const char* data, std::size_t n) {
                if (cancel != nullptr && cancel->cancelled())
                    return false;
                if (progress.done + n > p.size) {
                    overflow = true;
                    return false;
                }
                if (!out.write(data, n)) {
                    diskError = true;
                    diskDetail = "write to " + path.string() + " failed: " + errnoText();
                    return false;
                }
                progress.done += n;
                transferredSomething = true;
                report(false);
                return true;
            };

            try {
                transport_.perform(req);
            } catch (const TransferAborted&) {
                (void)out.close();
                throwIfCancelled(cancel);
                if (diskError)
                    throw DownloadError(DownloadError::Kind::Disk, diskDetail);
                if (overflow) {
                    fs::remove(path, ec);
                    throw Retryable("server sent more data than announced");
                }
                if (badStatus == 416) { // our offset is not satisfiable: restart from scratch
                    fs::remove(path, ec);
                    throw Retryable("HTTP 416 on range request");
                }
                if (badStatus >= 400 && badStatus < 500)
                    throw DownloadError(DownloadError::Kind::Http, "HTTP " + std::to_string(badStatus) + " for " + p.finalUrl);
                throw Retryable("unexpected response (HTTP " + std::to_string(badStatus) + ")");
            } catch (const NetworkError&) {
                if (!out.close())
                    throw DownloadError(DownloadError::Kind::Disk, "closing " + path.string() + ": " + errnoText());
                throw;
            }
            if (!out.close())
                throw DownloadError(DownloadError::Kind::Disk, "closing " + path.string() + ": " + errnoText());

            report(true);
            if (fileSizeOrZero(path) != p.size)
                throw Retryable("incomplete transfer");
            return {path, p.size, false};
        } catch (const NetworkError& e) {
            failure = e.what();
        } catch (const Retryable& e) {
            failure = e.what();
        }
        if (attempt >= options_.maxRetries)
            throw DownloadError(DownloadError::Kind::Network,
                                "giving up after " + std::to_string(attempt + 1) + " attempts: " + failure);
        interruptibleSleep(options_.retryDelay, cancel);
    }
}

DownloadResult Downloader::downloadSmall(const std::string& url, const fs::path& dir,
                                         const std::optional<std::string>& knownName, const CancelToken* cancel)
{
    std::error_code ec;
    if (knownName && !knownName->empty()) {
        const fs::path existing = dir / *knownName;
        if (fs::is_regular_file(existing, ec))
            return {existing, fileSizeOrZero(existing), true};
    }
    fs::create_directories(dir, ec);
    if (ec)
        throw DownloadError(DownloadError::Kind::Disk, "cannot create " + dir.string() + ": " + ec.message());

    const fs::path tmp =
        dir / (".openpu-" + std::to_string(Clock::now().time_since_epoch().count()) + ".part");

    for (int attempt = 0;; ++attempt) {
        throwIfCancelled(cancel);
        OutFile out;
        bool diskError = false;
        long badStatus = 0;

        HttpRequest req;
        req.method = HttpMethod::Get;
        req.url = url;
        req.connectTimeout = options_.connectTimeout;
        req.stallTimeout = options_.stallTimeout;
        req.onHeaders = [&](long status, const std::map<std::string, std::string>&) {
            if (status != 200) {
                badStatus = status;
                return false;
            }
            if (!out.open(tmp, false)) {
                diskError = true;
                return false;
            }
            return true;
        };
        req.onData = [&](const char* data, std::size_t n) {
            if (cancel != nullptr && cancel->cancelled())
                return false;
            if (!out.write(data, n)) {
                diskError = true;
                return false;
            }
            return true;
        };

        std::string failure;
        try {
            const HttpResponse r = transport_.perform(req);
            if (!out.close()) {
                fs::remove(tmp, ec);
                throw DownloadError(DownloadError::Kind::Disk, "writing " + tmp.string() + ": " + errnoText());
            }
            if (fileSizeOrZero(tmp) == 0) {
                // Majestic answers the first LicenseDownload of an update with an empty
                // "licenses_<id>_<timestamp>.tar" while the license is being generated; the real
                // license_<UIN>.key comes on a later call. Never keep an empty file.
                fs::remove(tmp, ec);
                if (attempt >= options_.maxRetries)
                    throw DownloadError(DownloadError::Kind::Http, "server keeps returning an empty file for " + url);
                interruptibleSleep(options_.retryDelay * (attempt + 1), cancel);
                continue;
            }
            std::string name;
            const auto cd = r.headers.find("content-disposition");
            if (cd != r.headers.end())
                name = filenameFromContentDisposition(cd->second);
            if (name.empty())
                name = filenameFromUrl(r.effectiveUrl.empty() ? url : r.effectiveUrl);
            if (name.empty() && knownName)
                name = *knownName;
            if (name.empty()) {
                fs::remove(tmp, ec);
                throw DownloadError(DownloadError::Kind::Http, "cannot determine a file name for " + url);
            }
            const fs::path finalPath = dir / name;
            fs::rename(tmp, finalPath, ec);
            if (ec) {
                fs::remove(tmp, ec);
                throw DownloadError(DownloadError::Kind::Disk, "cannot rename to " + finalPath.string());
            }
            return {finalPath, fileSizeOrZero(finalPath), false};
        } catch (const TransferAborted&) {
            (void)out.close();
            fs::remove(tmp, ec);
            throwIfCancelled(cancel);
            if (diskError)
                throw DownloadError(DownloadError::Kind::Disk, "cannot write " + tmp.string());
            if (badStatus >= 400 && badStatus < 500)
                throw DownloadError(DownloadError::Kind::Http, "HTTP " + std::to_string(badStatus) + " for " + url);
            failure = "HTTP " + std::to_string(badStatus);
        } catch (const NetworkError& e) {
            (void)out.close();
            fs::remove(tmp, ec);
            failure = e.what();
        }
        if (attempt >= options_.maxRetries)
            throw DownloadError(DownloadError::Kind::Network, "giving up: " + failure);
        interruptibleSleep(options_.retryDelay, cancel);
    }
}

} // namespace openpu
