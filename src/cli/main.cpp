// openpu-cli — command-line front-end of libopenpu.

#include "openpu/api_client.hpp"
#include "openpu/vin.hpp"

#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

namespace {

void usage()
{
    std::cerr << "usage: openpu-cli [--verbose] <command> [args]\n"
                 "\n"
                 "commands:\n"
                 "  check <VIN>         identify the head unit and list available updates\n"
                 "  raw-devices <VIN>   print the raw devices/{VIN} response\n"
                 "  raw-updates <VIN>   print the raw getAvailableUpdate response (all software types)\n"
                 "\n"
                 "environment: OPENPU_DEVICES_URL, OPENPU_UPDATES_URL, OPENPU_CLIENT_ID,\n"
                 "             http_proxy, https_proxy, no_proxy\n";
}

std::string humanSize(std::uint64_t bytes)
{
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    auto value = static_cast<double>(bytes);
    std::size_t unit = 0;
    while (value >= 1000.0 && unit + 1 < std::size(units)) {
        value /= 1000.0;
        ++unit;
    }
    char buf[32];
    (void)std::snprintf(buf, sizeof buf, unit == 0 ? "%.0f %s" : "%.2f %s", value, units[unit]);
    return buf;
}

void printUpdate(const char* label, const std::optional<openpu::UpdateInfo>& u)
{
    if (!u) {
        std::cout << label << ": none\n";
        return;
    }
    std::cout << label << ": " << u->version << " (" << u->softwareType << ", " << humanSize(u->size)
              << ", " << (u->date.empty() ? "no date" : u->date) << ")\n";
}

int printRaw(const openpu::HttpResponse& r)
{
    std::cerr << "HTTP " << r.status << '\n';
    std::cout << r.body << '\n';
    return r.status >= 200 && r.status < 300 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    std::vector<std::string> args(argv + 1, argv + argc);
    openpu::CurlOptions curlOptions;
    if (!args.empty() && args.front() == "--verbose") {
        curlOptions.verbose = true;
        args.erase(args.begin());
    }
    if (args.size() != 2) {
        usage();
        return 2;
    }
    const std::string& command = args[0];
    const std::string vin = openpu::normalizeVin(args[1]);
    if (!openpu::isValidVin(vin)) {
        std::cerr << "error: invalid VIN (expected V[FR]3 followed by 14 letters/digits)\n";
        return 2;
    }

    auto transport = openpu::makeCurlTransport(curlOptions);
    openpu::ApiClient api(*transport, openpu::ApiConfig::fromEnvironment());

    try {
        if (command == "raw-devices")
            return printRaw(api.rawDevices(vin));
        if (command == "raw-updates")
            return printRaw(api.rawUpdates(vin, openpu::software::all()));
        if (command != "check") {
            usage();
            return 2;
        }

        const openpu::VehicleCheck check = api.checkVehicle(vin);
        if (!check.exists) {
            std::cout << "vehicle not found\n";
            return 1;
        }
        if (check.type == openpu::HeadUnitType::Unknown) {
            std::cout << "vehicle found, but its head unit is not supported\n";
            return 1;
        }
        std::cout << "head unit: " << openpu::headUnitTypeName(check.type) << "\nguide: " << check.guideKey << '\n';
        const openpu::AvailableUpdates updates = api.getUpdates(vin, check.type);
        printUpdate("firmware", updates.firmware);
        printUpdate("map", updates.map);
        return 0;
    } catch (const openpu::ApiError& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
