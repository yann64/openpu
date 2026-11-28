// SPDX-License-Identifier: MIT
#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace openpu {

enum class HttpMethod { Get, Head, Post };

struct HttpRequest {
    HttpMethod method = HttpMethod::Get;
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    bool followRedirects = true;
    std::chrono::milliseconds connectTimeout{5000};
    /// Abort when no data was received for this long (0 = no limit).
    std::chrono::milliseconds stallTimeout{10000};
    /// Optional body sink: when set, the body is streamed here instead of being stored in the response.
    /// Returning false aborts the transfer.
    std::function<bool(const char* data, std::size_t size)> onData;
    /// Called once the status line and headers of the final response are known.
    /// Returning false aborts the transfer before any body is delivered.
    std::function<bool(long status, const std::map<std::string, std::string>& headers)> onHeaders;
};

struct HttpResponse {
    long status = 0;
    std::map<std::string, std::string> headers; ///< lower-cased names, final response only
    std::string body;
    std::string effectiveUrl; ///< URL after redirects
};

/// Transport-level failure (DNS, TLS, timeout, connection reset...). Equivalent to HTTP status 0.
class NetworkError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Transfer aborted on purpose (by onData/onHeaders returning false, or cancel()).
class TransferAborted : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Transport {
public:
    virtual ~Transport() = default;
    /// Performs the request. Throws NetworkError / TransferAborted; HTTP errors are returned as status.
    virtual HttpResponse perform(const HttpRequest& request) = 0;
};

struct CurlOptions {
    std::string userAgent; ///< empty: "OpenPU/<version>"
    bool verbose = false;
};

/// libcurl-based transport. Honours the standard http_proxy/https_proxy/no_proxy variables.
std::unique_ptr<Transport> makeCurlTransport(CurlOptions options = {});

/// Value of the `filename=` parameter of a Content-Disposition header (empty if none).
std::string filenameFromContentDisposition(const std::string& header);

/// Last path segment of an URL, without query string or fragment, percent-decoded.
std::string filenameFromUrl(const std::string& url);

} // namespace openpu
