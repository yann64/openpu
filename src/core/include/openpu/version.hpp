// SPDX-License-Identifier: MIT
#pragma once

namespace openpu {

/// Release version, "MAJOR.MINOR.PATCH" (CMake project version, tagged vMAJOR.MINOR.PATCH in git).
const char* version() noexcept;

/// Build description: the version, plus "+<commits>.g<hash>[.dirty]" when not built from the tag.
const char* versionDescription() noexcept;

} // namespace openpu
