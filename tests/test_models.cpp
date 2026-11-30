// SPDX-License-Identifier: MIT
#include "openpu/models.hpp"

#include <doctest/doctest.h>
#include <fstream>
#include <sstream>

using namespace openpu;

namespace {

std::string fixture(const std::string& name)
{
    std::ifstream in(std::string(OPENPU_FIXTURES_DIR) + "/" + name);
    REQUIRE_MESSAGE(in.good(), "missing fixture " << name);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

DevicesResponse devices(std::initializer_list<const char*> ecus)
{
    DevicesResponse d;
    for (const char* e : ecus)
        d.ecuTypes.emplace_back(e);
    return d;
}

UpdateListResponse okList()
{
    UpdateListResponse r;
    r.requestResult = "OK";
    return r;
}

} // namespace

TEST_CASE("head unit type string round-trip matches vehicles.json values")
{
    for (auto t : {HeadUnitType::Nac, HeadUnitType::Rcc, HeadUnitType::Aio, HeadUnitType::CronyNav,
                   HeadUnitType::CronyNonav})
        CHECK(headUnitTypeFromString(headUnitTypeName(t)) == t);
    CHECK(headUnitTypeName(HeadUnitType::Nac) == "nac");
    CHECK(headUnitTypeName(HeadUnitType::CronyNonav) == "crony_nonav");
    CHECK(headUnitTypeFromString("bogus") == HeadUnitType::Unknown);
}

TEST_CASE("ECU family is the prefix before the first underscore")
{
    CHECK(ecuFamily("NAC_EU_WAVE4") == HeadUnitType::Nac);
    CHECK(ecuFamily("nac_eu_wave2") == HeadUnitType::Nac);
    CHECK(ecuFamily("RCC_EU") == HeadUnitType::Rcc);
    CHECK(ecuFamily("AIO") == HeadUnitType::Aio);
    CHECK(ecuFamily("CRONY2_EU_VAR1_WAVE1") == HeadUnitType::CronyNav);
    CHECK(ecuFamily("BSI_X") == HeadUnitType::Unknown);
    CHECK(ecuFamily("") == HeadUnitType::Unknown);
}

TEST_CASE("vehicle classification")
{
    SUBCASE("NAC waves map to guide keys")
    {
        CHECK(classifyVehicle(okList(), devices({"NAC_EU_WAVE1"})).guideKey == "path_guide_wave_1");
        CHECK(classifyVehicle(okList(), devices({"NAC_EU_WAVE4"})).guideKey == "path_guide_wave_4");
        const auto c = classifyVehicle(okList(), devices({"NAC_EU"}));
        CHECK(c.exists);
        CHECK(c.type == HeadUnitType::Nac);
        CHECK(c.guideKey == "path_guide_wave_default");
    }
    SUBCASE("RCC and AIO")
    {
        auto c = classifyVehicle(okList(), devices({"BSI", "RCC_EU_W3"}));
        CHECK(c.exists);
        CHECK(c.type == HeadUnitType::Rcc);
        CHECK(c.guideKey == "path_guide_rcc");
        c = classifyVehicle(okList(), devices({"AIO_X"}));
        CHECK(c.type == HeadUnitType::Aio);
        CHECK(c.guideKey == "path_guide_aio");
    }
    SUBCASE("Crony nav vs nonav depends on available software")
    {
        auto list = okList();
        CHECK(classifyVehicle(list, devices({"CRONY2_EU_VAR2_WAVE1"})).type == HeadUnitType::CronyNav);
        CHECK(classifyVehicle(list, devices({"CRONY2_EU_VAR2_WAVE1"})).guideKey == "path_guide_crony_2");

        SoftwareEntry nonav;
        nonav.softwareType = std::string(software::CronyNonav);
        nonav.updates.push_back(UpdateInfo{});
        list.software.push_back(nonav);
        // An entry without updateId does not count.
        CHECK(classifyVehicle(list, devices({"CRONY2_EU_VAR2_WAVE1"})).type == HeadUnitType::CronyNav);
        list.software.back().updates.front().updateId = "1";
        CHECK(classifyVehicle(list, devices({"CRONY2_EU_VAR2_WAVE1"})).type == HeadUnitType::CronyNonav);
    }
    SUBCASE("unknown Crony variant: exists but no type")
    {
        const auto c = classifyVehicle(okList(), devices({"CRONY3_XX"}));
        CHECK(c.exists);
        CHECK(c.type == HeadUnitType::Unknown);
    }
    SUBCASE("several valid ECUs: exists but no type")
    {
        const auto c = classifyVehicle(okList(), devices({"NAC_EU_WAVE2", "RCC_EU"}));
        CHECK(c.exists);
        CHECK(c.type == HeadUnitType::Unknown);
        CHECK(c.guideKey.empty());
    }
    SUBCASE("no supported ECU or failed request: does not exist")
    {
        CHECK_FALSE(classifyVehicle(okList(), devices({"BSI"})).exists);
        CHECK_FALSE(classifyVehicle(okList(), devices({})).exists);
        UpdateListResponse ko;
        ko.requestResult = "KO";
        CHECK_FALSE(classifyVehicle(ko, devices({"RCC_EU"})).exists);
        // Any value other than the literal "OK" is treated as unavailable, not just "KO" -
        // the backend has been observed returning "No available update" for a single software
        // type (see the "real NAC wave 4" test case below), and arbitrary/unknown strings must
        // be handled the same way rather than tripping some hidden allow-list.
        UpdateListResponse unexpected;
        unexpected.requestResult = "No available update";
        CHECK_FALSE(classifyVehicle(unexpected, devices({"RCC_EU"})).exists);
    }
}

TEST_CASE("software types requested per head unit")
{
    CHECK(softwareTypesFor(HeadUnitType::Nac).firmware == software::FirmwareNac);
    CHECK(softwareTypesFor(HeadUnitType::Rcc).firmware == software::FirmwareRcc);
    CHECK(*softwareTypesFor(HeadUnitType::Rcc).map == software::MapEurope);
    CHECK(*softwareTypesFor(HeadUnitType::CronyNav).map == software::MapCrony);
    CHECK_FALSE(softwareTypesFor(HeadUnitType::CronyNonav).map.has_value());
    CHECK(softwareTypesFor(HeadUnitType::Unknown).firmware == software::FirmwareAio);
}

TEST_CASE("request body")
{
    CHECK(buildUpdateRequest("VF3ABCDEFGH123456", {"rcc-firmware", "map-eur"}) ==
          R"({"softwareTypes":[{"softwareType":"rcc-firmware"},{"softwareType":"map-eur"}],"vin":"VF3ABCDEFGH123456"})");
}

TEST_CASE("parse getAvailableUpdate response (fixture)")
{
    const auto r = parseUpdateList(fixture("updates_rcc.json"));
    CHECK(r.requestResult == "OK");
    REQUIRE(r.software.size() == 2);
    CHECK(r.software[0].softwareType == "rcc-firmware");
    REQUIRE(r.software[0].updates.size() == 1);
    const auto& u = r.software[0].updates[0];
    CHECK(u.updateId == "005000000000000001");
    CHECK(u.size == 8390000000ULL); // given as a string by the backend
    CHECK(u.url.rfind("https://majestic-web.mpsa.com/", 0) == 0);

    const auto sel = selectUpdates(r, HeadUnitType::Rcc);
    REQUIRE(sel.firmware.has_value());
    CHECK(sel.firmware->version == "23-2I44-1");
    CHECK(sel.firmware->licenseUrl.find("LicenseDownload") != std::string::npos);
    CHECK_FALSE(sel.map.has_value()); // map-eur entry is not OK
}

TEST_CASE("parse devices response (fixture)")
{
    const auto d = parseDevices(fixture("devices_rcc.json"));
    REQUIRE(d.ecuTypes.size() == 2);
    CHECK(d.ecuTypes[1] == "RCC_EU_W3");
}

TEST_CASE("parser robustness")
{
    CHECK_THROWS_AS(parseUpdateList("not json"), ParseError);
    CHECK_THROWS_AS(parseUpdateList("[1,2]"), ParseError);
    CHECK_THROWS_AS(parseDevices(""), ParseError);
    const auto r = parseUpdateList(R"({"requestResult":"OK","software":[{"softwareType":"x","update":null},7]})");
    REQUIRE(r.software.size() == 1);
    CHECK(r.software[0].updates.empty());
    const auto n = parseUpdateList(
        R"({"requestResult":"OK","software":[{"softwareType":"x","updateRequestResult":"OK","update":[{"updateId":5,"updateSize":12}]}]})");
    CHECK(n.software[0].updates[0].updateId == "5");
    CHECK(n.software[0].updates[0].size == 12);
}

TEST_CASE("update selection")
{
    auto make = [](std::vector<std::pair<std::string, std::string>> dateUrl) {
        UpdateListResponse r = okList();
        SoftwareEntry e;
        e.softwareType = "rcc-firmware";
        e.requestResult = "OK";
        for (auto& [d, u] : dateUrl) {
            UpdateInfo i;
            i.date = d;
            i.url = u;
            i.version = d;
            e.updates.push_back(i);
        }
        r.software.push_back(e);
        return r;
    };
    SUBCASE("first entry when dates are not comparable (original behaviour)")
    {
        const auto r = make({{"", "https://a/x"}, {"2024-01-01", "https://a/y"}});
        CHECK(pickUpdate(r, "rcc-firmware")->url == "https://a/x");
    }
    SUBCASE("most recent ISO date wins")
    {
        const auto r = make({{"2023-05-01T00:00:00Z", "https://a/old"}, {"2024-02-01T00:00:00Z", "https://a/new"}});
        CHECK(pickUpdate(r, "rcc-firmware")->url == "https://a/new");
    }
    SUBCASE("invalid URL is rejected")
    {
        CHECK_FALSE(pickUpdate(make({{"", "not-an-url"}}), "rcc-firmware").has_value());
        CHECK_FALSE(pickUpdate(make({{"", "https://"}}), "rcc-firmware").has_value());
    }
    SUBCASE("unknown type")
    {
        CHECK_FALSE(pickUpdate(make({{"", "https://a/x"}}), "map-eur").has_value());
    }
    SUBCASE("per-type result other than OK (including unrecognised strings) is rejected")
    {
        auto r = make({{"", "https://a/x"}});
        for (const std::string result : {"KO", "No available update", "something unexpected"}) {
            r.software.back().requestResult = result;
            CHECK_FALSE(pickUpdate(r, "rcc-firmware").has_value());
        }
    }
}

TEST_CASE("real NAC wave 2 response (anonymised capture, 2026-11-28)")
{
    const auto list = parseUpdateList(fixture("real_nac_updates.json"));
    const auto dev = parseDevices(fixture("real_nac_devices.json"));

    const VehicleCheck check = classifyVehicle(list, dev);
    CHECK(check.exists);
    CHECK(check.type == HeadUnitType::Nac);
    CHECK(check.guideKey == "path_guide_wave_2");

    const AvailableUpdates sel = selectUpdates(list, HeadUnitType::Nac);
    REQUIRE(sel.firmware.has_value());
    CHECK(sel.firmware->version == "21.08.90.52_NAC-r0");
    CHECK(sel.firmware->size == 2728908800ULL);
    CHECK_FALSE(sel.firmware->licenseUrl.empty());
    REQUIRE(sel.map.has_value());
    CHECK(sel.map->version == "31.0.0-r0");
    CHECK(sel.map->licenseUrl.empty()); // maps come without a license
    CHECK(sel.map->url.rfind("https://download-cde.tomtom.com/", 0) == 0);
}

TEST_CASE("real NAC wave 4 response: no firmware update available (anonymised capture, 2026-11-29)")
{
    // updateRequestResult can be "No available update", a third value besides "OK"/"KO" not seen
    // in earlier fixtures; selectUpdates/pickUpdate must treat it the same as any other non-"OK"
    // result.
    const auto list = parseUpdateList(fixture("real_nac_wave4_updates.json"));
    const auto dev = parseDevices(fixture("real_nac_wave4_devices.json"));

    const VehicleCheck check = classifyVehicle(list, dev);
    CHECK(check.exists);
    CHECK(check.type == HeadUnitType::Nac);
    CHECK(check.guideKey == "path_guide_wave_4");

    const AvailableUpdates sel = selectUpdates(list, HeadUnitType::Nac);
    CHECK_FALSE(sel.firmware.has_value()); // "No available update", not "OK"
    REQUIRE(sel.map.has_value());
    CHECK(sel.map->version == "21.0.0-r0");
    CHECK(sel.map->size == 19021742080ULL);
    CHECK(sel.map->licenseUrl.empty());
    CHECK(sel.map->url == "https://download-cde.tomtom.com/OEM/PSA/MAP/PSA_map-eur_21.0.0-r0-NAC_EUR_WAVE4.tar");
}
