#pragma once

namespace protectedpaths {

// Web requests, plugins, and sandboxed Inkade apps must not read or write
// device credential files. Dashboard feeds may include bearer tokens and CA
// certificates; trailing-dot prefixes cover backup and temporary siblings too.
inline constexpr const char* SENSITIVE_FILES[] = {
    "/.crosspoint/wifi.json",
    "/.crosspoint/opds.json",
    "/.crosspoint/koreader.json",
    "/.crosspoint/dashboard.",
};

}  // namespace protectedpaths
