// SPDX-License-Identifier: MIT
#pragma once

#include <string>

namespace wincompat::app {

/// Runs a tiny x86-64 guest through FEXCore on the current thread.
/// Returns a human-readable PASS/FAIL/SKIP description.
std::string RunFexGuestTest();

} // namespace wincompat::app
