// SPDX-License-Identifier: MIT
// Fallback for platforms without a USB backend: listing and formatting are unavailable,
// but writePayload() still works on an already prepared stick.

#include "openpu/usb.hpp"

namespace openpu {

std::unique_ptr<UsbBackend> makeUsbBackend()
{
    throw UsbError(UsbError::Kind::Unavailable, "no USB backend on this platform");
}

} // namespace openpu
