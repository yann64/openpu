// SPDX-License-Identifier: MIT
#pragma once

#include "openpu/models.hpp"

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace openpu {

namespace paths {
/// Per-user settings directory: $XDG_CONFIG_HOME/openpu (Linux), ~/config/settings/OpenPU (Haiku).
std::filesystem::path configDir();
/// Default download directory: XDG download dir (or ~/Downloads) + /OpenPU; ~/OpenPU downloads on Haiku.
std::filesystem::path defaultDownloadDir();
} // namespace paths

class StorageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct Vehicle {
    std::string vin;
    std::string name;
    HeadUnitType type = HeadUnitType::Unknown;
    std::string guideKey; ///< "wave" in the official vehicles.json
    /// Downloaded files not yet written to a USB stick (kept to resume or clean up later).
    std::string pendingFirmware;
    std::string pendingMap;
    std::string pendingLicense;
};

/// vehicles.json, same layout as the official application's file: { "<VIN>": {name, type, wave, undeletedFiles} }.
class VehicleStore {
public:
    explicit VehicleStore(std::filesystem::path file);

    /// Loads the file; a missing file means "no vehicles". Throws StorageError on unreadable JSON.
    void load();
    /// Atomically rewrites the file.
    void save() const;

    const std::vector<Vehicle>& all() const noexcept { return vehicles_; }
    const Vehicle* find(const std::string& vin) const;
    void upsert(const Vehicle& vehicle);
    bool remove(const std::string& vin);

    /// Parses a vehicles.json document (ours or the official application's).
    static std::vector<Vehicle> parse(const std::string& json);
    static std::string serialize(const std::vector<Vehicle>& vehicles);

    const std::filesystem::path& file() const noexcept { return file_; }

private:
    std::filesystem::path file_;
    std::vector<Vehicle> vehicles_;
};

/// Download in progress, persisted so that it can be resumed after a restart.
struct PendingDownload {
    std::string vin;
    bool firmware = false;
    bool map = false;
    std::string firmwareVersion;
    std::string mapVersion;
    std::string firmwareFile;
    std::string mapFile;
    std::string licenseFile;
};

struct Settings {
    std::string language;               ///< empty: follow the system locale
    std::filesystem::path downloadDir;  ///< empty: paths::defaultDownloadDir()
    bool checkAppUpdates = true;        ///< look for a newer OpenPU at startup
    std::optional<PendingDownload> pending;

    std::filesystem::path effectiveDownloadDir() const;

    static Settings load(const std::filesystem::path& file);
    void save(const std::filesystem::path& file) const;
};

/// Writes `content` to `file` through a temporary file + rename. Throws StorageError.
void writeFileAtomically(const std::filesystem::path& file, const std::string& content);

} // namespace openpu
