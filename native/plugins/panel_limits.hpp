// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstddef>

namespace bp {
// The worker's override parser enforces the same ceiling in panel_layout.inc.
inline constexpr unsigned maxPanelSelectors=1024;
inline constexpr std::size_t maxPanelRootBytes=64*1024;
inline constexpr std::size_t maxPanelCssBytes=96*1024;
}
