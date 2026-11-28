// SPDX-License-Identifier: MIT
#pragma once

#include <string>
#include <string_view>

namespace openpu {

/// Upper-cases and strips whitespace from a user-typed VIN.
std::string normalizeVin(std::string_view input);

/// True when the VIN matches the format accepted by the Majestic backend:
/// `^V[FR]3[A-Z0-9]{14}$` (17 characters, PSA/Stellantis WMI).
bool isValidVin(std::string_view vin);

} // namespace openpu
