// SPDX-License-Identifier: MIT
// Haiku USB backend: enumeration, FAT32 formatting, mounting and ejecting through the Storage Kit
// disk device API (BDiskDeviceRoster / BDiskDevice / BPartition), the same API DriveSetup uses.
// Haiku is single-user, so no authorisation step is involved.

#include "openpu/usb.hpp"

#include <DiskDevice.h>
#include <DiskDeviceRoster.h>
#include <DiskDeviceTypes.h>
#include <Partition.h>
#include <Path.h>
#include <String.h>

#include <cstring>
#include <string>

namespace openpu {

namespace fs = std::filesystem;

namespace {

constexpr off_t kPartitionOffset = 1024 * 1024; // 1 MiB, like the Linux backend

std::string statusText(status_t s)
{
    return std::strerror(s); // NOLINT(concurrency-mt-unsafe): Haiku's strerror is thread-safe
}

[[noreturn]] void fail(const std::string& what, status_t status)
{
    throw UsbError(UsbError::Kind::Failed, what + ": " + statusText(status));
}

bool startsWith(const char* s, const char* prefix)
{
    return s != nullptr && std::strncmp(s, prefix, std::strlen(prefix)) == 0;
}

/// Calls `fn` for the device itself and every partition below it.
template <typename F>
void forEachPartition(BPartition* p, F&& fn)
{
    fn(p);
    for (int32 i = 0; i < p->CountChildren(); ++i)
        forEachPartition(p->ChildAt(i), fn);
}

bool hostsBootVolume(BDiskDevice& device)
{
    bool boot = false;
    forEachPartition(&device, [&](BPartition* p) {
        BPath mp;
        if (p->IsMounted() && p->GetMountPoint(&mp) == B_OK && std::strcmp(mp.Path(), "/boot") == 0)
            boot = true;
    });
    return boot;
}

partition_id parseId(const std::string& id)
{
    try {
        return static_cast<partition_id>(std::stol(id));
    } catch (const std::exception&) {
        throw UsbError(UsbError::Kind::Failed, "invalid drive id " + id);
    }
}

/// Disk systems are looked up by short name on some Haiku versions and by "pretty" name on others.
status_t initialize(BPartition* p, const char* shortName, const char* prettyName, const char* name,
                    const char* parameters)
{
    status_t s = p->Initialize(shortName, name, parameters);
    if (s != B_OK)
        s = p->Initialize(prettyName, name, parameters);
    return s;
}

class HaikuUsbBackend final : public UsbBackend {
public:
    std::vector<UsbDrive> list() override
    {
        std::vector<UsbDrive> out;
        BDiskDeviceRoster roster;
        BDiskDevice device;
        roster.RewindDevices();
        while (roster.GetNextDevice(&device) == B_OK) {
            BPath path;
            if (device.GetPath(&path) != B_OK || !startsWith(path.Path(), "/dev/disk/usb/"))
                continue;
            if (!device.HasMedia() || device.IsReadOnlyMedia() || device.Size() <= 0 || hostsBootVolume(device))
                continue;
            UsbDrive d;
            d.id = std::to_string(device.ID());
            d.device = path.Path();
            d.size = static_cast<std::uint64_t>(device.Size());
            if (device.Name() != nullptr)
                d.model = device.Name();
            forEachPartition(&device, [&](BPartition* p) {
                if (d.label.empty() && p->ContentType() != nullptr)
                    d.label = p->ContentName().String();
                BPath mp;
                if (p->IsMounted() && p->GetMountPoint(&mp) == B_OK)
                    d.mountPoints.emplace_back(mp.Path());
            });
            out.push_back(std::move(d));
        }
        return out;
    }

    fs::path formatFat32(const UsbDrive& drive, const std::string& label) override
    {
        const partition_id id = parseId(drive.id);
        BDiskDeviceRoster roster;
        BDiskDevice device;
        status_t s = roster.GetDeviceWithID(id, &device);
        if (s != B_OK)
            fail("USB drive " + drive.device + " not found", s);
        BPath path;
        if (device.GetPath(&path) != B_OK || !startsWith(path.Path(), "/dev/disk/usb/") || hostsBootVolume(device))
            throw UsbError(UsbError::Kind::Failed, drive.device + " is not a removable USB drive");

        unmountAll(device);
        if ((s = device.PrepareModifications()) != B_OK)
            fail("cannot modify " + drive.device, s);
        try {
            if (device.ContentType() != nullptr && (s = device.Uninitialize()) != B_OK)
                fail("cannot erase the partition table", s);
            if ((s = initialize(&device, "intel", kPartitionTypeIntel, nullptr, nullptr)) != B_OK)
                fail("cannot create the MBR partition table", s);

            off_t start = kPartitionOffset;
            off_t size = device.Size() - start;
            BString name;
            if ((s = device.ValidateCreateChild(&start, &size, kPartitionTypeFAT32, &name, nullptr)) != B_OK)
                fail("cannot create the FAT32 partition", s);
            BPartition* child = nullptr;
            if ((s = device.CreateChild(start, size, kPartitionTypeFAT32, nullptr, nullptr, &child)) != B_OK)
                fail("cannot create the FAT32 partition", s);
            if ((s = initialize(child, "fat", "FAT32 File System", label.c_str(), "fat 32\n")) != B_OK)
                fail("cannot format the FAT32 partition", s);
            if ((s = device.CommitModifications()) != B_OK)
                fail("cannot write the changes to " + drive.device, s);
        } catch (...) {
            device.CancelModifications();
            throw;
        }

        // Mount the new file system (re-read the device: the committed state is a new snapshot).
        if ((s = roster.GetDeviceWithID(id, &device)) != B_OK || device.CountChildren() == 0)
            fail("the new partition is not visible", s != B_OK ? s : B_ENTRY_NOT_FOUND);
        BPartition* part = device.ChildAt(0);
        if (!part->IsMounted() && (s = part->Mount()) != B_OK)
            fail("cannot mount the new file system", s);
        BPath mountPoint;
        if ((s = part->GetMountPoint(&mountPoint)) != B_OK)
            fail("cannot locate the mount point", s);
        return mountPoint.Path();
    }

    void eject(const UsbDrive& drive) override
    {
        BDiskDeviceRoster roster;
        BDiskDevice device;
        if (roster.GetDeviceWithID(parseId(drive.id), &device) != B_OK)
            return; // already gone
        unmountAll(device); // flushes the FAT
        // Not every USB mass-storage device supports the eject command; unmounting is enough then.
        (void)device.Eject(true);
    }

private:
    static void unmountAll(BDiskDevice& device)
    {
        status_t failure = B_OK;
        forEachPartition(&device, [&](BPartition* p) {
            if (p->IsMounted()) {
                const status_t s = p->Unmount();
                if (s != B_OK)
                    failure = s;
            }
        });
        if (failure != B_OK)
            throw UsbError(UsbError::Kind::Busy, "cannot unmount the USB drive: " + statusText(failure));
    }
};

} // namespace

std::unique_ptr<UsbBackend> makeUsbBackend()
{
    return std::make_unique<HaikuUsbBackend>();
}

} // namespace openpu
