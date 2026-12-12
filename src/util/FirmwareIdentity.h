#pragma once

// Plugin-system contract advertised to catalogs and the web UI.
namespace firmwareidentity {
inline constexpr const char* FAMILY = "crosspoint";
inline constexpr int PLUGIN_API_VERSION = 1;
inline constexpr const char* FORK_NAME = "inkade";
inline constexpr const char* FORK_VERSION = "0.1.0";
inline constexpr int INKADE_API_VERSION = 1;
inline constexpr const char* PLUGIN_CAPABILITIES =
    "catalog.lists,catalog.notices,catalog.bundle_install,catalog.version_tracking,catalog.compatibility,"
    "catalog.item_details,catalog.encoded_item_fields,catalog.list_index_mapping,catalog.list_requirements,"
    "catalog.server_paths";
}  // namespace firmwareidentity
