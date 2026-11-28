// SPDX-License-Identifier: MIT
#include "openpu/api_client.hpp"

#include "openpu/vin.hpp"

#include <cstdlib>

namespace openpu {

namespace {

void overrideFromEnv(std::string& field, const char* name)
{
    const char* value = std::getenv(name); // NOLINT(concurrency-mt-unsafe): read once at startup
    if (value != nullptr && *value != '\0')
        field = value;
}

std::string withClientId(const std::string& url, const std::string& clientId)
{
    return url + (url.find('?') == std::string::npos ? "?" : "&") + "client_id=" + clientId;
}

} // namespace

ApiConfig ApiConfig::fromEnvironment()
{
    ApiConfig c;
    overrideFromEnv(c.devicesUrl, "OPENPU_DEVICES_URL");
    overrideFromEnv(c.updatesUrl, "OPENPU_UPDATES_URL");
    overrideFromEnv(c.clientId, "OPENPU_CLIENT_ID");
    return c;
}

ApiClient::ApiClient(Transport& transport, ApiConfig config) : transport_(transport), config_(std::move(config)) {}

void ApiClient::requireValidVin(const std::string& vin)
{
    if (!isValidVin(vin))
        throw ApiError(ApiError::Kind::InvalidVin, 0, "invalid VIN: " + vin);
}

HttpResponse ApiClient::send(HttpRequest request)
{
    request.headers.emplace_back("Accept", "application/json, text/plain, */*");
    request.stallTimeout = std::chrono::seconds(30);
    try {
        return transport_.perform(request);
    } catch (const NetworkError& e) {
        throw ApiError(ApiError::Kind::Network, 0, e.what());
    }
}

HttpResponse ApiClient::rawDevices(const std::string& vin)
{
    requireValidVin(vin);
    HttpRequest req;
    req.method = HttpMethod::Get;
    req.url = withClientId(config_.devicesUrl + vin, config_.clientId);
    return send(std::move(req));
}

HttpResponse ApiClient::rawUpdates(const std::string& vin, const std::vector<std::string>& softwareTypes)
{
    requireValidVin(vin);
    HttpRequest req;
    req.method = HttpMethod::Post;
    req.url = withClientId(config_.updatesUrl, config_.clientId);
    req.headers.emplace_back("Content-Type", "application/json");
    req.body = buildUpdateRequest(vin, softwareTypes);
    return send(std::move(req));
}

namespace {

void requireOk(const HttpResponse& r, const char* what)
{
    if (r.status < 200 || r.status >= 300)
        throw ApiError(ApiError::Kind::Server, r.status,
                       std::string(what) + ": HTTP " + std::to_string(r.status));
}

template <typename F>
auto parseOrThrow(F&& parse, const HttpResponse& r, const char* what)
{
    try {
        return parse(r.body);
    } catch (const ParseError& e) {
        throw ApiError(ApiError::Kind::BadResponse, r.status, std::string(what) + ": " + e.what());
    }
}

} // namespace

VehicleCheck ApiClient::checkVehicle(const std::string& vin)
{
    // The original application fires both calls in parallel; we serialise them because the
    // official code notes that concurrent Majestic calls sometimes both fail.
    const HttpResponse devices = rawDevices(vin);
    if (devices.status == 404)
        return {};
    requireOk(devices, "devices");
    const DevicesResponse dev = parseOrThrow(parseDevices, devices, "devices");

    const HttpResponse updates = rawUpdates(vin, software::all());
    requireOk(updates, "getAvailableUpdate");
    const UpdateListResponse list = parseOrThrow(parseUpdateList, updates, "getAvailableUpdate");

    return classifyVehicle(list, dev);
}

AvailableUpdates ApiClient::getUpdates(const std::string& vin, HeadUnitType type)
{
    const SoftwarePair pair = softwareTypesFor(type);
    std::vector<std::string> types{pair.firmware};
    if (pair.map)
        types.push_back(*pair.map);
    const HttpResponse updates = rawUpdates(vin, types);
    requireOk(updates, "getAvailableUpdate");
    return selectUpdates(parseOrThrow(parseUpdateList, updates, "getAvailableUpdate"), type);
}

} // namespace openpu
