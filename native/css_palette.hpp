// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <initializer_list>

namespace bp::css {
// In native palette order. Desktop import and worker styles must agree on
// which legacy and modern token names refer to the same visual surface.
inline const std::initializer_list<const char*> paletteAliases[] = {
    {"--bg-tertiary","--background-tertiary","--bg-base-tertiary","--guildlist-bg","--bg-rail","--background-base-lowest"},
    {"--bg-secondary","--background-secondary","--bg-base-secondary","--sidebar-bg","--bg-sidebar","--sidebar","--background-base-lower"},
    {"--bg-primary","--background-primary","--bg-base-primary","--chat-bg","--bg-chat","--background","--chat-background-default","--background-base-low"},
    {"--bg-elevated","--background-floating","--popover-bg","--background-elevated","--bg-surface-raised","--background-surface-high"},
    {"--accent-color","--brand-experiment","--brand-500","--accent-1","--accent","--main-color"},
    {"--ui-border-color","--background-modifier-accent","--border-subtle","--border-color","--divider","--border-normal"},
    {"--text-normal","--text-default","--text-primary","--header-primary","--foreground","--normal-text"},
    {"--text-muted","--text-secondary","--header-secondary","--muted","--muted-text"}
};
} // namespace bp::css
