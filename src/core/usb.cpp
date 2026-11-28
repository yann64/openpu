// SPDX-License-Identifier: MIT
#include "openpu/usb.hpp"

#include "openpu/archive.hpp"

#include <cctype>
#include <cstdio>
#include <system_error>

namespace openpu {

namespace fs = std::filesystem;

std::string UsbDrive::description() const
{
    std::string name = vendor;
    if (!model.empty())
        name += (name.empty() ? "" : " ") + model;
    if (name.empty())
        name = label.empty() ? "USB drive" : label;
    char size_text[32];
    (void)std::snprintf(size_text, sizeof size_text, "%.1f GB", static_cast<double>(size) / 1e9);
    return name + " (" + device + ", " + size_text + ")";
}

std::string sanitizeLabel(std::string_view label)
{
    std::string out;
    for (char c : label) {
        const auto uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc) != 0 || c == '_') {
            out.push_back(static_cast<char>(std::toupper(uc)));
            if (out.size() == 11)
                break;
        }
    }
    return out.empty() ? "NEW" : out;
}

std::uint64_t withMargin(std::uint64_t bytes)
{
    return bytes + bytes / 10;
}

std::uint64_t minimumStickSize(std::uint64_t bytes)
{
    const std::uint64_t needed = withMargin(bytes);
    std::uint64_t gb = 2;
    while (gb * 1000000000ULL < needed)
        gb *= 2;
    return gb * 1000000000ULL;
}

std::uint64_t UsbWritePlan::payloadSize() const
{
    std::uint64_t total = 0;
    std::error_code ec;
    if (license) {
        const auto s = fs::file_size(*license, ec);
        if (!ec)
            total += s;
    }
    for (const auto& a : archives)
        total += tarPayloadSize(a);
    return total;
}

namespace {

void notify(const UsbProgressCallback& cb, const UsbProgress& p)
{
    if (cb)
        cb(p);
}

} // namespace

void writePayload(const fs::path& root, const UsbWritePlan& plan, const UsbProgressCallback& onProgress,
                  const CancelToken* cancel)
{
    UsbProgress p;
    p.archiveCount = plan.archives.size();
    if (plan.license) {
        p.step = UsbStep::CopyingLicense;
        p.detail = plan.license->filename().string();
        notify(onProgress, p);
        std::error_code ec;
        const fs::path dir = root / "license";
        fs::create_directories(dir, ec);
        if (!ec)
            fs::copy_file(*plan.license, dir / plan.license->filename(), fs::copy_options::overwrite_existing, ec);
        if (ec)
            throw ArchiveError(ArchiveError::Kind::Io, "cannot copy the license to " + dir.string() + ": " + ec.message());
    }
    for (std::size_t i = 0; i < plan.archives.size(); ++i) {
        if (cancel != nullptr && cancel->cancelled())
            throw Cancelled();
        p.step = UsbStep::Extracting;
        p.archiveIndex = i;
        extractTar(plan.archives[i], root,
                   [&](const ArchiveProgress& ap) {
                       p.done = ap.processed;
                       p.total = ap.total;
                       p.detail = ap.current;
                       notify(onProgress, p);
                   },
                   cancel);
    }
}

void writeToUsb(UsbBackend& backend, const UsbDrive& drive, const std::string& label, const UsbWritePlan& plan,
                const UsbProgressCallback& onProgress, const CancelToken* cancel, bool eject)
{
    UsbProgress p;
    p.archiveCount = plan.archives.size();

    // 1. Integrity of every archive *before* erasing anything.
    for (std::size_t i = 0; i < plan.archives.size(); ++i) {
        p.step = UsbStep::Verifying;
        p.archiveIndex = i;
        verifyTar(plan.archives[i],
                  [&](const ArchiveProgress& ap) {
                      p.done = ap.processed;
                      p.total = ap.total;
                      p.detail = ap.current;
                      notify(onProgress, p);
                  },
                  cancel);
    }
    if (cancel != nullptr && cancel->cancelled())
        throw Cancelled();

    // 2. Format. Past this point the stick content is gone anyway.
    p = UsbProgress{};
    p.step = UsbStep::Formatting;
    p.archiveCount = plan.archives.size();
    notify(onProgress, p);
    const fs::path root = backend.formatFat32(drive, sanitizeLabel(label));

    // 3-4. License + archives.
    writePayload(root, plan, onProgress, cancel);

    // 5. Eject (flushes the FAT).
    if (eject) {
        p = UsbProgress{};
        p.step = UsbStep::Ejecting;
        notify(onProgress, p);
        backend.eject(drive);
    }
    p.step = UsbStep::Done;
    notify(onProgress, p);
}

} // namespace openpu
